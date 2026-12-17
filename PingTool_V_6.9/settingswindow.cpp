// settingswindow.cpp
#include "settingswindow.h"
#include "centeredmessagebox.h"
#include "equiposcolumns.h"
#include "databasehelper.h"
#include "thememanager.h"
#include "iconprovider.h"
#include "servicecontrol.h"
#include "backupmanager.h"

#include <QTabWidget>
#include <QTableView>
#include <QPushButton>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFormLayout>
#include <QHeaderView>
#include <QSqlQuery>
#include <QSqlError>
#include <QSqlRecord>
#include <QLineEdit>
#include <QLabel>
#include <QFileDialog>
#include <QInputDialog>
#include <QCryptographicHash>
#include <QComboBox>
#include <QCheckBox>
#include <QGroupBox>
#include <QSpinBox>
#include <QFrame>
#include <QSqlDatabase>
#include <QScrollArea>
#include <QScreen>
#include <QGuiApplication>
#include <QApplication>
#include <QCoreApplication>
#include <QShortcut>
#include <QKeySequence>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSettings>
#include <QStandardPaths>
#include <QProcess>
#include <QDateTime>
#include <algorithm>

#ifdef Q_OS_WIN
#  include <windows.h>
#  include <shellapi.h>
#endif

// ---------------------------------------------------------------
// IpOrderedModel
// ---------------------------------------------------------------
QString IpOrderedModel::selectStatement() const
{
    QString stmt = QSqlTableModel::selectStatement();
    if (!stmt.contains("ORDER BY", Qt::CaseInsensitive))
        stmt += " ORDER BY " + EquiposColumn::ipToIntExpr();
    return stmt;
}

// ---------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------
namespace {

QWidget *wrapInScroll(QWidget *content)
{
    auto *scroll = new QScrollArea();
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    scroll->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    scroll->setWidget(content);
    return scroll;
}

QString timerFriendlyLabel(const QString &timerName)
{
    if (timerName == QLatin1String("restartTimer"))
        return QObject::tr("Intervalo entre ciclos de monitoreo");
    if (timerName == QLatin1String("alarmTimer"))
        return QObject::tr("Intervalo de repetición entre alarmas");
    if (timerName == QLatin1String("mapRefreshTimer"))
        return QObject::tr("Refresco automático del mapa de dispositivos");
    return timerName;
}

QString timerFriendlyTooltip(const QString &timerName)
{
    if (timerName == QLatin1String("restartTimer"))
        return QObject::tr(
            "Segundos entre ciclos completos de monitoreo (ping a todas las IPs).");
    if (timerName == QLatin1String("alarmTimer"))
        return QObject::tr(
            "Segundos que transcurren entre una reproducción y la siguiente "
            "de la alarma sonora mientras haya dispositivos caídos.");
    if (timerName == QLatin1String("mapRefreshTimer"))
        return QObject::tr(
            "Segundos entre refrescos automáticos del mapa de dispositivos "
            "cuando está en modo lectura. Se pausa al entrar en modo edición.");
    return QObject::tr("Segundos.");
}

QPushButton *makeIconButton(Icons::Id id, const QString &text, QWidget *parent)
{
    auto *btn = new QPushButton(text, parent);
    btn->setIcon(Icons::get(id, QColor("#ffffff")));
    btn->setIconSize(QSize(16, 16));
    return btn;
}

} // namespace

// ---------------------------------------------------------------
// Constructor
// ---------------------------------------------------------------
SettingsWindow::SettingsWindow(QSqlDatabase db, const QString &loggedUser, QWidget *parent)
    : QDialog(parent), db(db), loggedUser(loggedUser)
{
    setWindowTitle(tr("Configuración del Sistema — Modo Administrador"));
    setWindowFlags(windowFlags()
                       & ~Qt::WindowContextHelpButtonHint
                   | Qt::WindowMinMaxButtonsHint);
    setModal(true);

    constexpr int kPrefW = 1000;
    constexpr int kPrefH = 660;
    constexpr int kMinW  = 620;
    constexpr int kMinH  = 420;

    int w = kPrefW, h = kPrefH;
    if (auto *screen = QGuiApplication::primaryScreen()) {
        const QRect avail = screen->availableGeometry();
        w = qMin(kPrefW, int(avail.width()  * 0.9));
        h = qMin(kPrefH, int(avail.height() * 0.9));
    }
    resize(qMax(w, kMinW), qMax(h, kMinH));
    setMinimumSize(kMinW, kMinH);

    auto *mainLay = new QVBoxLayout(this);
    auto *tabs    = new QTabWidget(this);
    mainLay->addWidget(tabs, 1);

    buildEquiposTab(tabs);
    buildUsersTab(tabs);
    buildHistoryTab(tabs);
    buildGeneralTab(tabs);
    buildBackupTab(tabs);
    buildServiceTab(tabs);

    auto saveDispatch = [this, tabs]() {
        switch (tabs->currentIndex()) {
        case 0: onSaveEquipos(); break;
        case 1: onSaveUsers();   break;
        case 3: onSaveGeneral(); break;
        case 4: onSaveBackup();  break;
        default: break;
        }
    };

    auto *scSave    = new QShortcut(QKeySequence::Save, this);
    auto *scSaveAlt = new QShortcut(QKeySequence(Qt::CTRL | Qt::Key_Return), this);
    connect(scSave,    &QShortcut::activated, this, saveDispatch);
    connect(scSaveAlt, &QShortcut::activated, this, saveDispatch);

    auto *scClose = new QShortcut(QKeySequence(Qt::CTRL | Qt::Key_W), this);
    connect(scClose, &QShortcut::activated, this, &SettingsWindow::reject);

    auto *scRefresh = new QShortcut(QKeySequence(Qt::Key_F5), this);
    connect(scRefresh, &QShortcut::activated, this, [this]() {
        if ((modelEquipos && modelEquipos->isDirty()) ||
            (modelUsers   && modelUsers->isDirty())) {
            const auto r = CenteredMessageBox::question(
                this, tr("Recargar"),
                tr("Hay cambios sin guardar en las tablas.\n\n"
                   "¿Descartarlos y recargar desde la base de datos?"),
                QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
            if (r != QMessageBox::Yes) return;
        }
        if (modelEquipos) { modelEquipos->revertAll(); modelEquipos->select(); }
        if (modelUsers)   { modelUsers->revertAll();   modelUsers->select();   }
        if (modelHist)    { modelHist->select();       }
        refreshServiceStatus();
        refreshBackupStatus();
    });

    auto *btnClose  = new QPushButton(tr("Cerrar"), this);
    auto *bottomLay = new QHBoxLayout();
    bottomLay->addStretch();
    bottomLay->addWidget(btnClose);
    mainLay->addLayout(bottomLay);
    connect(btnClose, &QPushButton::clicked, this, &QDialog::accept);

    refreshBackupStatus();
}

SettingsWindow::~SettingsWindow() = default;

void SettingsWindow::done(int r)
{
    const QString saved = DatabaseHelper::getSetting(db, "themeMode", "system");
    if (auto *app = qobject_cast<QApplication *>(QCoreApplication::instance()))
        Theme::apply(*app, Theme::modeFromString(saved));
    QDialog::done(r);
}

//-----------------------------------------------------------
// Pestaña: DISPOSITIVOS
//-----------------------------------------------------------
void SettingsWindow::buildEquiposTab(QTabWidget *tabs)
{
    auto *page   = new QWidget;
    auto *layout = new QVBoxLayout(page);

    modelEquipos = new IpOrderedModel(this, db);
    modelEquipos->setTable("equipos");
    modelEquipos->setEditStrategy(QSqlTableModel::OnManualSubmit);
    modelEquipos->select();

    tvEquipos = new QTableView(page);
    tvEquipos->setModel(modelEquipos);
    tvEquipos->setAlternatingRowColors(true);
    tvEquipos->setSelectionBehavior(QAbstractItemView::SelectRows);
    tvEquipos->setSelectionMode(QAbstractItemView::ExtendedSelection);
    tvEquipos->setSortingEnabled(true);
    tvEquipos->horizontalHeader()->setStretchLastSection(true);
    tvEquipos->resizeColumnsToContents();
    layout->addWidget(tvEquipos, 1);

    auto *btnLay    = new QHBoxLayout();
    auto *btnAdd    = makeIconButton(Icons::Add,    tr("Agregar fila"),     page);
    auto *btnDel    = makeIconButton(Icons::Delete, tr("Eliminar fila"),    page);
    auto *btnRevert = makeIconButton(Icons::Revert, tr("Descartar"),        page);
    auto *btnSave   = makeIconButton(Icons::Save,   tr("Guardar cambios"),  page);
    btnSave->setToolTip(tr("Guardar cambios (Ctrl+S)"));
    btnLay->addWidget(btnAdd);
    btnLay->addWidget(btnDel);
    btnLay->addStretch();
    btnLay->addWidget(btnRevert);
    btnLay->addWidget(btnSave);
    layout->addLayout(btnLay);

    connect(btnAdd,    &QPushButton::clicked, this, &SettingsWindow::onAddEquipo);
    connect(btnDel,    &QPushButton::clicked, this, &SettingsWindow::onDeleteEquipo);
    connect(btnRevert, &QPushButton::clicked, this, &SettingsWindow::onRevertEquipos);
    connect(btnSave,   &QPushButton::clicked, this, &SettingsWindow::onSaveEquipos);

    tabs->addTab(wrapInScroll(page), tr("Dispositivos (Equipos)"));
}

void SettingsWindow::onAddEquipo()
{
    const int row = modelEquipos->rowCount();
    if (!modelEquipos->insertRow(row)) {
        CenteredMessageBox::warning(this, tr("Insertar fila"),
                                    tr("No se pudo agregar una nueva fila al modelo."));
        return;
    }
    const QModelIndex idx = modelEquipos->index(row, 0);
    tvEquipos->scrollToBottom();
    tvEquipos->selectRow(row);
    tvEquipos->edit(idx);
}

void SettingsWindow::onDeleteEquipo()
{
    auto selected = tvEquipos->selectionModel()->selectedRows();
    if (selected.isEmpty()) {
        CenteredMessageBox::information(this, tr("Eliminar"),
                                        tr("Seleccione al menos una fila para eliminar."));
        return;
    }
    if (CenteredMessageBox::question(this, tr("Eliminar dispositivo(s)"),
                                     tr("¿Eliminar %1 fila(s) seleccionada(s)?\n"
                                        "Los cambios se aplicarán al pulsar \"Guardar cambios\".").arg(selected.size()),
                                     QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes)
        return;
    std::sort(selected.begin(), selected.end(),
              [](const QModelIndex &a, const QModelIndex &b){ return a.row() > b.row(); });
    for (const QModelIndex &i : selected) modelEquipos->removeRow(i.row());
}

void SettingsWindow::onSaveEquipos()
{
    if (!modelEquipos->submitAll()) {
        CenteredMessageBox::critical(this, tr("Error al guardar"),
                                     tr("No se pudieron guardar los cambios:\n\n%1")
                                         .arg(modelEquipos->lastError().text()));
        modelEquipos->revertAll();
        return;
    }
    modelEquipos->select();
    emit settingsChanged();
    CenteredMessageBox::information(this, tr("Guardar"),
                                    tr("Cambios guardados correctamente en la tabla 'equipos'."));
}

void SettingsWindow::onRevertEquipos()
{
    modelEquipos->revertAll();
    modelEquipos->select();
}

//-----------------------------------------------------------
// Pestaña: USUARIOS
//-----------------------------------------------------------
int SettingsWindow::passwordColumnIndex() const
{
    if (modelUsers) {
        QSqlQuery q0(db);
        if (q0.exec("SELECT * FROM users LIMIT 0")) {
            const int idx = q0.record().indexOf("password");
            if (idx >= 0) return idx;
        }
    }
    for (int i = 0; i < modelUsers->columnCount(); ++i) {
        if (modelUsers->headerData(i, Qt::Horizontal).toString()
                .compare("password", Qt::CaseInsensitive) == 0)
            return i;
    }
    return -1;
}

void SettingsWindow::buildUsersTab(QTabWidget *tabs)
{
    auto *page   = new QWidget;
    auto *layout = new QVBoxLayout(page);

    auto *hint = new QLabel(tr(
                                "Gestión de usuarios. La contraseña se almacena como hash SHA-256 "
                                "y no se muestra por seguridad. Use <b>Cambiar contraseña</b> para "
                                "reiniciarla.<br><br>"
                                "<b>Nombre completo</b> es el que se muestra en la barra de estado "
                                "del usuario logueado. Si está vacío se usa el nombre de usuario."), page);
    hint->setWordWrap(true);
    layout->addWidget(hint);

    modelUsers = new QSqlTableModel(this, db);
    modelUsers->setTable("users");
    modelUsers->setEditStrategy(QSqlTableModel::OnManualSubmit);
    modelUsers->select();

    int userCol = -1, privCol = -1, fullNameCol = -1;
    {
        QSqlQuery q0(db);
        if (q0.exec("SELECT * FROM users LIMIT 0")) {
            const QSqlRecord rec = q0.record();
            userCol     = rec.indexOf("user");
            privCol     = rec.indexOf("privilege");
            fullNameCol = rec.indexOf("fullName");
        }
    }
    if (userCol >= 0)
        modelUsers->setHeaderData(userCol, Qt::Horizontal, tr("Usuario"));
    if (privCol >= 0)
        modelUsers->setHeaderData(privCol, Qt::Horizontal, tr("Nivel de privilegio"));
    if (fullNameCol >= 0)
        modelUsers->setHeaderData(fullNameCol, Qt::Horizontal, tr("Nombre completo"));

    tvUsers = new QTableView(page);
    tvUsers->setModel(modelUsers);
    tvUsers->setAlternatingRowColors(true);
    tvUsers->setSelectionBehavior(QAbstractItemView::SelectRows);
    tvUsers->horizontalHeader()->setStretchLastSection(true);
    const int pwdIdx = passwordColumnIndex();
    if (pwdIdx >= 0) tvUsers->hideColumn(pwdIdx);
    tvUsers->resizeColumnsToContents();
    layout->addWidget(tvUsers, 1);

    auto *btnLay    = new QHBoxLayout();
    auto *btnAdd    = makeIconButton(Icons::Add,      tr("Agregar usuario"),     page);
    auto *btnDel    = makeIconButton(Icons::Delete,   tr("Eliminar usuario"),    page);
    auto *btnPwd    = makeIconButton(Icons::Password, tr("Cambiar contraseña"),  page);
    auto *btnRevert = makeIconButton(Icons::Revert,   tr("Descartar"),           page);
    auto *btnSave   = makeIconButton(Icons::Save,     tr("Guardar cambios"),     page);
    btnSave->setToolTip(tr("Guardar cambios (Ctrl+S)"));
    btnLay->addWidget(btnAdd);
    btnLay->addWidget(btnDel);
    btnLay->addWidget(btnPwd);
    btnLay->addStretch();
    btnLay->addWidget(btnRevert);
    btnLay->addWidget(btnSave);
    layout->addLayout(btnLay);

    connect(btnAdd,    &QPushButton::clicked, this, &SettingsWindow::onAddUser);
    connect(btnDel,    &QPushButton::clicked, this, &SettingsWindow::onDeleteUser);
    connect(btnPwd,    &QPushButton::clicked, this, &SettingsWindow::onChangePassword);
    connect(btnRevert, &QPushButton::clicked, this, &SettingsWindow::onRevertUsers);
    connect(btnSave,   &QPushButton::clicked, this, &SettingsWindow::onSaveUsers);

    tabs->addTab(wrapInScroll(page), tr("Usuarios"));
}

void SettingsWindow::onAddUser()
{
    bool ok = false;
    const QString user = QInputDialog::getText(this, tr("Nuevo usuario"),
                                               tr("Nombre de usuario:"), QLineEdit::Normal, "", &ok).trimmed();
    if (!ok || user.isEmpty()) return;

    const QString fullName = QInputDialog::getText(this, tr("Nuevo usuario"),
                                                   tr("Nombre completo (se muestra en la barra de estado):"),
                                                   QLineEdit::Normal, "", &ok).trimmed();
    if (!ok) return;

    const QString pwd = QInputDialog::getText(this, tr("Nuevo usuario"),
                                              tr("Contraseña:"), QLineEdit::Password, "", &ok);
    if (!ok || pwd.isEmpty()) return;

    const QStringList privs = {
        "1 — Usuario común",
        "2 — Operador",
        "3 — Administrador"
    };
    const QString privStr = QInputDialog::getItem(this, tr("Nuevo usuario"),
                                                  tr("Nivel de privilegio:"), privs, 0, false, &ok);
    if (!ok) return;
    const int priv = privStr.left(1).toInt();

    const QByteArray hash = QCryptographicHash::hash(pwd.toUtf8(), QCryptographicHash::Sha256);
    QSqlQuery q(db);
    q.prepare("INSERT INTO users (user, password, privilege, fullName) "
              "VALUES (:u, :p, :pr, :fn)");
    q.bindValue(":u",  user);
    q.bindValue(":p",  hash);
    q.bindValue(":pr", priv);
    q.bindValue(":fn", fullName);
    if (!q.exec()) {
        CenteredMessageBox::critical(this, tr("Error"),
                                     tr("No se pudo agregar el usuario:\n%1").arg(q.lastError().text()));
        return;
    }
    modelUsers->select();
    emit settingsChanged();
    CenteredMessageBox::information(this, tr("Usuario agregado"),
                                    tr("Usuario '%1' creado con privilegio %2%3.")
                                        .arg(user).arg(priv)
                                        .arg(fullName.isEmpty()
                                                 ? QString()
                                                 : tr(" y nombre '%1'").arg(fullName)));
}

void SettingsWindow::onDeleteUser()
{
    auto rows = tvUsers->selectionModel()->selectedRows();
    if (rows.isEmpty()) {
        CenteredMessageBox::information(this, tr("Eliminar usuario"),
                                        tr("Seleccione un usuario en la tabla."));
        return;
    }
    const QString name = modelUsers->data(rows.first().sibling(rows.first().row(), 0)).toString();
    if (name == loggedUser) {
        CenteredMessageBox::warning(this, tr("No permitido"),
                                    tr("No puede eliminar el usuario con el que está autenticado."));
        return;
    }
    if (CenteredMessageBox::question(this, tr("Eliminar usuario"),
                                     tr("¿Eliminar el usuario '%1'? Esta acción no se puede deshacer.").arg(name),
                                     QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes)
        return;
    QSqlQuery q(db);
    q.prepare("DELETE FROM users WHERE user = :u");
    q.bindValue(":u", name);
    if (!q.exec()) {
        CenteredMessageBox::critical(this, tr("Error"),
                                     tr("No se pudo eliminar:\n%1").arg(q.lastError().text()));
        return;
    }
    modelUsers->select();
    emit settingsChanged();
    CenteredMessageBox::information(this, tr("Usuario eliminado"),
                                    tr("Usuario '%1' eliminado.").arg(name));
}

void SettingsWindow::onChangePassword()
{
    auto rows = tvUsers->selectionModel()->selectedRows();
    if (rows.isEmpty()) {
        CenteredMessageBox::information(this, tr("Cambiar contraseña"),
                                        tr("Seleccione un usuario en la tabla."));
        return;
    }
    const QString targetUser = modelUsers->data(rows.first().sibling(rows.first().row(), 0)).toString();

    bool ok = false;
    const QString adminPwd = QInputDialog::getText(
        this, tr("Verificar identidad"),
        tr("Introduzca SU contraseña (administrador <b>%1</b>)\n"
           "para cambiar la contraseña de <b>%2</b>:")
            .arg(loggedUser, targetUser),
        QLineEdit::Password, "", &ok);
    if (!ok) return;
    if (adminPwd.isEmpty()) {
        CenteredMessageBox::warning(this, tr("Verificar identidad"),
                                    tr("La contraseña no puede estar vacía."));
        return;
    }

    {
        QSqlQuery q(db);
        q.prepare("SELECT password FROM users WHERE user = :u");
        q.bindValue(":u", loggedUser);
        if (!q.exec() || !q.next()) {
            CenteredMessageBox::critical(this, tr("Error"),
                                         tr("No se pudo verificar la identidad del administrador."));
            return;
        }
        const QByteArray storedHash = q.value(0).toByteArray();
        const QByteArray enteredHash =
            QCryptographicHash::hash(adminPwd.toUtf8(), QCryptographicHash::Sha256);
        if (storedHash != enteredHash) {
            QApplication::beep();
            CenteredMessageBox::critical(this, tr("Verificación fallida"),
                                         tr("La contraseña del administrador es incorrecta.\n\n"
                                            "No se ha cambiado ninguna contraseña."));
            return;
        }
    }

    const QString newPwd = QInputDialog::getText(
        this, tr("Cambiar contraseña"),
        tr("Nueva contraseña para '%1':").arg(targetUser),
        QLineEdit::Password, "", &ok);
    if (!ok || newPwd.isEmpty()) return;

    const QString confirmPwd = QInputDialog::getText(
        this, tr("Cambiar contraseña"),
        tr("Confirme la nueva contraseña para '%1':").arg(targetUser),
        QLineEdit::Password, "", &ok);
    if (!ok) return;
    if (newPwd != confirmPwd) {
        CenteredMessageBox::warning(this, tr("Cambiar contraseña"),
                                    tr("Las contraseñas no coinciden.\n\n"
                                       "No se ha cambiado nada."));
        return;
    }

    const QByteArray newHash =
        QCryptographicHash::hash(newPwd.toUtf8(), QCryptographicHash::Sha256);
    QSqlQuery q(db);
    q.prepare("UPDATE users SET password = :p WHERE user = :u");
    q.bindValue(":p", newHash);
    q.bindValue(":u", targetUser);
    if (!q.exec()) {
        CenteredMessageBox::critical(this, tr("Error"),
                                     tr("No se pudo actualizar la contraseña:\n%1")
                                         .arg(q.lastError().text()));
        return;
    }
    emit settingsChanged();
    CenteredMessageBox::information(this, tr("Contraseña actualizada"),
                                    tr("Se ha cambiado la contraseña de '%1'.").arg(targetUser));
}

void SettingsWindow::onSaveUsers()
{
    if (!modelUsers->submitAll()) {
        CenteredMessageBox::critical(this, tr("Error"),
                                     tr("No se pudieron guardar los cambios:\n%1")
                                         .arg(modelUsers->lastError().text()));
        modelUsers->revertAll();
        return;
    }
    modelUsers->select();
    emit settingsChanged();
    CenteredMessageBox::information(this, tr("Guardar"), tr("Usuarios actualizados."));
}

void SettingsWindow::onRevertUsers()
{
    modelUsers->revertAll();
    modelUsers->select();
}

//-----------------------------------------------------------
// Pestaña: HISTORIAL
//-----------------------------------------------------------
void SettingsWindow::buildHistoryTab(QTabWidget *tabs)
{
    auto *page   = new QWidget;
    auto *layout = new QVBoxLayout(page);

    auto *hint = new QLabel(tr(
                                "Vista del historial completo. Puede eliminar registros concretos "
                                "(selección múltiple) o purgar todo el historial. El historial "
                                "lo genera el monitoreo automáticamente."), page);
    hint->setWordWrap(true);
    layout->addWidget(hint);

    modelHist = new QSqlTableModel(this, db);
    modelHist->setTable("historial");
    modelHist->setEditStrategy(QSqlTableModel::OnManualSubmit);
    modelHist->select();

    tvHist = new QTableView(page);
    tvHist->setModel(modelHist);
    tvHist->setAlternatingRowColors(true);
    tvHist->setSelectionBehavior(QAbstractItemView::SelectRows);
    tvHist->setSelectionMode(QAbstractItemView::ExtendedSelection);
    tvHist->horizontalHeader()->setStretchLastSection(true);
    tvHist->resizeColumnsToContents();
    layout->addWidget(tvHist, 1);

    auto *btnLay     = new QHBoxLayout();
    auto *btnDelete  = makeIconButton(Icons::Delete,        tr("Eliminar seleccionadas"),     page);
    auto *btnRefresh = makeIconButton(Icons::Refresh,       tr("Recargar"),                   page);
    auto *btnPurge   = makeIconButton(Icons::DeleteHistory, tr("Purgar historial completo"),  page);
    btnLay->addWidget(btnDelete);
    btnLay->addWidget(btnRefresh);
    btnLay->addStretch();
    btnLay->addWidget(btnPurge);
    layout->addLayout(btnLay);

    connect(btnDelete,  &QPushButton::clicked, this, &SettingsWindow::onDeleteHistRows);
    connect(btnRefresh, &QPushButton::clicked, this, &SettingsWindow::onRefreshHistory);
    connect(btnPurge,   &QPushButton::clicked, this, &SettingsWindow::onPurgeHistory);

    tabs->addTab(wrapInScroll(page), tr("Historial"));
}

void SettingsWindow::onRefreshHistory() { modelHist->select(); }

void SettingsWindow::onDeleteHistRows()
{
    auto rows = tvHist->selectionModel()->selectedRows();
    if (rows.isEmpty()) {
        CenteredMessageBox::information(this, tr("Eliminar registros"),
                                        tr("Seleccione al menos una fila para eliminar."));
        return;
    }
    if (CenteredMessageBox::question(this, tr("Eliminar registros del historial"),
                                     tr("¿Eliminar %1 registro(s) seleccionado(s)?\n"
                                        "Esta acción no se puede deshacer.").arg(rows.size()),
                                     QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes)
        return;

    if (!db.transaction()) {
        CenteredMessageBox::critical(this, tr("Error"),
                                     tr("No se pudo iniciar la transacción: ") + db.lastError().text());
        return;
    }
    QSqlQuery q(db);
    q.prepare("DELETE FROM historial WHERE id = :id");
    for (const QModelIndex &idx : rows) {
        const int id = modelHist->data(modelHist->index(idx.row(), 0)).toInt();
        q.bindValue(":id", id);
        if (!q.exec()) {
            db.rollback();
            CenteredMessageBox::critical(this, tr("Error"),
                                         tr("No se pudo eliminar el registro id %1:\n%2")
                                             .arg(id).arg(q.lastError().text()));
            return;
        }
    }
    if (!db.commit()) {
        CenteredMessageBox::critical(this, tr("Error"),
                                     tr("No se pudo confirmar la transacción: ") + db.lastError().text());
        return;
    }
    modelHist->select();
    emit settingsChanged();
    CenteredMessageBox::information(this, tr("Registros eliminados"),
                                    tr("Se eliminaron %1 registro(s).").arg(rows.size()));
}

void SettingsWindow::onPurgeHistory()
{
    if (CenteredMessageBox::question(this, tr("Purgar historial"),
                                     tr("¿Eliminar TODOS los registros del historial?\n"
                                        "Esta acción no se puede deshacer."),
                                     QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes)
        return;
    QSqlQuery q(db);
    if (!q.exec("DELETE FROM historial")) {
        CenteredMessageBox::critical(this, tr("Error"),
                                     tr("No se pudo purgar el historial:\n%1").arg(q.lastError().text()));
        return;
    }
    modelHist->select();
    emit settingsChanged();
    CenteredMessageBox::information(this, tr("Historial purgado"),
                                    tr("El historial ha sido vaciado."));
}

//-----------------------------------------------------------
// Pestaña: GENERAL
//-----------------------------------------------------------
void SettingsWindow::buildGeneralTab(QTabWidget *tabs)
{
    auto *page   = new QWidget;
    auto *layout = new QVBoxLayout(page);
    layout->setSpacing(14);

    // ---------------- Apariencia ----------------
    auto *appearanceGroup = new QGroupBox(tr("Apariencia"), page);
    auto *appearanceForm  = new QFormLayout(appearanceGroup);

    themeModeCombo = new QComboBox(appearanceGroup);
    themeModeCombo->addItem(tr("Claro"),                QStringLiteral("light"));
    themeModeCombo->addItem(tr("Oscuro"),               QStringLiteral("dark"));
    themeModeCombo->addItem(tr("Sistema (automático)"), QStringLiteral("system"));

    const QString currentTheme =
        DatabaseHelper::getSetting(db, "themeMode", "system");
    if (const int idx = themeModeCombo->findData(currentTheme); idx >= 0)
        themeModeCombo->setCurrentIndex(idx);

    appearanceForm->addRow(tr("Modo de tema:"), themeModeCombo);

    auto *themeHint = new QLabel(tr(
                                     "El tema se aplica inmediatamente al combo, pero debe pulsar "
                                     "<b>Guardar configuración</b> (o Ctrl+S) para que se persista. "
                                     "Si cierra sin guardar, se revierte al tema anterior.<br>"
                                     "<i>«Sistema»</i> detecta automáticamente el esquema del SO "
                                     "(Windows, GNOME, KDE) y reacciona si cambia."), appearanceGroup);
    themeHint->setWordWrap(true);
    themeHint->setStyleSheet("color: #7f8c8d;");
    appearanceForm->addRow(themeHint);
    layout->addWidget(appearanceGroup);

    // ---------------- Temporizadores ----------------
    auto *timerGroup = new QGroupBox(tr("Temporizadores del sistema"), page);
    auto *timerForm  = new QFormLayout(timerGroup);

    m_timerSpins.clear();
    {
        QSqlQuery tq(db);
        if (tq.exec("SELECT timerName, value FROM timers ORDER BY timerName")) {
            while (tq.next()) {
                const QString name = tq.value(0).toString();
                const int val = tq.value(1).toInt();

                auto *spin = new QSpinBox(timerGroup);
                if (name == QLatin1String("mapRefreshTimer")) {
                    spin->setRange(5, 3600);
                } else {
                    spin->setRange(1, 86400);
                }
                spin->setSuffix(tr(" s"));
                spin->setValue(qMax(1, val));
                spin->setToolTip(timerFriendlyTooltip(name));

                const QString label = timerFriendlyLabel(name) + ":";
                timerForm->addRow(label, spin);
                m_timerSpins.insert(name, spin);
            }
        }
    }

    auto *timerHint = new QLabel(tr(
                                     "Los temporizadores controlan los intervalos internos del "
                                     "monitoreo, de la alarma y del refresco del mapa. El valor se "
                                     "interpreta en <b>segundos</b>. Los cambios se aplican al inicio "
                                     "del próximo ciclo."), timerGroup);
    timerHint->setWordWrap(true);
    timerHint->setStyleSheet("color: #7f8c8d;");
    timerForm->addRow(timerHint);
    layout->addWidget(timerGroup);

    // ---------------- Alarma sonora ----------------
    auto *alarmGroup = new QGroupBox(tr("Alarma sonora"), page);
    auto *alarmForm  = new QFormLayout(alarmGroup);

    const QString currentAlarm = DatabaseHelper::getSetting(db, "alarmFile");
#ifdef Q_OS_WIN
    QString currentTerminal = DatabaseHelper::getSetting(
        db, "preferredTerminal", QStringLiteral("MobaXterm"));
#endif

    alarmFileEdit = new QLineEdit(currentAlarm, alarmGroup);
    auto *btnBrowse = new QPushButton(tr("Examinar…"), alarmGroup);
    auto *fileLay = new QHBoxLayout();
    fileLay->addWidget(alarmFileEdit, 1);
    fileLay->addWidget(btnBrowse);
    alarmForm->addRow(tr("Archivo de sonido:"), fileLay);

    auto *alarmHint = new QLabel(tr(
                                     "El archivo seleccionado se usará para la alarma global "
                                     "de dispositivos offline."), alarmGroup);
    alarmHint->setWordWrap(true);
    alarmHint->setStyleSheet("color: #7f8c8d;");
    alarmForm->addRow(alarmHint);
    layout->addWidget(alarmGroup);

#ifdef Q_OS_WIN
    auto *termGroup = new QGroupBox(tr("Terminal de conexión remota"), page);
    auto *termForm  = new QFormLayout(termGroup);

    preferredTerminalCombo = new QComboBox(termGroup);
    preferredTerminalCombo->addItem(
        tr("MobaXterm  (recomendado — soporta SSH y Telnet)"),
        QStringLiteral("MobaXterm"));
    preferredTerminalCombo->addItem(
        tr("HyperTerminal  (solo Telnet; SSH usará MobaXterm)"),
        QStringLiteral("HyperTerminal"));

    if (const int idx = preferredTerminalCombo->findData(currentTerminal); idx >= 0)
        preferredTerminalCombo->setCurrentIndex(idx);

    termForm->addRow(tr("Aplicación preferida:"), preferredTerminalCombo);

    auto *termHint = new QLabel(tr(
                                    "<b>MobaXterm</b>: se usa para SSH y Telnet.<br>"
                                    "<b>HyperTerminal</b>: solo se usa para Telnet. Las conexiones SSH "
                                    "siempre se abrirán con MobaXterm (HyperTerminal no soporta SSH).<br><br>"
                                    "Los ejecutables deben estar en las carpetas "
                                    "<code>MobaXterm/</code> y <code>HyperTerminal/</code> junto a PingTool."), termGroup);
    termHint->setWordWrap(true);
    termForm->addRow(termHint);
    layout->addWidget(termGroup);
#endif

    auto *dbGroup = new QGroupBox(tr("Base de datos"), page);
    auto *dbForm  = new QFormLayout(dbGroup);

    dbModeCombo = new QComboBox(dbGroup);
    dbModeCombo->addItem(tr("SQLite local (database.db)"), QStringLiteral("sqlite"));
    dbModeCombo->addItem(tr("Servidor remoto (MySQL/MariaDB o PostgreSQL)"),
                         QStringLiteral("remote"));

    dbDriverCombo = new QComboBox(dbGroup);
    dbDriverCombo->addItem(tr("MySQL / MariaDB"), QStringLiteral("QMYSQL"));
    dbDriverCombo->addItem(tr("PostgreSQL"),      QStringLiteral("QPSQL"));

    dbHostEdit = new QLineEdit(dbGroup);
    dbHostEdit->setPlaceholderText(QStringLiteral("192.168.1.50"));

    dbPortSpin = new QSpinBox(dbGroup);
    dbPortSpin->setRange(1, 65535);
    dbPortSpin->setValue(3306);

    dbNameEdit = new QLineEdit(dbGroup);
    dbNameEdit->setPlaceholderText(QStringLiteral("pingtool"));

    dbUserEdit = new QLineEdit(dbGroup);
    dbUserEdit->setPlaceholderText(QStringLiteral("pingtool_user"));

    dbPasswordEdit = new QLineEdit(dbGroup);
    dbPasswordEdit->setEchoMode(QLineEdit::Password);

    dbForm->addRow(tr("Modo:"),          dbModeCombo);
    dbForm->addRow(tr("Motor:"),         dbDriverCombo);
    dbForm->addRow(tr("Host:"),          dbHostEdit);
    dbForm->addRow(tr("Puerto:"),        dbPortSpin);
    dbForm->addRow(tr("Base de datos:"), dbNameEdit);
    dbForm->addRow(tr("Usuario:"),       dbUserEdit);
    dbForm->addRow(tr("Contraseña:"),    dbPasswordEdit);

    auto *dbBtnLay  = new QHBoxLayout();
    auto *btnTestDb = makeIconButton(Icons::Plug, tr("Probar conexión"), dbGroup);
    dbBtnLay->addStretch();
    dbBtnLay->addWidget(btnTestDb);
    dbForm->addRow(dbBtnLay);

    auto *dbHint = new QLabel(tr(
                                  "Los cambios en la conexión <b>se aplican al reiniciar PingTool</b>.<br>"
                                  "Estos ajustes viven en <code>QSettings</code> (no en la tabla "
                                  "<code>settings</code>) porque la conexión debe resolverse "
                                  "antes de poder leer la base de datos.<br><br>"
                                  "Drivers necesarios:<br>"
                                  "  • Ubuntu: <code>sudo apt install libqt6sql6-mysql libqt6sql6-psql</code><br>"
                                  "  • Windows: vienen con el instalador de Qt."), dbGroup);
    dbHint->setWordWrap(true);
    dbHint->setStyleSheet("color: #7f8c8d;");
    dbForm->addRow(dbHint);
    layout->addWidget(dbGroup);

    const DbConfig cfg = DbConfig::load();
    dbModeCombo->setCurrentIndex(cfg.mode == DbConfig::Remote ? 1 : 0);
    if (!cfg.driver.isEmpty()) {
        if (const int i = dbDriverCombo->findData(cfg.driver); i >= 0)
            dbDriverCombo->setCurrentIndex(i);
    }
    dbHostEdit->setText(cfg.host);
    dbPortSpin->setValue(cfg.port > 0 ? cfg.port : 3306);
    dbNameEdit->setText(cfg.dbName);
    dbUserEdit->setText(cfg.user);
    dbPasswordEdit->setText(cfg.password);

    onDbModeChanged(dbModeCombo->currentIndex());

    connect(dbModeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &SettingsWindow::onDbModeChanged);
    connect(dbDriverCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &SettingsWindow::onDbDriverChanged);
    connect(btnTestDb, &QPushButton::clicked, this, &SettingsWindow::onTestDbConnection);
    connect(btnBrowse, &QPushButton::clicked, this, &SettingsWindow::onBrowseAlarm);
    connect(themeModeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &SettingsWindow::onThemeChanged);

    // ============================================================
    // Grupo "Mantenimiento"
    // ============================================================
    auto *maintGroup = new QGroupBox(tr("Mantenimiento"), page);
    auto *maintLay   = new QVBoxLayout(maintGroup);
    maintLay->setSpacing(8);

    auto *maintHint = new QLabel(tr(
                                     "Operaciones globales sobre la base de datos compartida. "
                                     "Afectan a <b>todas las instancias</b> (apps y servicio)."), maintGroup);
    maintHint->setWordWrap(true);
    maintHint->setStyleSheet("color:#7f8c8d;");
    maintLay->addWidget(maintHint);

    auto *maintBtnLay = new QHBoxLayout();
    auto *btnResetCount = makeIconButton(Icons::Reset,
                                         tr("Reiniciar contador de monitoreos"),
                                         maintGroup);
    auto *btnResetDb    = makeIconButton(Icons::Delete,
                                      tr("Renovar base de datos…"),
                                      maintGroup);
    btnResetCount->setToolTip(tr(
        "Pone a 0 el contador global de monitoreos (settings.monitorCount)."));
    btnResetDb->setToolTip(tr(
        "Borra historial, estado de equipos, alarmas, usuarios (excepto el actual), "
        "preferencias y temporizadores. Preserva la identidad de los equipos."));
    maintBtnLay->addWidget(btnResetCount);
    maintBtnLay->addWidget(btnResetDb);
    maintBtnLay->addStretch();
    maintLay->addLayout(maintBtnLay);

    connect(btnResetCount, &QPushButton::clicked,
            this, &SettingsWindow::onResetMonitorCount);
    connect(btnResetDb,    &QPushButton::clicked,
            this, &SettingsWindow::onResetDatabase);

    layout->addWidget(maintGroup);

    // ---- Botón Guardar ----
    auto *btnSave = makeIconButton(Icons::Save,
                                   tr("Guardar configuración"), page);
    btnSave->setToolTip(tr("Guardar configuración (Ctrl+S)"));
    layout->addWidget(btnSave, 0, Qt::AlignRight);
    layout->addStretch();
    connect(btnSave, &QPushButton::clicked, this, &SettingsWindow::onSaveGeneral);

    tabs->addTab(wrapInScroll(page), tr("General"));
}

//-----------------------------------------------------------
// Pestaña: RESPALDO
//-----------------------------------------------------------
void SettingsWindow::buildBackupTab(QTabWidget *tabs)
{
    auto *page   = new QWidget;
    auto *layout = new QVBoxLayout(page);
    layout->setSpacing(14);

    // -------- Grupo: Backup manual --------
    auto *manualGroup = new QGroupBox(tr("Respaldo manual"), page);
    auto *manualLay   = new QVBoxLayout(manualGroup);
    manualLay->setSpacing(8);

    auto *manualHint = new QLabel(tr(
                                      "Genera una copia de la base de datos en formato <b>.sql</b> "
                                      "(y opcionalmente comprimida en <b>.zip</b>).<br>"
                                      "El archivo se guarda en el directorio configurado abajo."), manualGroup);
    manualHint->setWordWrap(true);
    manualHint->setStyleSheet("color:#7f8c8d;");
    manualLay->addWidget(manualHint);

    auto *manualBtnLay = new QHBoxLayout();
    m_backupNowBtn = makeIconButton(Icons::Save, tr("Hacer backup ahora"), manualGroup);
    m_backupNowBtn->setToolTip(tr("Ejecuta un backup inmediato y lo guarda en disco."));
    manualBtnLay->addWidget(m_backupNowBtn);
    manualBtnLay->addStretch();
    manualLay->addLayout(manualBtnLay);

    m_backupStatusLabel = new QLabel(manualGroup);
    m_backupStatusLabel->setWordWrap(true);
    m_backupStatusLabel->setStyleSheet("color:#27ae60; font-weight:600;");
    manualLay->addWidget(m_backupStatusLabel);

    m_backupLastRunLabel = new QLabel(manualGroup);
    m_backupLastRunLabel->setWordWrap(true);
    m_backupLastRunLabel->setStyleSheet("color:#7f8c8d; font-size:9pt;");
    manualLay->addWidget(m_backupLastRunLabel);

    connect(m_backupNowBtn, &QPushButton::clicked,
            this, &SettingsWindow::onBackupNow);

    layout->addWidget(manualGroup);

    // -------- Grupo: Backup automático --------
    auto *autoGroup = new QGroupBox(tr("Respaldo automático programado"), page);
    auto *autoForm  = new QFormLayout(autoGroup);
    autoForm->setSpacing(8);

    m_backupEnabledCheck = new QCheckBox(
        tr("Habilitar backup automático"), autoGroup);
    autoForm->addRow(m_backupEnabledCheck);

    m_backupFreqCombo = new QComboBox(autoGroup);
    m_backupFreqCombo->addItem(tr("Diario"),    QStringLiteral("daily"));
    m_backupFreqCombo->addItem(tr("Semanal"),   QStringLiteral("weekly"));
    m_backupFreqCombo->addItem(tr("Mensual"),   QStringLiteral("monthly"));
    m_backupFreqCombo->addItem(tr("Deshabilitado"), QStringLiteral("disabled"));
    autoForm->addRow(tr("Frecuencia:"), m_backupFreqCombo);

    m_backupHourSpin = new QSpinBox(autoGroup);
    m_backupHourSpin->setRange(0, 23);
    m_backupHourSpin->setSuffix(tr(":00 h"));
    m_backupHourSpin->setToolTip(tr(
        "Hora del día (0-23) en la que se ejecutará el backup. "
        "Se recomienda una hora de baja actividad."));
    autoForm->addRow(tr("Hora de ejecución:"), m_backupHourSpin);

    m_backupDayOfWeekLabel = new QLabel(tr("Día de la semana:"), autoGroup);
    m_backupDayOfWeekCombo = new QComboBox(autoGroup);
    m_backupDayOfWeekCombo->addItem(tr("Lunes"),    0);
    m_backupDayOfWeekCombo->addItem(tr("Martes"),   1);
    m_backupDayOfWeekCombo->addItem(tr("Miércoles"),2);
    m_backupDayOfWeekCombo->addItem(tr("Jueves"),   3);
    m_backupDayOfWeekCombo->addItem(tr("Viernes"),  4);
    m_backupDayOfWeekCombo->addItem(tr("Sábado"),   5);
    m_backupDayOfWeekCombo->addItem(tr("Domingo"),  6);
    autoForm->addRow(m_backupDayOfWeekLabel, m_backupDayOfWeekCombo);

    m_backupDayOfMonthLabel = new QLabel(tr("Día del mes:"), autoGroup);
    m_backupDayOfMonthSpin = new QSpinBox(autoGroup);
    m_backupDayOfMonthSpin->setRange(1, 28);
    m_backupDayOfMonthSpin->setToolTip(tr(
        "Se limita a 28 para evitar problemas con meses cortos."));
    autoForm->addRow(m_backupDayOfMonthLabel, m_backupDayOfMonthSpin);

    m_backupMaxKeepSpin = new QSpinBox(autoGroup);
    m_backupMaxKeepSpin->setRange(1, 365);
    m_backupMaxKeepSpin->setSuffix(tr(" copias"));
    m_backupMaxKeepSpin->setToolTip(tr(
        "Número máximo de copias a conservar. Las más antiguas se "
        "eliminan automáticamente tras cada backup."));
    autoForm->addRow(tr("Conservar últimas:"), m_backupMaxKeepSpin);

    m_backupCompressCheck = new QCheckBox(
        tr("Comprimir en ZIP (recomendado)"), autoGroup);
    autoForm->addRow(m_backupCompressCheck);

    auto *dirLay = new QHBoxLayout();
    m_backupDirEdit = new QLineEdit(autoGroup);
    m_backupDirEdit->setPlaceholderText(
        tr("(vacío = %1)").arg(BackupManager::defaultBackupDir()));
    auto *btnBrowse = new QPushButton(tr("Examinar…"), autoGroup);
    dirLay->addWidget(m_backupDirEdit, 1);
    dirLay->addWidget(btnBrowse);
    autoForm->addRow(tr("Directorio:"), dirLay);

    auto *autoHint = new QLabel(tr(
                                    "El backup automático solo se ejecuta si la aplicación está "
                                    "abierta (o el servicio de vigilancia está activo). Si el "
                                    "equipo está apagado a la hora programada, el backup se "
                                    "ejecutará en cuanto se abra la app ese mismo día."), autoGroup);
    autoHint->setWordWrap(true);
    autoHint->setStyleSheet("color:#7f8c8d;");
    autoForm->addRow(autoHint);

    auto *btnSaveBackup = makeIconButton(Icons::Save,
                                         tr("Guardar configuración de respaldo"),
                                         autoGroup);
    btnSaveBackup->setToolTip(tr("Guardar configuración de respaldo (Ctrl+S)"));
    autoForm->addRow(btnSaveBackup);

    connect(btnSaveBackup,    &QPushButton::clicked,
            this, &SettingsWindow::onSaveBackup);
    connect(btnBrowse,        &QPushButton::clicked,
            this, &SettingsWindow::onBackupBrowseDir);
    connect(m_backupFreqCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &SettingsWindow::onBackupFreqChanged);

    layout->addWidget(autoGroup);

    // ============================================================
    // [NEW] Grupo: Rutas de las herramientas de volcado
    // ============================================================
    auto *toolsGroup = new QGroupBox(
        tr("Herramientas de volcado (MySQL / PostgreSQL)"), page);
    auto *toolsForm = new QFormLayout(toolsGroup);
    toolsForm->setSpacing(8);

    auto *toolsHint = new QLabel(tr(
                                     "PingTool busca <code>mysqldump</code> y <code>pg_dump</code> "
                                     "automáticamente en:<br>"
                                     "&nbsp;&nbsp;• Junto al ejecutable de PingTool<br>"
                                     "&nbsp;&nbsp;• El <code>PATH</code> del sistema<br>"
                                     "&nbsp;&nbsp;• <b>Windows:</b> instalaciones estándar de MySQL "
                                     "Server, MariaDB, XAMPP, WAMP, Laragon, Chocolatey y "
                                     "PostgreSQL<br><br>"
                                     "Si tu instalación está en una ruta no estándar, especifícala "
                                     "aquí manualmente (ruta absoluta al ejecutable)."), toolsGroup);
    toolsHint->setWordWrap(true);
    toolsHint->setStyleSheet("color:#7f8c8d; font-size:9pt;");
    toolsForm->addRow(toolsHint);

    // --- mysqldump ---
    auto *mysqlLay = new QHBoxLayout();
    m_mysqldumpPathEdit = new QLineEdit(toolsGroup);
    m_mysqldumpPathEdit->setPlaceholderText(
        tr("(vacío = autodetectar) — ej. C:\\Program Files\\MySQL\\MySQL Server 8.0\\bin\\mysqldump.exe"));
    auto *btnBrowseMysql = new QPushButton(tr("Examinar…"), toolsGroup);
    mysqlLay->addWidget(m_mysqldumpPathEdit, 1);
    mysqlLay->addWidget(btnBrowseMysql);
    toolsForm->addRow(tr("Ruta de mysqldump:"), mysqlLay);

    // --- pg_dump ---
    auto *pgLay = new QHBoxLayout();
    m_pgdumpPathEdit = new QLineEdit(toolsGroup);
    m_pgdumpPathEdit->setPlaceholderText(
        tr("(vacío = autodetectar) — ej. C:\\Program Files\\PostgreSQL\\16\\bin\\pg_dump.exe"));
    auto *btnBrowsePg = new QPushButton(tr("Examinar…"), toolsGroup);
    pgLay->addWidget(m_pgdumpPathEdit, 1);
    pgLay->addWidget(btnBrowsePg);
    toolsForm->addRow(tr("Ruta de pg_dump:"), pgLay);

    auto *btnTestTools = makeIconButton(Icons::Plug,
                                        tr("Probar herramientas"),
                                        toolsGroup);
    btnTestTools->setToolTip(tr(
        "Ejecuta `--version` sobre las rutas configuradas y muestra "
        "el resultado de la detección automática."));
    toolsForm->addRow(btnTestTools);

    connect(btnBrowseMysql, &QPushButton::clicked,
            this, &SettingsWindow::onBrowseMysqldump);
    connect(btnBrowsePg,    &QPushButton::clicked,
            this, &SettingsWindow::onBrowsePgdump);
    connect(btnTestTools,   &QPushButton::clicked,
            this, &SettingsWindow::onTestDumpTools);

    layout->addWidget(toolsGroup);
    layout->addStretch();

    // -------- Cargar valores actuales --------
    m_backupEnabledCheck->setChecked(BackupManager::loadEnabled(db));

    const QString freq = BackupManager::frequencyToString(
        BackupManager::loadFrequency(db));
    if (const int i = m_backupFreqCombo->findData(freq); i >= 0)
        m_backupFreqCombo->setCurrentIndex(i);

    m_backupHourSpin->setValue(BackupManager::loadHour(db));
    m_backupDayOfWeekCombo->setCurrentIndex(
        qBound(0, BackupManager::loadDayOfWeek(db), 6));
    m_backupDayOfMonthSpin->setValue(
        qMax(1, BackupManager::loadDayOfMonth(db)));
    m_backupMaxKeepSpin->setValue(BackupManager::loadMaxKeep(db));
    m_backupCompressCheck->setChecked(BackupManager::loadCompressZip(db));
    m_backupDirEdit->setText(BackupManager::loadBackupDir(db));

    // [NEW] Rutas manuales de las herramientas de volcado
    m_mysqldumpPathEdit->setText(
        DatabaseHelper::getSetting(db, QStringLiteral("mysqldumpPath")));
    m_pgdumpPathEdit->setText(
        DatabaseHelper::getSetting(db, QStringLiteral("pgdumpPath")));

    onBackupFreqChanged(m_backupFreqCombo->currentIndex());

    tabs->addTab(wrapInScroll(page), tr("Respaldo"));
}

// ============================================================
// Slots de la pestaña Respaldo
// ============================================================
void SettingsWindow::onBackupFreqChanged(int index)
{
    if (!m_backupFreqCombo) return;
    const QString freq = m_backupFreqCombo->itemData(index).toString();
    const bool isWeekly  = (freq == "weekly");
    const bool isMonthly = (freq == "monthly");

    if (m_backupDayOfWeekLabel)  m_backupDayOfWeekLabel->setVisible(isWeekly);
    if (m_backupDayOfWeekCombo)  m_backupDayOfWeekCombo->setVisible(isWeekly);
    if (m_backupDayOfMonthLabel) m_backupDayOfMonthLabel->setVisible(isMonthly);
    if (m_backupDayOfMonthSpin)  m_backupDayOfMonthSpin->setVisible(isMonthly);
}

void SettingsWindow::onBackupBrowseDir()
{
    if (!m_backupDirEdit) return;
    const QString start = m_backupDirEdit->text().isEmpty()
                              ? BackupManager::defaultBackupDir()
                              : m_backupDirEdit->text();
    const QString dir = QFileDialog::getExistingDirectory(
        this, tr("Seleccionar directorio de respaldos"), start);
    if (!dir.isEmpty())
        m_backupDirEdit->setText(dir);
}

void SettingsWindow::onBackupNow()
{
    QApplication::setOverrideCursor(Qt::WaitCursor);
    if (m_backupNowBtn) m_backupNowBtn->setEnabled(false);
    if (m_backupStatusLabel) {
        m_backupStatusLabel->setStyleSheet("color:#7f8c8d; font-weight:600;");
        m_backupStatusLabel->setText(tr("Generando backup, por favor espere…"));
    }
    QApplication::processEvents();

    const QString dir = (m_backupDirEdit && !m_backupDirEdit->text().isEmpty())
                            ? m_backupDirEdit->text()
                            : BackupManager::defaultBackupDir();
    const bool compress = m_backupCompressCheck
                              ? m_backupCompressCheck->isChecked()
                              : true;

    QString err;
    const QString path = BackupManager::backupNow(db, dir, compress, &err);

    QApplication::restoreOverrideCursor();
    if (m_backupNowBtn) m_backupNowBtn->setEnabled(true);

    if (path.isEmpty()) {
        if (m_backupStatusLabel) {
            m_backupStatusLabel->setStyleSheet("color:#e74c3c; font-weight:600;");
            m_backupStatusLabel->setText(
                tr("❌ Error al generar el backup: %1").arg(err.toHtmlEscaped()));
        }
        CenteredMessageBox::critical(this, tr("Backup"),
                                     tr("No se pudo generar el backup:\n\n%1")
                                         .arg(err));
        return;
    }

    DatabaseHelper::setSetting(
        db, QStringLiteral("backupLastRun"),
        QDateTime::currentDateTime().toString(Qt::ISODate));

    if (m_backupStatusLabel) {
        m_backupStatusLabel->setStyleSheet("color:#27ae60; font-weight:600;");
        m_backupStatusLabel->setText(
            tr("✅ Backup generado correctamente."));
    }
    refreshBackupStatus();

    CenteredMessageBox::information(
        this, tr("Backup"),
        tr("Backup generado correctamente:\n\n%1")
            .arg(QDir::toNativeSeparators(path)));
}

void SettingsWindow::refreshBackupStatus()
{
    if (!m_backupStatusLabel || !m_backupLastRunLabel) return;

    const QDateTime lastRun = BackupManager::loadLastRun(db);
    const QString dir = BackupManager::loadBackupDir(db).isEmpty()
                            ? BackupManager::defaultBackupDir()
                            : BackupManager::loadBackupDir(db);
    const int keep = BackupManager::loadMaxKeep(db);

    if (lastRun.isValid()) {
        m_backupLastRunLabel->setText(
            tr("Último backup: <b>%1</b><br>Directorio: <code>%2</code><br>"
               "Copias a conservar: %3")
                .arg(lastRun.toString("dd/MM/yyyy HH:mm:ss"),
                     QDir::toNativeSeparators(dir).toHtmlEscaped())
                .arg(keep));
    } else {
        m_backupLastRunLabel->setText(
            tr("Aún no se ha ejecutado ningún backup.<br>"
               "Directorio: <code>%1</code><br>Copias a conservar: %2")
                .arg(QDir::toNativeSeparators(dir).toHtmlEscaped())
                .arg(keep));
    }
    if (m_backupStatusLabel)
        m_backupStatusLabel->clear();
}

void SettingsWindow::onSaveBackup()
{
    const QString freq = m_backupFreqCombo
                             ? m_backupFreqCombo->currentData().toString()
                             : QStringLiteral("disabled");
    const bool enabled = m_backupEnabledCheck
                             ? m_backupEnabledCheck->isChecked()
                             : false;
    const int hour       = m_backupHourSpin        ? m_backupHourSpin->value()        : 2;
    const int dow        = m_backupDayOfWeekCombo  ? m_backupDayOfWeekCombo->currentData().toInt() : 0;
    const int dom        = m_backupDayOfMonthSpin  ? m_backupDayOfMonthSpin->value()  : 1;
    const int maxKeep    = m_backupMaxKeepSpin     ? m_backupMaxKeepSpin->value()     : 10;
    const bool compress  = m_backupCompressCheck   ? m_backupCompressCheck->isChecked() : true;
    const QString dir    = m_backupDirEdit ? m_backupDirEdit->text().trimmed() : QString();
    // [NEW] Rutas manuales
    const QString mysqldumpPath = m_mysqldumpPathEdit
                                      ? m_mysqldumpPathEdit->text().trimmed()
                                      : QString();
    const QString pgdumpPath    = m_pgdumpPathEdit
                                   ? m_pgdumpPathEdit->text().trimmed()
                                   : QString();

    if (CenteredMessageBox::question(
            this, tr("Guardar configuración de respaldo"),
            tr("¿Guardar la configuración de respaldo actual?\n\n"
               "Los cambios se aplicarán de inmediato al planificador."),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::Yes)
        != QMessageBox::Yes)
        return;

    if (!db.transaction()) {
        CenteredMessageBox::critical(
            this, tr("Error"),
            tr("No se pudo iniciar la transacción:\n%1").arg(db.lastError().text()));
        return;
    }

    bool ok = true;
    QString firstErr;

    auto save = [&](const QString &key, const QString &value) {
        QString err;
        if (!DatabaseHelper::setSetting(db, key, value, &err)) {
            if (firstErr.isEmpty()) firstErr = key + ": " + err;
            ok = false;
        }
    };

    save("backupEnabled",     enabled ? "1" : "0");
    save("backupFrequency",   freq);
    save("backupHour",        QString::number(hour));
    save("backupDayOfWeek",   QString::number(dow));
    save("backupDayOfMonth",  QString::number(dom));
    save("backupMaxKeep",     QString::number(maxKeep));
    save("backupCompressZip", compress ? "1" : "0");
    save("backupDir",         dir);
    // [NEW]
    save("mysqldumpPath",     mysqldumpPath);
    save("pgdumpPath",        pgdumpPath);

    if (!ok || !db.commit()) {
        db.rollback();
        CenteredMessageBox::critical(
            this, tr("Error"),
            tr("No se pudo guardar la configuración de respaldo:\n\n%1")
                .arg(firstErr.isEmpty() ? db.lastError().text() : firstErr));
        return;
    }

    emit settingsChanged();
    refreshBackupStatus();

    CenteredMessageBox::information(
        this, tr("Respaldo"),
        tr("Configuración de respaldo guardada.\n\n"
           "El planificador automático se ha recargado con los nuevos valores."));
}

// ============================================================
// [NEW] Slots de herramientas de volcado
// ============================================================
void SettingsWindow::onBrowseMysqldump()
{
    if (!m_mysqldumpPathEdit) return;
    const QString start = m_mysqldumpPathEdit->text().isEmpty()
                              ? QStringLiteral("C:/Program Files")
                              : m_mysqldumpPathEdit->text();
    const QString path = QFileDialog::getOpenFileName(
        this, tr("Seleccionar mysqldump.exe"), start,
        tr("Ejecutables (*.exe);;Todos los archivos (*.*)"));
    if (!path.isEmpty())
        m_mysqldumpPathEdit->setText(QDir::toNativeSeparators(path));
}

void SettingsWindow::onBrowsePgdump()
{
    if (!m_pgdumpPathEdit) return;
    const QString start = m_pgdumpPathEdit->text().isEmpty()
                              ? QStringLiteral("C:/Program Files")
                              : m_pgdumpPathEdit->text();
    const QString path = QFileDialog::getOpenFileName(
        this, tr("Seleccionar pg_dump.exe"), start,
        tr("Ejecutables (*.exe);;Todos los archivos (*.*)"));
    if (!path.isEmpty())
        m_pgdumpPathEdit->setText(QDir::toNativeSeparators(path));
}

void SettingsWindow::onTestDumpTools()
{
    QString report;

    auto test = [&](const QString &tool, const QString &settingKey,
                    QLineEdit *edit, const QString &label) {
        // Guardar temporalmente el setting para que resolveDumpTool lo lea
        if (edit) {
            DatabaseHelper::setSetting(
                db, settingKey, edit->text().trimmed());
        }

        QString debugInfo;
        const QString resolved = BackupManager::resolveDumpTool(
            tool, &db, &debugInfo);

        report += QStringLiteral("<b>%1</b><br>").arg(label);

        if (resolved.isEmpty()) {
            report += QStringLiteral(
                          "<span style='color:#e74c3c;'>✕ No encontrado</span><br>"
                          "<span style='font-size:9pt;'>Búsquedas:<br>%1</span><br><br>")
                          .arg(debugInfo.toHtmlEscaped()
                                   .replace('\n', QLatin1String("<br>")));
            return;
        }

        report += QStringLiteral(
                      "<span style='color:#27ae60;'>✓ Encontrado:</span> "
                      "<code>%1</code><br>")
                      .arg(resolved.toHtmlEscaped());

        // Ejecutar --version
        QProcess p;
        p.start(resolved, {QStringLiteral("--version")});
        if (p.waitForFinished(5000) && p.exitCode() == 0) {
            const QString out = QString::fromLocal8Bit(
                                    p.readAllStandardOutput()).trimmed();
            report += QStringLiteral(
                          "<span style='font-size:9pt; color:#7f8c8d;'>%1</span><br><br>")
                          .arg(out.toHtmlEscaped());
        } else {
            report += QStringLiteral(
                "<span style='color:#e74c3c;'>⚠ El archivo existe "
                "pero no respondió a --version</span><br><br>");
        }
    };

    // MySQL
    test(QStringLiteral("mysqldump"),
         QStringLiteral("mysqldumpPath"),
         m_mysqldumpPathEdit,
         tr("mysqldump (MySQL / MariaDB)"));

    // PostgreSQL
    test(QStringLiteral("pg_dump"),
         QStringLiteral("pgdumpPath"),
         m_pgdumpPathEdit,
         tr("pg_dump (PostgreSQL)"));

    CenteredMessageBox::information(
        this, tr("Probar herramientas de volcado"), report);
}

//-----------------------------------------------------------
// Pestaña: SERVICIO DEL SISTEMA
//-----------------------------------------------------------
void SettingsWindow::buildServiceTab(QTabWidget *tabs)
{
    auto *page   = new QWidget;
    auto *layout = new QVBoxLayout(page);
    layout->setSpacing(14);

    auto *introGroup = new QGroupBox(tr("Servicio de vigilancia"), page);
    auto *introLay   = new QVBoxLayout(introGroup);
    introLay->setSpacing(10);

    auto *intro = new QLabel(tr(
                                 "El <b>servicio de vigilancia</b> (<code>pingtool_service</code>) "
                                 "monitorea la red cuando ninguna ventana de PingTool está abierta. "
                                 "Se instala en el sistema y arranca automáticamente con el equipo."
                                 "<br><br>"
                                 "<b>Importante:</b> instálalo <u>solo en el servidor de BD</u>, no "
                                 "en los clientes. Los clientes leen el estado de la BD, y es el "
                                 "servicio del servidor quien la mantiene actualizada."), introGroup);
    intro->setWordWrap(true);
    introLay->addWidget(intro);

    auto *sep = new QFrame(introGroup);
    sep->setFrameShape(QFrame::HLine);
    sep->setFrameShadow(QFrame::Sunken);
    introLay->addWidget(sep);

    m_svcStatusLabel = new QLabel(introGroup);
    QFont f = m_svcStatusLabel->font();
    f.setPointSizeF(f.pointSizeF() + 1.5);
    f.setBold(true);
    m_svcStatusLabel->setFont(f);
    introLay->addWidget(m_svcStatusLabel);

    m_svcDetailLabel = new QLabel(introGroup);
    m_svcDetailLabel->setWordWrap(true);
    m_svcDetailLabel->setStyleSheet("color:#7f8c8d; font-size:9pt;");
    introLay->addWidget(m_svcDetailLabel);

    layout->addWidget(introGroup);

    auto *btnGroup = new QGroupBox(tr("Acciones"), page);
    auto *btnRow   = new QHBoxLayout(btnGroup);
    btnRow->setSpacing(8);

    m_svcBtnInstall   = makeIconButton(Icons::Add,       tr("Instalar"),    btnGroup);
    m_svcBtnUninstall = makeIconButton(Icons::Delete,    tr("Desinstalar"), btnGroup);
    m_svcBtnStart     = makeIconButton(Icons::PingStart, tr("Iniciar"),     btnGroup);
    m_svcBtnStop      = makeIconButton(Icons::PingStop,  tr("Detener"),     btnGroup);
    m_svcBtnRefresh   = makeIconButton(Icons::Refresh,   tr("Actualizar"),  btnGroup);

    btnRow->addWidget(m_svcBtnInstall);
    btnRow->addWidget(m_svcBtnUninstall);
    btnRow->addSpacing(8);
    btnRow->addWidget(m_svcBtnStart);
    btnRow->addWidget(m_svcBtnStop);
    btnRow->addStretch(1);
    btnRow->addWidget(m_svcBtnRefresh);
    layout->addWidget(btnGroup);

    auto *hint = new QLabel(tr(
                                "Requiere privilegios de administrador (se solicitan al confirmar "
                                "cada acción mediante <code>pkexec</code> en Linux o UAC en Windows)."
                                "<br><br>"
                                "Al instalar el servicio desde aquí, la configuración de BD actual "
                                "se exporta automáticamente al archivo del sistema "
                                "(<code>/etc/PingTool/PingTool.conf</code> en Linux o "
                                "<code>C:\\ProgramData\\PingTool\\PingTool.ini</code> en Windows) "
                                "para que el servicio se conecte a la misma BD."), page);
    hint->setWordWrap(true);
    hint->setStyleSheet("color: #7f8c8d;");
    layout->addWidget(hint);

    layout->addStretch();

    connect(m_svcBtnInstall,   &QPushButton::clicked, this, &SettingsWindow::onSvcInstall);
    connect(m_svcBtnUninstall, &QPushButton::clicked, this, &SettingsWindow::onSvcUninstall);
    connect(m_svcBtnStart,     &QPushButton::clicked, this, &SettingsWindow::onSvcStart);
    connect(m_svcBtnStop,      &QPushButton::clicked, this, &SettingsWindow::onSvcStop);
    connect(m_svcBtnRefresh,   &QPushButton::clicked, this, &SettingsWindow::refreshServiceStatus);

    refreshServiceStatus();

    tabs->addTab(wrapInScroll(page), tr("Servicio del sistema"));
}

void SettingsWindow::refreshServiceStatus()
{
    QString detail;
    const auto st = ServiceControl::queryStatus(&detail);

    QString text, color;
    switch (st) {
    case ServiceControl::Running:      text = tr("● En ejecución");  color = "#27ae60"; break;
    case ServiceControl::Stopped:      text = tr("○ Detenido");      color = "#f39c12"; break;
    case ServiceControl::NotInstalled: text = tr("✕ No instalado");  color = "#e74c3c"; break;
    default:                           text = tr("? Desconocido");   color = "#7f8c8d"; break;
    }

    if (m_svcStatusLabel) {
        m_svcStatusLabel->setText(text);
        m_svcStatusLabel->setStyleSheet(QString("color:%1;").arg(color));
    }
    if (m_svcDetailLabel)
        m_svcDetailLabel->setText(detail);

    if (m_svcBtnInstall)
        m_svcBtnInstall->setEnabled(st == ServiceControl::NotInstalled ||
                                    st == ServiceControl::Unknown);
    if (m_svcBtnUninstall)
        m_svcBtnUninstall->setEnabled(st == ServiceControl::Running ||
                                      st == ServiceControl::Stopped);
    if (m_svcBtnStart)
        m_svcBtnStart->setEnabled(st == ServiceControl::Stopped);
    if (m_svcBtnStop)
        m_svcBtnStop->setEnabled(st == ServiceControl::Running);
}

// ============================================================
// Resto de slots del servicio + general + mantenimiento
// ============================================================
void SettingsWindow::onSvcInstall()
{
    const DbConfig cfg = DbConfig::load();
    if (cfg.mode == DbConfig::Remote) {
        const int r = CenteredMessageBox::question(
            this, tr("Instalación en el cliente"),
            tr("La base de datos configurada es REMOTA:\n\n  %1\n\n"
               "El servicio de vigilancia se instalará en ESTA máquina (el cliente), "
               "NO en el servidor de BD.\n\n"
               "El servicio está pensado para ejecutarse SOLO en el servidor, para "
               "monitorear la red cuando ningún cliente está abierto. Instalarlo en "
               "un cliente no aporta nada y duplica tráfico de ping.\n\n"
               "Para instalarlo en el servidor, copia pingtool_service allí y ejecuta:\n"
               "  sudo pingtool_service --install      (Linux)\n"
               "  pingtool_service.exe --install       (Windows)\n\n"
               "¿Instalarlo de todos modos en esta máquina?")
                .arg(cfg.description()),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
        if (r != QMessageBox::Yes)
            return;
    }

    const QString tmpCfg =
        QDir(QStandardPaths::writableLocation(QStandardPaths::TempLocation))
            .filePath(QStringLiteral("pingtool_install_%1.ini")
                          .arg(QCoreApplication::applicationPid()));
    DbConfig::load().saveTo(tmpCfg);

    runElevatedService({"--install", "--config-src", tmpCfg});
    QFile::remove(tmpCfg);

    refreshServiceStatus();
}

void SettingsWindow::onSvcUninstall()
{
    if (CenteredMessageBox::question(this, tr("Desinstalar servicio"),
                                     tr("¿Eliminar el servicio del sistema?\n\n"
                                        "El monitoreo en segundo plano dejará de funcionar "
                                        "cuando no haya ninguna ventana de PingTool abierta."),
                                     QMessageBox::Yes | QMessageBox::No, QMessageBox::No)
        != QMessageBox::Yes)
        return;
    runElevatedService({"--uninstall"});
    refreshServiceStatus();
}

void SettingsWindow::onSvcStart()
{
    runElevatedService({"--start"});
    refreshServiceStatus();
}

void SettingsWindow::onSvcStop()
{
    if (CenteredMessageBox::question(this, tr("Detener servicio"),
                                     tr("¿Detener el servicio hasta el próximo arranque?\n\n"
                                        "Se reanudará automáticamente al reiniciar el equipo."),
                                     QMessageBox::Yes | QMessageBox::No, QMessageBox::No)
        != QMessageBox::Yes)
        return;
    runElevatedService({"--stop"});
    refreshServiceStatus();
}

void SettingsWindow::runElevatedService(const QStringList &args)
{
    const QString exe = ServiceControl::executablePath();
    if (!QFileInfo::exists(exe)) {
        CenteredMessageBox::critical(
            this, tr("Servicio"),
            tr("No se encuentra el ejecutable:\n%1\n\n"
               "Compile el proyecto con -DBUILD_SERVICE=ON "
               "y coloque pingtool_service junto a PingTool.")
                .arg(exe));
        return;
    }

    QApplication::setOverrideCursor(Qt::WaitCursor);
    QApplication::processEvents();

#ifdef Q_OS_WIN
    auto quoteArg = [](const QString &a) -> QString {
        if (a.isEmpty() || a.contains(' ') || a.contains('\t') || a.contains('"')) {
            QString escaped = a;
            escaped.replace("\"", "\\\"");
            return "\"" + escaped + "\"";
        }
        return a;
    };

    QStringList quoted;
    quoted.reserve(args.size());
    for (const QString &a : args)
        quoted << quoteArg(a);
    const QString params = quoted.join(' ');

    SHELLEXECUTEINFOW sei = {};
    sei.cbSize         = sizeof(sei);
    sei.fMask          = SEE_MASK_NOCLOSEPROCESS;
    sei.lpVerb         = L"runas";
    const std::wstring wexe    = exe.toStdWString();
    const std::wstring wparams = params.toStdWString();
    const std::wstring wdir    = QFileInfo(exe).absolutePath().toStdWString();
    sei.lpFile       = wexe.c_str();
    sei.lpParameters = wparams.c_str();
    sei.lpDirectory  = wdir.c_str();
    sei.nShow        = SW_HIDE;

    QApplication::restoreOverrideCursor();

    if (!ShellExecuteExW(&sei)) {
        const DWORD err = GetLastError();
        if (err == ERROR_CANCELLED) return;
        CenteredMessageBox::critical(this, tr("Servicio"),
                                     tr("No se pudo elevar privilegios (error %1).").arg(err));
        return;
    }

    if (sei.hProcess) {
        WaitForSingleObject(sei.hProcess, 90000);
        DWORD exitCode = 0;
        GetExitCodeProcess(sei.hProcess, &exitCode);
        CloseHandle(sei.hProcess);

        if (exitCode != 0) {
            CenteredMessageBox::warning(
                this, tr("Servicio"),
                tr("La operación terminó con código de error %1.\n\n"
                   "Comprueba el Visor de eventos de Windows "
                   "(Registros de Windows → Sistema) o services.msc.")
                    .arg(exitCode));
            return;
        }
    }
    CenteredMessageBox::information(this, tr("Servicio"),
                                    tr("Operación completada."));
#else
    if (QStandardPaths::findExecutable("pkexec").isEmpty()) {
        QApplication::restoreOverrideCursor();
        CenteredMessageBox::information(
            this, tr("Servicio"),
            tr("Esta operación requiere privilegios de administrador.\n\n"
               "Ejecute desde una terminal:\n\n"
               "    sudo %1 %2")
                .arg(exe, args.join(' ')));
        return;
    }

    QProcess proc;
    proc.setProcessChannelMode(QProcess::MergedChannels);
    proc.start("pkexec", QStringList{exe} + args);

    if (!proc.waitForFinished(120000)) {
        proc.kill();
        proc.waitForFinished(2000);
    }
    QApplication::restoreOverrideCursor();

    if (proc.exitCode() != 0) {
        const QString out = QString::fromLocal8Bit(proc.readAll());
        if (proc.exitCode() == 126 || proc.exitCode() == 127)
            return;
        CenteredMessageBox::warning(this, tr("Servicio"),
                                    tr("La operación falló (código %1):\n\n%2")
                                        .arg(proc.exitCode()).arg(out));
        return;
    }
    CenteredMessageBox::information(this, tr("Servicio"),
                                    tr("Operación completada."));
#endif
}

void SettingsWindow::onThemeChanged()
{
    if (!themeModeCombo) return;
    const QString s = themeModeCombo->currentData().toString();
    if (auto *app = qobject_cast<QApplication *>(QCoreApplication::instance()))
        Theme::apply(*app, Theme::modeFromString(s));
}

void SettingsWindow::onBrowseAlarm()
{
    const QString path = QFileDialog::getOpenFileName(this,
                                                      tr("Seleccionar archivo de audio"), alarmFileEdit->text(),
                                                      tr("Archivos de audio (*.wav *.mp3 *.ogg *.flac);;Todos (*.*)"));
    if (!path.isEmpty()) alarmFileEdit->setText(path);
}

// ---------------------------------------------------------------
// Guardar pestaña General
// ---------------------------------------------------------------
void SettingsWindow::onSaveGeneral()
{
    QString preferredTerminal = QStringLiteral("MobaXterm");
#ifdef Q_OS_WIN
    if (preferredTerminalCombo)
        preferredTerminal = preferredTerminalCombo->currentData().toString();
#else
    preferredTerminal = DatabaseHelper::getSetting(
        db, "preferredTerminal", QStringLiteral("MobaXterm"));
#endif

    const QString themeMode = themeModeCombo
                                  ? themeModeCombo->currentData().toString()
                                  : QStringLiteral("system");

    DbConfig cfg;
    cfg.mode     = (dbModeCombo->currentIndex() == 1)
                   ? DbConfig::Remote : DbConfig::LocalSqlite;
    cfg.driver   = dbDriverCombo->currentData().toString();
    cfg.host     = dbHostEdit->text().trimmed();
    cfg.port     = dbPortSpin->value();
    cfg.dbName   = dbNameEdit->text().trimmed();
    cfg.user     = dbUserEdit->text().trimmed();
    cfg.password = dbPasswordEdit->text();

    if (cfg.mode == DbConfig::Remote &&
        (cfg.host.isEmpty() || cfg.dbName.isEmpty() || cfg.user.isEmpty()))
    {
        CenteredMessageBox::warning(
            this, tr("Guardar"),
            tr("Para conexión remota debe completar:\n"
               "Host, Nombre de la base de datos y Usuario."));
        return;
    }

    if (CenteredMessageBox::question(
            this, tr("Guardar configuración"),
            tr("¿Guardar la configuración actual?\n\n"
               "• Apariencia, alarma y temporizadores se aplican de inmediato.\n"
               "• Los cambios de conexión a la base de datos se aplicarán "
               "al reiniciar PingTool."),
            QMessageBox::Yes | QMessageBox::No,
            QMessageBox::Yes) != QMessageBox::Yes)
        return;

    if (!db.transaction()) {
        CenteredMessageBox::critical(
            this, tr("Error al guardar"),
            tr("No se pudo iniciar la transacción:\n%1")
                .arg(db.lastError().text()));
        return;
    }

    bool    ok         = true;
    QString firstError;

    auto saveSetting = [&](const QString &key, const QString &value) {
        QString err;
        if (!DatabaseHelper::setSetting(db, key, value, &err)) {
            qWarning().noquote()
            << QStringLiteral("[onSaveGeneral] falló %1: %2").arg(key, err);
            if (firstError.isEmpty())
                firstError = QStringLiteral("%1 → %2").arg(key, err);
            ok = false;
        }
    };

    saveSetting(QStringLiteral("alarmFile"),         alarmFileEdit->text());
    saveSetting(QStringLiteral("preferredTerminal"), preferredTerminal);
    saveSetting(QStringLiteral("themeMode"),         themeMode);

    if (ok && !m_timerSpins.isEmpty()) {
        QSqlQuery upd(db);
        upd.prepare("UPDATE timers SET value = :v WHERE timerName = :n");
        for (auto it = m_timerSpins.constBegin();
             it != m_timerSpins.constEnd(); ++it) {
            upd.bindValue(":v", it.value()->value());
            upd.bindValue(":n", it.key());
            if (!upd.exec()) {
                const QString err = upd.lastError().text();
                qWarning().noquote()
                    << QStringLiteral("[onSaveGeneral] timer %1 → %2")
                           .arg(it.key(), err);
                if (firstError.isEmpty())
                    firstError = QStringLiteral("timer %1 → %2")
                                     .arg(it.key(), err);
                ok = false;
                break;
            }
        }
    }

    if (!ok) {
        db.rollback();

        QString hint;
        if (firstError.contains("Unknown column", Qt::CaseInsensitive) ||
            firstError.contains("doesn't exist",  Qt::CaseInsensitive) ||
            firstError.contains("does not exist", Qt::CaseInsensitive))
        {
            hint = tr("\n\n<b>Diagnóstico:</b> la tabla <code>settings</code> no tiene "
                      "la estructura correcta.<br>"
                      "Reinicie PingTool: la migración automática debería repararla. "
                      "Si el error persiste, el usuario de BD no tiene permisos "
                      "de <code>ALTER</code>/<code>CREATE</code>/<code>DROP</code>.");
        }

        CenteredMessageBox::critical(
            this, tr("Error al guardar"),
            tr("No se pudo guardar la configuración.\n\n"
               "<b>Detalle del error SQL:</b>\n"
               "<code>%1</code>\n\n"
               "Los cambios se han revertido.%2")
                .arg(firstError.toHtmlEscaped(), hint));
        return;
    }

    if (!db.commit()) {
        const QString err = db.lastError().text();
        db.rollback();
        qWarning() << "[onSaveGeneral] commit() falló:" << err;
        CenteredMessageBox::critical(
            this, tr("Error al guardar"),
            tr("No se pudo confirmar la transacción:\n%1").arg(err));
        return;
    }

    QString saveErr;
    if (!cfg.save(&saveErr)) {
        CenteredMessageBox::critical(
            this, tr("Error al guardar la configuración de BD"),
            tr("Los ajustes de la aplicación se guardaron correctamente, "
               "pero <b>la configuración de conexión a la base de datos "
               "no se pudo escribir</b>:\n\n%1\n\n"
               "Los cambios de BD <b>NO</b> se aplicarán al reiniciar "
               "hasta que se resuelva el problema de permisos.")
                .arg(saveErr));
        return;
    }

    emit settingsChanged();

    const QString sysPath = QStringLiteral(
#ifdef Q_OS_WIN
        "C:/ProgramData/PingTool/PingTool.ini"
#else
        "/etc/PingTool/PingTool.conf"
#endif
        );

    CenteredMessageBox::information(
        this, tr("Guardar"),
        tr("Configuración guardada correctamente.\n\n"
           "Los cambios de conexión a la base de datos se aplicarán "
           "la próxima vez que abra PingTool.\n\n"
           "<b>Servicio de vigilancia:</b> si está instalado y usa la "
           "misma BD, intentará leer la nueva configuración desde:\n"
           "<code>%1</code>\n\n"
           "Si esa ruta no era escribible (habitual cuando PingTool "
           "corre sin privilegios), el servicio seguirá usando la "
           "configuración anterior hasta que un administrador actualice "
           "ese archivo manualmente.")
            .arg(sysPath.toHtmlEscaped()));
}

// ---------- Base de datos ----------
void SettingsWindow::onDbModeChanged(int index)
{
    const bool remote = (index == 1);
    dbDriverCombo->setEnabled(remote);
    dbHostEdit->setEnabled(remote);
    dbPortSpin->setEnabled(remote);
    dbNameEdit->setEnabled(remote);
    dbUserEdit->setEnabled(remote);
    dbPasswordEdit->setEnabled(remote);
}

void SettingsWindow::onDbDriverChanged(int)
{
    const QString d = dbDriverCombo->currentData().toString();
    dbPortSpin->setValue(d == QLatin1String("QPSQL") ? 5432 : 3306);
}

void SettingsWindow::onTestDbConnection()
{
    DbConfig cfg;
    cfg.mode     = (dbModeCombo->currentIndex() == 1) ? DbConfig::Remote : DbConfig::LocalSqlite;
    cfg.driver   = dbDriverCombo->currentData().toString();
    cfg.host     = dbHostEdit->text().trimmed();
    cfg.port     = dbPortSpin->value();
    cfg.dbName   = dbNameEdit->text().trimmed();
    cfg.user     = dbUserEdit->text().trimmed();
    cfg.password = dbPasswordEdit->text();

    const QString testName = QString("test_%1")
                                 .arg(reinterpret_cast<quintptr>(this));
    QString errorMsg;
    bool ok = false;
    {
        QSqlDatabase testDb = QSqlDatabase::addDatabase(
            cfg.mode == DbConfig::LocalSqlite ? "QSQLITE" : cfg.driver,
            testName);
        if (cfg.mode == DbConfig::LocalSqlite) {
            testDb.setDatabaseName(DbConfig::defaultSqlitePath());
        } else {
            testDb.setHostName(cfg.host);
            testDb.setPort(cfg.port);
            testDb.setDatabaseName(cfg.dbName);
            testDb.setUserName(cfg.user);
            testDb.setPassword(cfg.password);
        }
        ok = testDb.open();
        if (!ok) errorMsg = testDb.lastError().text();
        testDb.close();
    }
    QSqlDatabase::removeDatabase(testName);

    if (ok) {
        CenteredMessageBox::information(this, tr("Probar conexión"),
                                        tr("Conexión exitosa:\n\n%1").arg(cfg.description()));
    } else {
        CenteredMessageBox::critical(this, tr("Probar conexión"),
                                     tr("No se pudo conectar:\n\n%1\n\n%2").arg(cfg.description(), errorMsg));
    }
}

// ============================================================
// Mantenimiento — Reiniciar contador de monitoreos
// ============================================================
void SettingsWindow::onResetMonitorCount()
{
    if (CenteredMessageBox::question(
            this, tr("Reiniciar contador"),
            tr("El contador global de monitoreos se pondrá a <b>0</b> "
               "para todas las instancias (apps y servicio).<br><br>"
               "El contador volverá a incrementarse con cada ciclo nuevo "
               "que complete el líder actual.<br><br>"
               "¿Desea continuar?"),
            QMessageBox::Yes | QMessageBox::No,
            QMessageBox::No) != QMessageBox::Yes)
        return;

    QString err;
    if (!DatabaseHelper::resetMonitorCount(db, &err)) {
        CenteredMessageBox::critical(
            this, tr("Reiniciar contador"),
            tr("No se pudo reiniciar el contador:\n\n%1")
                .arg(err.toHtmlEscaped()));
        return;
    }

    emit settingsChanged();
    CenteredMessageBox::information(
        this, tr("Reiniciar contador"),
        tr("El contador de monitoreos se ha reiniciado a 0."));
}

// ============================================================
// Mantenimiento — Renovar base de datos (destructiva)
// ============================================================
void SettingsWindow::onResetDatabase()
{
    {
        QSqlQuery q(db);
        q.prepare("SELECT privilege FROM users WHERE user = :u");
        q.bindValue(":u", loggedUser);
        if (!q.exec() || !q.next()) {
            CenteredMessageBox::critical(
                this, tr("Renovar base de datos"),
                tr("No se pudo verificar el nivel de privilegio del usuario."));
            return;
        }
        const int priv = q.value(0).toInt();
        if (priv < 3) {
            QApplication::beep();
            CenteredMessageBox::warning(
                this, tr("Acceso denegado"),
                tr("Esta operación requiere privilegios de administrador (nivel 3).\n\n"
                   "Su nivel actual es %1.").arg(priv));
            return;
        }
    }

    bool ok = false;
    const QString pwd = QInputDialog::getText(
        this, tr("Renovar base de datos — Verificar identidad"),
        tr("<b>Esta operación es irreversible.</b><br><br>"
           "Introduzca SU contraseña (administrador <b>%1</b>) "
           "para continuar:")
            .arg(loggedUser.toHtmlEscaped()),
        QLineEdit::Password, "", &ok);
    if (!ok) return;
    if (pwd.isEmpty()) {
        CenteredMessageBox::warning(
            this, tr("Renovar base de datos"),
            tr("La contraseña no puede estar vacía."));
        return;
    }

    {
        QSqlQuery q(db);
        q.prepare("SELECT password FROM users WHERE user = :u");
        q.bindValue(":u", loggedUser);
        if (!q.exec() || !q.next()) {
            CenteredMessageBox::critical(
                this, tr("Renovar base de datos"),
                tr("No se pudo verificar la identidad del administrador."));
            return;
        }
        const QByteArray storedHash = q.value(0).toByteArray();
        const QByteArray enteredHash =
            QCryptographicHash::hash(pwd.toUtf8(), QCryptographicHash::Sha256);
        if (storedHash != enteredHash) {
            QApplication::beep();
            CenteredMessageBox::critical(
                this, tr("Verificación fallida"),
                tr("La contraseña del administrador es incorrecta.\n\n"
                   "No se ha ejecutado ninguna operación."));
            return;
        }
    }

    if (CenteredMessageBox::question(
            this, tr("Renovar base de datos"),
            tr("<b>\u26A0 OPERACIÓN DESTRUCTIVA</b><br><br>"
               "Se borrará de forma <b>PERMANENTE</b>:<br>"
               "• Todo el historial de cambios de estado.<br>"
               "• El estado, temporizadores y alarmas de todos los equipos.<br>"
               "• Todos los usuarios (excepto el usuario actual).<br>"
               "• Las preferencias guardadas (tema, alarma, terminal).<br>"
               "• Los temporizadores volverán a sus valores de fábrica:<br>"
               "    – restartTimer    = 60 s<br>"
               "    – alarmTimer      = 30 s<br>"
               "    – mapRefreshTimer = 30 s<br>"
               "• El fichero de alarma se restablecerá a <code>alarm.mp3</code>.<br>"
               "• El contador de monitoreos volverá a 0.<br><br>"
               "<b>Se PRESERVAN:</b><br>"
               "• Equipos: <code>id</code>, <code>ip</code>, "
               "<code>descripcion</code> y <code>administrado</code>.<br>"
               "• El usuario con el que está autenticado.<br><br>"
               "Esta acción <b>NO</b> se puede deshacer.<br><br>"
               "¿Confirma que desea renovar la base de datos?"),
            QMessageBox::Yes | QMessageBox::No,
            QMessageBox::No) != QMessageBox::Yes)
        return;

    QString err;
    if (!DatabaseHelper::resetDatabase(db, loggedUser, &err)) {
        CenteredMessageBox::critical(
            this, tr("Renovar base de datos"),
            tr("La renovación falló y se ha revertido por completo.\n\n"
               "<b>Detalle:</b>\n<code>%1</code>")
                .arg(err.toHtmlEscaped()));
        return;
    }

    if (modelEquipos) modelEquipos->select();
    if (modelUsers)   modelUsers->select();
    if (modelHist)    modelHist->select();

    if (themeModeCombo) {
        const int idx = themeModeCombo->findData(QStringLiteral("system"));
        if (idx >= 0) themeModeCombo->setCurrentIndex(idx);
    }
    if (alarmFileEdit) {
        const QString af = DatabaseHelper::getSetting(
            db, QStringLiteral("alarmFile"), QStringLiteral("alarm.mp3"));
        alarmFileEdit->setText(af);
    }

    for (auto it = m_timerSpins.constBegin();
         it != m_timerSpins.constEnd(); ++it) {
        QSqlQuery tq(db);
        tq.prepare("SELECT value FROM timers WHERE timerName = :n");
        tq.bindValue(":n", it.key());
        if (tq.exec() && tq.next()) {
            const int v = tq.value(0).toInt();
            if (v > 0) it.value()->setValue(v);
        }
    }

    emit settingsChanged();

    CenteredMessageBox::information(
        this, tr("Renovar base de datos"),
        tr("Base de datos renovada correctamente.<br><br>"
           "Se han preservado los equipos (ID, IP, descripción, estado "
           "administrativo) y su usuario actual.<br><br>"
           "<b>Valores de fábrica restaurados:</b><br>"
           "• Archivo de alarma: <code>alarm.mp3</code><br>"
           "• restartTimer: 60 s · alarmTimer: 30 s · mapRefreshTimer: 30 s<br>"
           "• Contador de monitoreos: 0"));
}

// === FIN DEL ARCHIVO ===