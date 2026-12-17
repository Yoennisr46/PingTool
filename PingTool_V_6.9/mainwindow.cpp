// mainwindow.cpp
#include "mainwindow.h"
#include "ui_mainwindow.h"
#include "estadodelegate.h"
#include "checkablesqlmodel.h"
#include "equiposcolumns.h"
#include "centeredmessagebox.h"
#include "settingswindow.h"
#include "threadpoolhelper.h"
#include "loginwindow.h"
#include "networkmapwindow.h"
#include "aboutdialog.h"
#include "helpwindow.h"
#include "thememanager.h"
#include "iconprovider.h"
#include "leddisplaylabel.h"
#include "backupmanager.h"
#include "connectionmonitor.h"

#include <QStandardPaths>
#include <QMessageBox>
#include <QInputDialog>
#include <QDebug>
#include <QDesktopServices>
#include <QProcess>
#include <QMediaPlayer>
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
#  include <QAudioOutput>
#endif
#include <QSqlError>
#include <QSqlDatabase>
#include <QStyledItemDelegate>
#include <QMovie>
#include <QFile>
#include <QFileDialog>
#include <QCloseEvent>
#include <QHostAddress>
#include <QShortcut>
#include <QtConcurrent>
#include <QScrollBar>
#include <QStandardItemModel>
#include <QCoreApplication>
#include <QApplication>
#include <QDir>
#include <QMenu>
#include <QAction>
#include <QScreen>
#include <QGuiApplication>
#include <QSharedPointer>
#include <QSet>
#include <QLabel>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QLineEdit>
#include <QTextEdit>
#include <QPlainTextEdit>
#include <QComboBox>
#include <QItemSelectionModel>
#ifdef Q_OS_WIN
#include "taskbarprogresshelper.h"
#endif

#ifndef Q_OS_WIN
namespace {
struct LinuxTerminal { QString exe; QString runFlag; };

static LinuxTerminal findLinuxTerminal()
{
    struct Candidate { const char *exe; const char *flag; };
    static const Candidate list[] = {
                                     { "gnome-terminal", "--" }, { "konsole",        "-e" },
                                     { "xfce4-terminal", "-x" }, { "mate-terminal",  "-x" },
                                     { "lxterminal",     "-e" }, { "terminator",     "-x" },
                                     { "xterm",          "-e" },
                                     };
    for (const auto &c : list) {
        const QString p = QStandardPaths::findExecutable(QString::fromLatin1(c.exe));
        if (!p.isEmpty()) return { p, QString::fromLatin1(c.flag) };
    }
    return {};
}
} // namespace
#endif

// ============================================================
// Constructor
// ============================================================
MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent), ui(new Ui::MainWindow),
    m_pingThread(new PingThread(this)),
    countdownTimer(new QTimer(this)),
    actVistaTimer(new QTimer(this)),
    retardoActualizaDBTimer(new QTimer(this)),
    alarmTimer(new QTimer(this))
{
    ui->setupUi(this);
    setWindowTitle("PingTool");

    setupLeaderDisplay();

    model              = new CheckableSqlModel(this, db);
    modelHistory       = new QSqlTableModel(this, db);
    modelHistoryDevice = new QSqlTableModel(this, db);

    statusBarProgressBar = new QProgressBar(this);
    statusBar()->addPermanentWidget(statusBarProgressBar, 1);
    statusBarProgressBar->setFormat("%p%");
    statusBarProgressBar->setValue(0);

    statusBarProgressBarScan = new QProgressBar(this);
    statusBar()->addPermanentWidget(statusBarProgressBarScan, 1);
    statusBarProgressBarScan->setFormat("%p%");
    statusBarProgressBarScan->setValue(0);
    statusBarProgressBarScan->setVisible(false);

    totalOfflineIp = new QLabel(this);
    statusBar()->addPermanentWidget(totalOfflineIp, 1);
    totalOfflineIp->setText("Total de dispositivos caídos: 0");

    pingRestartCounterLabel = new QLabel(this);
    statusBar()->addPermanentWidget(pingRestartCounterLabel, 1);
    pingRestartCounterLabel->setText("Iniciando monitoreo...");

    loggedUserLabel = new QLabel(this);
    statusBar()->addPermanentWidget(loggedUserLabel, 1);
    loggedUserLabel->setText("Usuario logueado: ");

    cantMonLabel = new QLabel(this);
    statusBar()->addPermanentWidget(cantMonLabel, 1);
    cantMonLabel->setText("Monitoreo No: 0");
    refreshMonitorCountLabel();

    connect(m_pingThread, &PingThread::progress,          this, &MainWindow::updateProgress);
    connect(m_pingThread, &PingThread::log,               this, &MainWindow::updateStatus);
    connect(m_pingThread, &PingThread::totalOfflineLabel, this, &MainWindow::totalCount);

    connect(countdownTimer,          &QTimer::timeout, this, &MainWindow::updatePingRestartCounter);
    countdownTimer->setInterval(1000);

    connect(actVistaTimer,           &QTimer::timeout, this, &MainWindow::forceActVista);
    actVistaTimer->setInterval(600000);
    actVistaTimer->start();

    connect(retardoActualizaDBTimer, &QTimer::timeout, this, &MainWindow::actualizarDB);
    retardoActualizaDBTimer->setSingleShot(true);

    connect(alarmTimer,              &QTimer::timeout, this, &MainWindow::sonarAlarma);

    {
        QSqlQuery qa(db);
        if (qa.exec("SELECT value FROM timers WHERE timerName = 'alarmTimer'") && qa.next()) {
            const int v = qa.value(0).toInt();
            alarmTimer->setInterval(v > 0 ? v * 1000 : 30000);
        } else {
            alarmTimer->setInterval(30000);
        }
    }

    ui->action_Iniciar->setEnabled(false);
    ui->action_Detener->setEnabled(false);
    ui->restartPing->setEnabled(false);
    ui->stopPing->setEnabled(false);
    ui->restartPing->setVisible(true);
    ui->stopPing->setVisible(false);
    ui->outTerminal->setVisible(false);
    ui->atrasBtn->setVisible(false);
    ui->unMuteAlarmbtn->setVisible(false);
    ui->groupBox->setVisible(false);
    ui->groupBox_2->setVisible(false);
    ui->tableViewHist->setVisible(false);
    ui->tableViewHistDevice->setVisible(false);
    ui->tableViewNetScan->setVisible(false);
    ui->actionEliminarHist->setVisible(false);

    if (ui->menuConfiguraci_n && ui->action_Salir) {
        auto *actionChangeUser = new QAction(tr("&Cambiar de usuario…"), this);
        actionChangeUser->setObjectName("actionCambiarUsuario");
        ui->menuConfiguraci_n->insertAction(ui->action_Salir, actionChangeUser);
        ui->menuConfiguraci_n->insertSeparator(ui->action_Salir);
        connect(actionChangeUser, &QAction::triggered,
                this, &MainWindow::on_actionChangeUser_triggered);
    }

    if (ui->menuSettings && ui->actionConfiguraci_n) {
        auto *actionShowMap = new QAction(tr("&Mapa de dispositivos…"), this);
        actionShowMap->setObjectName("actionShowNetworkMap");
        ui->menuSettings->insertAction(ui->actionConfiguraci_n, actionShowMap);
        connect(actionShowMap, &QAction::triggered,
                this, &MainWindow::on_actionShowNetworkMap_triggered);
    }

    if (ui->menu_About && ui->action_About) {
        auto *actionHelp = new QAction(tr("&Ayuda (F1)"), this);
        actionHelp->setObjectName("actionHelp");
        actionHelp->setShortcut(QKeySequence(Qt::Key_F1));
        actionHelp->setShortcutContext(Qt::ApplicationShortcut);
        ui->menu_About->insertAction(ui->action_About, actionHelp);
        ui->menu_About->insertSeparator(ui->action_About);
        connect(actionHelp, &QAction::triggered,
                this, &MainWindow::on_actionHelp_triggered);
    }

    refreshIcons();

    movieOff = new QMovie(":/images/network.png", QByteArray(), this);
    movieOn  = new QMovie(":/images/ZC9Y.gif",    QByteArray(), this);

    configModelo();
    selectModelos();

    // ============================================================
    // Búsqueda persistente entre refrescos.
    // ============================================================
    connect(ui->tableView, &QTableView::clicked,
            this, &MainWindow::onTableClicked);

    connect(ui->searchText, &QLineEdit::textChanged, this,
            [this](const QString &text) {
                if (!m_searchActive) return;
                if (text.trimmed().toLower() != m_activeSearchTerm) {
                    m_searchActive = false;
                    m_searchMatchIds.clear();
                    ui->tableView->viewport()->update();
                }
            });

    {
        auto *scClearSearch = new QShortcut(QKeySequence(Qt::Key_Escape),
                                            ui->searchText);
        scClearSearch->setContext(Qt::WidgetShortcut);
        connect(scClearSearch, &QShortcut::activated, this, [this]() {
            ui->searchText->clear();
            clearSearchHighlight();
        });
    }

    ui->tableView->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(ui->tableView, &QWidget::customContextMenuRequested,
            this, &MainWindow::showTableContextMenu);

    ui->tableView->horizontalHeader()->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(ui->tableView->horizontalHeader(),
            &QWidget::customContextMenuRequested,
            this, &MainWindow::showEquiposHeaderContextMenu);

    ui->tableViewNetScan->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(ui->tableViewNetScan, &QWidget::customContextMenuRequested,
            this, &MainWindow::showScanTableContextMenu);

    m_leaderElection = new LeaderElection(db, LeaderElection::Kind::App, this);
    connect(m_leaderElection, &LeaderElection::leadershipChanged,
            this, &MainWindow::onLeadershipChanged);
    QTimer::singleShot(0, this, [this]() {
        if (m_leaderElection) m_leaderElection->start(5000);
    });

    showMaximized();

    playerAlarm = new QMediaPlayer(this);
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    alarmOutput = new QAudioOutput(this);
#endif
    const QString alarmFile = DatabaseHelper::getSetting(db, "alarmFile");
    if (alarmFile.isEmpty())
        qCritical() << "No hay 'alarmFile' configurado en la tabla 'settings'.";
    playerAlarm->setSource(QUrl::fromLocalFile(alarmFile));
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    playerAlarm->setAudioOutput(alarmOutput);
    alarmOutput->setVolume(0.8);
#else
    playerAlarm->setVolume(80);
#endif

    auto *backSpace = new QShortcut(QKeySequence(Qt::Key_Backspace), this);
    connect(backSpace, &QShortcut::activated, this, [this]() {
        QWidget *fw = QApplication::focusWidget();
        if (qobject_cast<QLineEdit*>(fw) ||
            qobject_cast<QTextEdit*>(fw) ||
            qobject_cast<QPlainTextEdit*>(fw) ||
            qobject_cast<QComboBox*>(fw)) {
            return;
        }
        on_atrasBtn_clicked();
    });

    auto *scRefresh = new QShortcut(QKeySequence(Qt::Key_F5), this);
    connect(scRefresh, &QShortcut::activated,
            this, &MainWindow::onRefreshCurrentView);

    auto *scStart = new QShortcut(QKeySequence(Qt::CTRL | Qt::Key_R), this);
    connect(scStart, &QShortcut::activated, this, &MainWindow::on_restartPing_clicked);

    auto *scStop = new QShortcut(QKeySequence(Qt::CTRL | Qt::Key_D), this);
    connect(scStop, &QShortcut::activated, this, &MainWindow::on_stopPing_clicked);

    auto *scFind = new QShortcut(QKeySequence::Find, this);
    connect(scFind, &QShortcut::activated, this, [this]() {
        ui->searchText->setFocus();
        ui->searchText->selectAll();
    });

    auto *scFindNext = new QShortcut(QKeySequence::FindNext, this);
    connect(scFindNext, &QShortcut::activated,
            this, &MainWindow::on_searchBtn_clicked);

    auto *scQuit = new QShortcut(QKeySequence(Qt::CTRL | Qt::Key_Q), this);
    connect(scQuit, &QShortcut::activated, this, &MainWindow::on_action_Salir_triggered);

    auto *scDiscover = new QShortcut(QKeySequence(Qt::CTRL | Qt::Key_E), this);
    connect(scDiscover, &QShortcut::activated,
            this, &MainWindow::on_actionDescubrir_rango_IP_triggered);

    auto *scHistory = new QShortcut(QKeySequence(Qt::CTRL | Qt::Key_H), this);
    connect(scHistory, &QShortcut::activated,
            this, &MainWindow::on_actionMostrarHist_triggered);

    auto *scMap = new QShortcut(QKeySequence(Qt::CTRL | Qt::Key_M), this);
    connect(scMap, &QShortcut::activated,
            this, &MainWindow::on_actionShowNetworkMap_triggered);

    auto *scSettings = new QShortcut(QKeySequence(Qt::CTRL | Qt::Key_Comma), this);
    connect(scSettings, &QShortcut::activated, this, &MainWindow::on_openSettings);

    auto *scSelectAll = new QShortcut(QKeySequence::SelectAll, ui->tableView);
    scSelectAll->setContext(Qt::WidgetWithChildrenShortcut);
    connect(scSelectAll, &QShortcut::activated,
            this, &MainWindow::selectAllEquipos);

    auto *scDeselectAll = new QShortcut(
        QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_A), ui->tableView);
    scDeselectAll->setContext(Qt::WidgetWithChildrenShortcut);
    connect(scDeselectAll, &QShortcut::activated,
            this, &MainWindow::deselectAllEquipos);

#ifdef Q_OS_WIN
    taskBarHelper = new taskBarProgressHelper(this);
#endif

    // ============================================================
    // Gestor de respaldos automáticos
    // ============================================================
    m_backupManager = new BackupManager(db, this);
    connect(m_backupManager, &BackupManager::backupCompleted,
            this, [](bool ok, const QString &msg) {
                if (ok)
                    qInfo().noquote() << "[MainWindow] Backup automático OK:" << msg;
                else
                    qWarning().noquote() << "[MainWindow] Backup automático FALLÓ:" << msg;
            });
    m_backupManager->startScheduler();

    // ============================================================
    // Watchdog de conexión + banner de estado
    // ============================================================
    m_connMonitor = new ConnectionMonitor(db, this);
    connect(m_connMonitor, &ConnectionMonitor::connectionLost,
            this, &MainWindow::onConnectionLost);
    connect(m_connMonitor, &ConnectionMonitor::connectionRestored,
            this, &MainWindow::onConnectionRestored);
    connect(m_connMonitor, &ConnectionMonitor::stillDisconnected,
            this, &MainWindow::onStillDisconnected);

    m_connectionBanner = new QLabel(this);
    m_connectionBanner->setTextFormat(Qt::RichText);
    m_connectionBanner->setAlignment(Qt::AlignCenter);
    m_connectionBanner->setVisible(false);
    m_connectionBanner->setTextInteractionFlags(Qt::TextBrowserInteraction);
    connect(m_connectionBanner, &QLabel::linkActivated, this,
            [this](const QString &) {
                if (m_connMonitor) m_connMonitor->checkNow();
            });
    if (auto *vlay = qobject_cast<QVBoxLayout*>(ui->centralwidget->layout()))
        vlay->insertWidget(0, m_connectionBanner);

    m_connMonitor->start(20000);
}

MainWindow::~MainWindow() {
    if (m_connMonitor) {
        m_connMonitor->stop();
    }
    if (m_backupManager) {
        m_backupManager->stopScheduler();
    }
    if (m_pingThread && m_pingThread->isRunning()) {
        m_pingThread->stop();
        m_pingThread->wait(3000);
    }
    if (m_leaderElection) {
        m_leaderElection->stop();
        delete m_leaderElection;
        m_leaderElection = nullptr;
    }
    if (m_scanWatcher) {
        m_scanWatcher->cancel();
        m_scanWatcher = nullptr;
    }
    delete ui;
    db = QSqlDatabase();
}

// ============================================================
// Contador de monitoreos persistido en BD
// ============================================================
void MainWindow::refreshMonitorCountLabel()
{
    if (!cantMonLabel) return;

    if (!db.isOpen()) {
        cantMonLabel->setText(tr("Monitoreo No: 0"));
        return;
    }

    const int n = DatabaseHelper::getMonitorCount(db);
    cantMonLabel->setText(QString("Monitoreo No: %1").arg(n));
}

// ============================================================
// LED Display
// ============================================================
void MainWindow::setupLeaderDisplay()
{
    m_leaderDisplay = new LedDisplayLabel(this);

    m_leaderDisplay->setEnabledModes(
        { LedDisplayLabel::MasterFollower,
         LedDisplayLabel::Connection,
         LedDisplayLabel::Clock },
        4000);

    if (ui->horizontalLayout_2)
        ui->horizontalLayout_2->insertWidget(2, m_leaderDisplay);

    refreshLeaderDisplay();
}

void MainWindow::refreshLeaderDisplay()
{
    if (!m_leaderDisplay) return;
    const bool isLeader = m_leaderElection && m_leaderElection->isLeader();
    m_leaderDisplay->setLeaderState(isLeader);
}

// ============================================================
// Iconos
// ============================================================
void MainWindow::refreshIcons()
{
    ui->atrasBtn->setIcon(Icons::get(Icons::Back));
    ui->searchBtn->setIcon(Icons::get(Icons::Search));

    ui->restartPing->setIcon(Icons::getToolbarBadge(Icons::PingStart));
    ui->stopPing->setIcon(Icons::getToolbarBadge(Icons::PingStop));
    ui->MuteAlarmSelectedbtn->setIcon(Icons::getToolbarBadge(Icons::MuteOne));
    ui->unMuteAlarmSelectedbtn->setIcon(Icons::getToolbarBadge(Icons::UnmuteOne));
    ui->MuteAlarmbtn->setIcon(Icons::getToolbarBadge(Icons::MuteAll));
    ui->unMuteAlarmbtn->setIcon(Icons::getToolbarBadge(Icons::UnmuteAll));
    ui->saveFileListBtn->setIcon(Icons::getToolbarBadge(Icons::Save));
    ui->toolbtn->setIcon(Icons::getToolbarBadge(Icons::Settings));
    ui->Salirbtn->setIcon(Icons::getToolbarBadge(Icons::Exit,
                                                 QColor("#e74c3c")));

    ui->action_Iniciar->setIcon(Icons::getMenu(Icons::PingStart));
    ui->action_Detener->setIcon(Icons::getMenu(Icons::PingStop));
    ui->action_Salir->setIcon(Icons::getMenu(Icons::Exit,
                                             QColor("#e74c3c")));
    ui->action_About->setIcon(Icons::getMenu(Icons::About));
    ui->actionactualizarDB->setIcon(Icons::getMenu(Icons::Save));
    ui->actionConfiguraci_n->setIcon(Icons::getMenu(Icons::Settings));
    ui->actionMostrarHist->setIcon(Icons::getMenu(Icons::History));
    ui->actionEliminarHist->setIcon(Icons::getMenu(Icons::DeleteHistory));
    ui->actionDescubrir_rango_IP->setIcon(Icons::getMenu(Icons::Discover));
    ui->actionTrazar_ruta->setIcon(Icons::getMenu(Icons::Trace));

    if (auto *a = findChild<QAction*>("actionCambiarUsuario"))
        a->setIcon(Icons::getMenu(Icons::Login));
    if (auto *a = findChild<QAction*>("actionShowNetworkMap"))
        a->setIcon(Icons::getMenu(Icons::Map));
    if (auto *a = findChild<QAction*>("actionHelp"))
        a->setIcon(Icons::getMenu(Icons::Help));

    setWindowIcon(Icons::appIcon());
    refreshLeaderDisplay();
}

// ============================================================
// Cambio de usuario
// ============================================================
void MainWindow::on_actionChangeUser_triggered()
{
    if (m_changingUser) return;

    if (CenteredMessageBox::question(
            this, tr("Cambiar de usuario"),
            tr("¿Desea cerrar la sesión actual y volver a la pantalla de login?\n\n"
               "Se detendrá el monitoreo de esta instancia y se liberará el "
               "liderazgo si lo tenía."),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes)
        return;

    m_changingUser = true;

    stopMonitoring(true);

    connect(this, &QObject::destroyed, this, []() {
        auto *login = new LoginWindow();
        login->setAttribute(Qt::WA_DeleteOnClose);
        login->show();
    }, Qt::DirectConnection);

    close();
}

// ============================================================
// Mapa de dispositivos
// ============================================================
void MainWindow::on_actionShowNetworkMap_triggered()
{
    NetworkMapWindow dlg(db, privilegeLevel, this);

    connect(&dlg, &NetworkMapWindow::deviceActivated, this,
            [this](int id) {
                for (int row = 0; row < model->rowCount(); ++row) {
                    if (model->index(row, EquiposColumn::Id).data().toInt() == id) {
                        ui->tableView->selectRow(row);
                        ui->tableView->scrollTo(model->index(row, 0),
                                                QAbstractItemView::PositionAtCenter);
                        break;
                    }
                }
            });
    connect(&dlg, &NetworkMapWindow::deviceActionRequested,
            this, &MainWindow::onMapDeviceAction);

    dlg.exec();
    selectModelos();
    refreshMonitorCountLabel();
}

void MainWindow::on_actionHelp_triggered()
{
    HelpWindow dlg(this);
    dlg.exec();
}

// ============================================================
// Selección masiva — EQUIPOS
// ============================================================
void MainWindow::selectAllEquipos()
{
    if (!model) return;
    for (int row = 0; row < model->rowCount(); ++row) {
        model->setData(model->index(row, EquiposColumn::Check),
                       Qt::Checked, Qt::CheckStateRole);
    }
    statusBar()->showMessage(
        tr("Seleccionados: %1").arg(model->checkedIds().size()), 3000);
}

void MainWindow::deselectAllEquipos()
{
    if (!model) return;
    model->clearChecks();
    statusBar()->showMessage(tr("Selección limpiada"), 3000);
}

void MainWindow::selectEquiposWithActiveAlarm()
{
    if (!model) return;
    model->clearChecks();
    for (int row = 0; row < model->rowCount(); ++row) {
        const QString alarm = model->index(row, EquiposColumn::Alarm).data().toString();
        if (alarm.contains("Alarma activa", Qt::CaseInsensitive)) {
            model->setData(model->index(row, EquiposColumn::Check),
                           Qt::Checked, Qt::CheckStateRole);
        }
    }
    statusBar()->showMessage(
        tr("Seleccionadas alarmas activas: %1").arg(model->checkedIds().size()), 3000);
}

void MainWindow::selectEquiposWithMutedAlarm()
{
    if (!model) return;
    model->clearChecks();
    for (int row = 0; row < model->rowCount(); ++row) {
        const QString alarm = model->index(row, EquiposColumn::Alarm).data().toString();
        if (alarm.contains("Alarma desactivada", Qt::CaseInsensitive)) {
            model->setData(model->index(row, EquiposColumn::Check),
                           Qt::Checked, Qt::CheckStateRole);
        }
    }
    statusBar()->showMessage(
        tr("Seleccionados silenciados: %1").arg(model->checkedIds().size()), 3000);
}

void MainWindow::showEquiposHeaderContextMenu(const QPoint &pos)
{
    QMenu menu(this);
    menu.addAction(Icons::getMenu(Icons::SelectAll),
                   tr("Seleccionar todos"),
                   this, &MainWindow::selectAllEquipos);
    menu.addAction(Icons::getMenu(Icons::MuteAll),
                   tr("Seleccionar solo alarmas activas"),
                   this, &MainWindow::selectEquiposWithActiveAlarm);
    menu.addAction(Icons::getMenu(Icons::MuteOne),
                   tr("Seleccionar solo silenciados"),
                   this, &MainWindow::selectEquiposWithMutedAlarm);
    menu.addSeparator();
    menu.addAction(Icons::getMenu(Icons::DeselectAll),
                   tr("Deseleccionar todos"),
                   this, &MainWindow::deselectAllEquipos);

    const QPoint global =
        ui->tableView->horizontalHeader()->viewport()->mapToGlobal(pos);
    menu.exec(global);
}

// ============================================================
// Selección masiva — ESCANEO
// ============================================================
void MainWindow::selectAllScan()
{
    auto *m = qobject_cast<QStandardItemModel *>(ui->tableViewNetScan->model());
    if (!m) return;
    for (int i = 0; i < m->rowCount(); ++i) {
        if (auto *item = m->item(i, 0))
            item->setCheckState(Qt::Checked);
    }
    statusBar()->showMessage(
        tr("Seleccionados: %1 de %2").arg(m->rowCount()).arg(m->rowCount()), 3000);
}

void MainWindow::selectScanAllOnline()
{
    auto *m = qobject_cast<QStandardItemModel *>(ui->tableViewNetScan->model());
    if (!m) return;
    int count = 0;
    for (int i = 0; i < m->rowCount(); ++i) {
        auto *stateItem = m->item(i, 2);
        if (stateItem && stateItem->text() == QLatin1String("Online")) {
            if (auto *checkItem = m->item(i, 0)) {
                checkItem->setCheckState(Qt::Checked);
                ++count;
            }
        }
    }
    statusBar()->showMessage(
        tr("Seleccionados online: %1").arg(count), 3000);
}

void MainWindow::selectScanAllNew()
{
    auto *m = qobject_cast<QStandardItemModel *>(ui->tableViewNetScan->model());
    if (!m || !db.isOpen()) return;

    QSet<QString> existing;
    {
        QSqlQuery q(db);
        if (q.exec("SELECT ip FROM equipos")) {
            while (q.next()) existing.insert(q.value(0).toString());
        }
    }

    int count = 0;
    for (int i = 0; i < m->rowCount(); ++i) {
        const QString ip = m->item(i, 1) ? m->item(i, 1)->text() : QString();
        if (!ip.isEmpty() && !existing.contains(ip)) {
            if (auto *checkItem = m->item(i, 0)) {
                checkItem->setCheckState(Qt::Checked);
                ++count;
            }
        }
    }
    statusBar()->showMessage(
        tr("Seleccionados nuevos (no en BD): %1").arg(count), 3000);
}

void MainWindow::selectScanAllNewOnline()
{
    auto *m = qobject_cast<QStandardItemModel *>(ui->tableViewNetScan->model());
    if (!m || !db.isOpen()) return;

    QSet<QString> existing;
    {
        QSqlQuery q(db);
        if (q.exec("SELECT ip FROM equipos")) {
            while (q.next()) existing.insert(q.value(0).toString());
        }
    }

    int count = 0;
    for (int i = 0; i < m->rowCount(); ++i) {
        const QString ip    = m->item(i, 1) ? m->item(i, 1)->text() : QString();
        const QString state = m->item(i, 2) ? m->item(i, 2)->text() : QString();
        if (!ip.isEmpty() &&
            !existing.contains(ip) &&
            state == QLatin1String("Online"))
        {
            if (auto *checkItem = m->item(i, 0)) {
                checkItem->setCheckState(Qt::Checked);
                ++count;
            }
        }
    }
    statusBar()->showMessage(
        tr("Seleccionados online no en BD: %1").arg(count), 3000);
}

void MainWindow::deselectAllScan()
{
    auto *m = qobject_cast<QStandardItemModel *>(ui->tableViewNetScan->model());
    if (!m) return;
    for (int i = 0; i < m->rowCount(); ++i) {
        if (auto *item = m->item(i, 0))
            item->setCheckState(Qt::Unchecked);
    }
    statusBar()->showMessage(tr("Selección limpiada"), 3000);
}

void MainWindow::showScanTableContextMenu(const QPoint &pos)
{
    auto *m = qobject_cast<QStandardItemModel *>(ui->tableViewNetScan->model());
    if (!m || m->rowCount() == 0) {
        statusBar()->showMessage(
            tr("Realice un escaneo primero para usar la selección masiva."), 3000);
        return;
    }

    QMenu menu(this);
    menu.addAction(Icons::getMenu(Icons::SelectAll),
                   tr("Seleccionar todos"),
                   this, &MainWindow::selectAllScan);
    menu.addAction(Icons::getMenu(Icons::Discover),
                   tr("Seleccionar todos los online"),
                   this, &MainWindow::selectScanAllOnline);
    menu.addSeparator();
    menu.addAction(Icons::getMenu(Icons::Managed),
                   tr("Seleccionar online que no están en BD"),
                   this, &MainWindow::selectScanAllNewOnline);
    menu.addAction(Icons::getMenu(Icons::Unmanaged),
                   tr("Seleccionar todos los nuevos (no en BD)"),
                   this, &MainWindow::selectScanAllNew);
    menu.addSeparator();
    menu.addAction(Icons::getMenu(Icons::DeselectAll),
                   tr("Deseleccionar todos"),
                   this, &MainWindow::deselectAllScan);

    const QPoint global = ui->tableViewNetScan->viewport()->mapToGlobal(pos);
    menu.exec(global);
}

// ============================================================
// Header del escaneo
// ============================================================
void MainWindow::configureScanTableHeader()
{
    auto *h = ui->tableViewNetScan->horizontalHeader();
    if (!h) return;

    h->setStretchLastSection(false);

    if (m_scanTotal > 2048) {
        h->setSectionResizeMode(0, QHeaderView::Fixed);
        h->setSectionResizeMode(1, QHeaderView::Fixed);
        h->setSectionResizeMode(2, QHeaderView::Stretch);
        ui->tableViewNetScan->setColumnWidth(0, 90);
        ui->tableViewNetScan->setColumnWidth(1, 140);
    } else {
        h->setSectionResizeMode(0, QHeaderView::ResizeToContents);
        h->setSectionResizeMode(1, QHeaderView::ResizeToContents);
        h->setSectionResizeMode(2, QHeaderView::Stretch);
    }
}

// ============================================================
// Cambio de liderazgo
// ============================================================
void MainWindow::onLeadershipChanged(bool isLeader)
{
    refreshLeaderDisplay();

    if (isLeader) {
        ui->action_Iniciar->setEnabled(true);
        ui->restartPing->setEnabled(true);
        ui->restartPing->setVisible(true);
        ui->stopPing->setVisible(false);
        statusBar()->showMessage(
            tr("Esta instancia está monitoreando la red."), 5000);

        if (m_firstCyclePending)
            cleanAlarmSate();

        sonarAlarma();
        if (!m_isRunning) on_action_Iniciar_triggered();
    } else {
        if (m_isRunning) {
            stopMonitoring(false);
        }
        ui->action_Iniciar->setEnabled(false);
        ui->restartPing->setEnabled(false);
        ui->stopPing->setEnabled(false);

        statusBar()->showMessage(
            tr("Otra instancia está monitoreando. Esta ventana es de solo "
               "lectura (los datos se refrescan cada 10 min)."), 8000);
    }
}

// ============================================================
// Modelos
// ============================================================
void MainWindow::configModelo()
{
    auto *delegate = new EstadoDelegate(this);
    delegate->setSearchMatches(&m_searchMatchIds);
    ui->tableView->setItemDelegate(delegate);

    model->setTable("equipos");
    model->setEditStrategy(QSqlTableModel::OnManualSubmit);

    ui->tableView->setModel(model);
    ui->tableView->setEditTriggers(QAbstractItemView::NoEditTriggers);
    ui->tableView->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    ui->tableView->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    ui->tableView->setSizeAdjustPolicy(QAbstractScrollArea::AdjustIgnored);

    // [NEW] Headers, columnas ocultas y resize modes.
    // Se re-aplica en cada selectModelos() exitoso (ver más abajo).
    configureTableColumns();

    // ---- modeloHistory ----
    modelHistory->setTable("historial");
    modelHistory->setEditStrategy(QSqlTableModel::OnFieldChange);
    modelHistory->setHeaderData(1, Qt::Horizontal, tr("FECHA Y HORA"));
    modelHistory->setHeaderData(2, Qt::Horizontal, tr("DIRECCIÓN IP"));
    modelHistory->setHeaderData(3, Qt::Horizontal, tr("DESCRIPCIÓN"));
    modelHistory->setHeaderData(4, Qt::Horizontal, tr("ESTADO DEL DISPOSITIVO"));
    modelHistory->setHeaderData(5, Qt::Horizontal, tr("TIEMPO TOTAL EN LINEA"));
    modelHistory->setHeaderData(6, Qt::Horizontal, tr("TIEMPO TOTAL CAÍDO"));
    ui->tableViewHist->setModel(modelHistory);
    ui->tableViewHist->hideColumn(0);

    auto *hHist = ui->tableViewHist->horizontalHeader();
    hHist->setStretchLastSection(true);
    for (int c : { 1, 2, 3, 4, 5, 6 })
        hHist->setSectionResizeMode(c, QHeaderView::ResizeToContents);
    ui->tableViewHist->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    ui->tableViewHist->setSizeAdjustPolicy(QAbstractScrollArea::AdjustIgnored);

    for (QTableView *tv : { ui->tableViewNetScan, ui->tableViewHistDevice }) {
        tv->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
        tv->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
        tv->setSizeAdjustPolicy(QAbstractScrollArea::AdjustIgnored);
        tv->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    }
}

// ============================================================
// [NEW] Re-aplica la configuración de columnas del tableView.
// ============================================================
void MainWindow::configureTableColumns()
{
    if (!ui || !ui->tableView || !model) return;
    // Si el modelo está vacío (p.ej. BD caída), columnCount()==0
    // y no hay nada que configurar todavía.
    if (model->columnCount() <= 0) return;

    // 1) Headers por columna. Se pierden cuando QSqlTableModel
    //    hace resetModel() (p.ej. tras un select() fallido).
    model->setHeaderData(EquiposColumn::Check,        Qt::Horizontal, tr(""));
    model->setHeaderData(EquiposColumn::OnlineTs,     Qt::Horizontal, tr("FECHA Y HORA ONLINE"));
    model->setHeaderData(EquiposColumn::OnlineTotal,  Qt::Horizontal, tr("TIEMPO TOTAL ONLINE"));
    model->setHeaderData(EquiposColumn::OfflineTs,    Qt::Horizontal, tr("FECHA Y HORA OFFLINE"));
    model->setHeaderData(EquiposColumn::OfflineTotal, Qt::Horizontal, tr("TIEMPO TOTAL OFFLINE"));
    model->setHeaderData(EquiposColumn::Ip,           Qt::Horizontal, tr("DIRECCIÓN IP"));
    model->setHeaderData(EquiposColumn::Descripcion,  Qt::Horizontal, tr("DESCRIPCIÓN"));
    model->setHeaderData(EquiposColumn::Estado,       Qt::Horizontal, tr("ESTADO ACTUAL"));
    model->setHeaderData(EquiposColumn::Administrado, Qt::Horizontal, tr("ESTADO ADMINISTRATIVO"));
    model->setHeaderData(EquiposColumn::Alarm,        Qt::Horizontal, tr("ESTADO DE ALARMA"));

    // 2) Ocultar columnas por nombre de campo.
    //    (no usamos índices fijos para no depender del orden del SELECT)
    const QStringList hiddenByField = {
        QStringLiteral("id"),
        QStringLiteral("administrado"),
        QStringLiteral("alarmsound"),
        QStringLiteral("parentId"),
        QStringLiteral("mapX"),
        QStringLiteral("mapY"),
        QStringLiteral("mapIcon")
    };
    for (const QString &fname : hiddenByField) {
        const int idx = model->fieldIndex(fname);
        if (idx >= 0 && idx < model->columnCount())
            ui->tableView->hideColumn(idx);
    }

    // 3) Resize modes.
    auto *header = ui->tableView->horizontalHeader();
    header->setStretchLastSection(true);
    header->setMinimumSectionSize(28);
    header->setHighlightSections(false);
    header->setSectionResizeMode(EquiposColumn::Check, QHeaderView::Fixed);
    header->resizeSection(EquiposColumn::Check, 32);
    for (int col : { EquiposColumn::OnlineTs, EquiposColumn::OfflineTs,
                    EquiposColumn::OnlineTotal, EquiposColumn::OfflineTotal,
                    EquiposColumn::Ip, EquiposColumn::Descripcion,
                    EquiposColumn::Estado, EquiposColumn::Alarm }) {
        if (col >= 0 && col < model->columnCount())
            header->setSectionResizeMode(col, QHeaderView::ResizeToContents);
    }
}

void MainWindow::initializeHistory()
{
    if (!db.isOpen()) { qWarning() << "DB cerrada."; return; }
    if (!db.transaction()) {
        qWarning() << "No se pudo iniciar transacción:" << db.lastError().text();
        return;
    }
    QSqlQuery clearQuery(db);
    if (!clearQuery.exec("DELETE FROM historial")) {
        qWarning() << "Error limpiando historial:" << clearQuery.lastError().text();
        db.rollback(); return;
    }
    QSqlQuery selectQuery(db);
    if (!selectQuery.exec("SELECT * FROM equipos")) {
        qWarning() << "Error leyendo equipos:" << selectQuery.lastError().text();
        db.rollback(); return;
    }
    QSqlQuery insertQuery(db);
    insertQuery.prepare("INSERT INTO historial "
                        "(fecha, ip, descripcion, estado, tiempo_on, tiempo_off) "
                        "VALUES(:fecha, :ip, :descripcion, :estado, :tiempo_on, :tiempo_off)");
    while (selectQuery.next()) {
        insertQuery.bindValue(":ip",          selectQuery.value("ip").toString());
        insertQuery.bindValue(":estado",      selectQuery.value("estado").toString());
        insertQuery.bindValue(":descripcion", selectQuery.value("descripcion").toString());
        insertQuery.bindValue(":fecha",       QDateTime::currentDateTime().toString("dd/MM/yyyy HH:mm:ss"));
        insertQuery.bindValue(":tiempo_on",   selectQuery.value("totalonline").toString().isEmpty()
                                                ? "00, 00:00:00"
                                                : selectQuery.value("totalonline").toString());
        insertQuery.bindValue(":tiempo_off",  selectQuery.value("totaloffline").toString().isEmpty()
                                                 ? "00, 00:00:00"
                                                 : selectQuery.value("totaloffline").toString());
        if (!insertQuery.exec())
            qWarning() << "Error insertando historial:" << selectQuery.value("ip").toString()
                       << "->" << insertQuery.lastError().text();
    }
    if (!db.commit()) qWarning() << "Error al confirmar:" << db.lastError().text();
}

void MainWindow::cleanAlarmSate()
{
    if (!m_leaderElection || !m_leaderElection->isLeader())
        return;

    if (!db.isOpen()) {
        qWarning() << "No se pudo abrir la BD para limpiar alarmas.";
        return;
    }
    QSqlQuery q(db);
    if (!q.exec("UPDATE equipos SET alarm = NULL"))
        qWarning() << "Error poniendo 'alarm' a NULL:" << q.lastError().text();
    selectModelos();
    updateAlarmButtonsVisibility();
}

void MainWindow::forceActVista()
{
    actualizaVista = true;
    refreshLeaderDisplay();
}

void MainWindow::selectModelos()
{
    QList<int> selectedIds;
    if (auto *sel = ui->tableView->selectionModel()) {
        for (const QModelIndex &idx : sel->selectedRows(EquiposColumn::Id))
            if (idx.isValid()) selectedIds.append(idx.data().toInt());
    }

    const int scrollPos = ui->tableView->verticalScrollBar()->value();

    // [NEW] Detectar si select() falla (p.ej. BD caída). Si falla,
    // QSqlTableModel entra en estado "reset" con columnCount()==0 y
    // la vista pierde todas las secciones. Al recuperar la conexión
    // el siguiente selectModelos() volverá a re-configurar todo.
    const bool ok = model->select();
    modelHistoryDevice->select();

    if (!ok) {
        qWarning() << "[selectModelos] model->select() falló:"
                   << model->lastError().text();
        // No aplicamos configureTableColumns() ni tocamos la selección:
        // el modelo está vacío, no hay filas sobre las que operar.
        return;
    }

    // [NEW] Re-aplicar headers / columnas ocultas / resize modes.
    // Necesario para sobrevivir a los resetModel() del QSqlTableModel.
    configureTableColumns();

    if (m_searchActive) {
        applySearchHighlight(/*scrollToFirst=*/false);
    } else {
        for (int row = 0; row < model->rowCount(); ++row) {
            const int id = model->index(row, EquiposColumn::Id).data().toInt();
            if (selectedIds.contains(id))
                ui->tableView->selectRow(row);
        }
    }

    ui->tableView->verticalScrollBar()->setValue(scrollPos);
}

void MainWindow::selectModeloHist() { modelHistory->select(); }

void MainWindow::actualizarDB()
{
    if (!actualizaVista) return;
    retardoActualizaDBTimer->stop();
    selectModelos();
    sonarAlarma();
    updateAlarmButtonsVisibility();
    refreshLeaderDisplay();
    refreshMonitorCountLabel();
}

// ============================================================
// Helpers del mapa de dispositivos
// ============================================================
void MainWindow::selectDeviceById(int deviceId)
{
    if (!model) return;
    for (int row = 0; row < model->rowCount(); ++row) {
        if (model->index(row, EquiposColumn::Id).data().toInt() == deviceId) {
            ui->tableView->setCurrentIndex(model->index(row, 0));
            ui->tableView->selectRow(row);
            ui->tableView->scrollTo(model->index(row, 0),
                                    QAbstractItemView::PositionAtCenter);
            return;
        }
    }
}

void MainWindow::muteAlarmForDevice(int id)
{
    if (!db.isOpen()) return;
    QSqlQuery check(db);
    check.prepare("SELECT alarm FROM equipos WHERE id = :id");
    check.bindValue(":id", id);
    if (!check.exec()) return;
    if (check.next() && check.value("alarm").toString() == "Alarma desactivada") {
        CenteredMessageBox::information(this, "Alarma desactivada",
                                        "La alarma ya está desactivada para el dispositivo actual.");
        return;
    }
    QSqlQuery upd(db);
    upd.prepare("UPDATE equipos SET alarm = 'Alarma desactivada' WHERE id = :id");
    upd.bindValue(":id", id);
    if (upd.exec()) { model->select(); updateAlarmButtonsVisibility(); }
}

void MainWindow::unmuteAlarmForDevice(int id)
{
    if (!db.isOpen()) return;
    QSqlQuery check(db);
    check.prepare("SELECT alarm FROM equipos WHERE id = :id");
    check.bindValue(":id", id);
    if (!check.exec()) return;
    if (check.next() && check.value("alarm").toString() == "Alarma activa") {
        CenteredMessageBox::information(this, "Alarma activada",
                                        "La alarma ya está activada para el dispositivo actual.");
        return;
    }
    QSqlQuery upd(db);
    upd.prepare("UPDATE equipos SET alarm = 'Alarma activa' WHERE id = :id");
    upd.bindValue(":id", id);
    if (upd.exec()) { model->select(); updateAlarmButtonsVisibility(); }
}

void MainWindow::setDeviceManaged(int id, bool managed)
{
    if (!db.isOpen()) return;
    QSqlQuery check(db);
    check.prepare("SELECT administrado FROM equipos WHERE id = :id");
    check.bindValue(":id", id);
    if (!check.exec() || !check.next()) return;

    const QString current = check.value("administrado").toString();
    const QString target  = managed ? QStringLiteral("Dispositivo administrado")
                                   : QStringLiteral("No administrado");

    if (current == target) {
        CenteredMessageBox::information(
            this,
            managed ? tr("Dispositivo gestionado") : tr("Dispositivo sin gestionar"),
            managed ? tr("Este dispositivo ya se está gestionando actualmente.")
                    : tr("Este dispositivo no se está gestionando actualmente."));
        return;
    }

    if (CenteredMessageBox::question(
            this, tr("Gestionar dispositivo"),
            managed ? tr("¿Está seguro que desea gestionar este dispositivo?")
                    : tr("¿Está seguro que desea dejar de gestionar este dispositivo?"),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes)
        return;

    QSqlQuery upd(db);
    if (managed) {
        upd.prepare("UPDATE equipos SET administrado = 'Dispositivo administrado', "
                    "estado = NULL WHERE id = :id");
    } else {
        upd.prepare("UPDATE equipos SET administrado = 'No administrado', "
                    "estado = 'Dispositivo sin gestionar', alarm = NULL WHERE id = :id");
    }
    upd.bindValue(":id", id);
    if (upd.exec()) model->select();
}

void MainWindow::onMapDeviceAction(int deviceId, const QString &action)
{
    selectDeviceById(deviceId);

    if (action == QLatin1String("ping")) {
        on_constPingStart();
    } else if (action == QLatin1String("trace")) {
        on_tracePath();
    } else if (action == QLatin1String("history")) {
        on_showHistoryLog();
        ui->tableView->setVisible(false);
        ui->tableViewHist->setVisible(false);
        ui->tableViewHistDevice->setVisible(true);
    } else if (action == QLatin1String("telnet")) {
        on_connectTelnet();
    } else if (action == QLatin1String("ssh")) {
        on_connectSsh();
    } else if (action == QLatin1String("web")) {
        on_connectWeb();
    } else if (action == QLatin1String("mute_alarm")) {
        muteAlarmForDevice(deviceId);
    } else if (action == QLatin1String("unmute_alarm")) {
        unmuteAlarmForDevice(deviceId);
    } else if (action == QLatin1String("manage")) {
        setDeviceManaged(deviceId, true);
    } else if (action == QLatin1String("unmanage")) {
        setDeviceManaged(deviceId, false);
    }
}

// ============================================================
// Menú contextual (filas de equipos)
// ============================================================
void MainWindow::showTableContextMenu(const QPoint &pos)
{
    const QPoint globalPos = ui->tableView->viewport()->mapToGlobal(pos);
    const QModelIndex index = ui->tableView->indexAt(pos);

    QMenu contextMenu(this);

    QMenu *selMenu = contextMenu.addMenu(Icons::getMenu(Icons::Select),
                                         tr("Selección"));
    selMenu->addAction(Icons::getMenu(Icons::SelectAll),
                       tr("Seleccionar todos"),
                       this, &MainWindow::selectAllEquipos);
    selMenu->addAction(Icons::getMenu(Icons::MuteAll),
                       tr("Seleccionar solo alarmas activas"),
                       this, &MainWindow::selectEquiposWithActiveAlarm);
    selMenu->addAction(Icons::getMenu(Icons::MuteOne),
                       tr("Seleccionar solo silenciados"),
                       this, &MainWindow::selectEquiposWithMutedAlarm);
    selMenu->addSeparator();
    selMenu->addAction(Icons::getMenu(Icons::DeselectAll),
                       tr("Deseleccionar todos"),
                       this, &MainWindow::deselectAllEquipos);

    if (!index.isValid()) {
        contextMenu.exec(globalPos);
        return;
    }

    contextMenu.addSeparator();

    auto *actionPing = new QAction(Icons::getMenu(Icons::Ping),
                                   tr("&Realizar ping"), &contextMenu);
    connect(actionPing, &QAction::triggered, this, &MainWindow::on_constPingStart);

    auto *actionTrace = new QAction(Icons::getMenu(Icons::Trace),
                                    tr("&Trazar ruta"), &contextMenu);
    connect(actionTrace, &QAction::triggered, this, &MainWindow::on_tracePath);

    auto *actionConTelnet = new QAction(Icons::getMenu(Icons::Telnet),
                                        tr("&Conectarse por telnet"), &contextMenu);
    connect(actionConTelnet, &QAction::triggered, this, &MainWindow::on_connectTelnet);

    auto *actionConSsh = new QAction(Icons::getMenu(Icons::Ssh),
                                     tr("Conectarse por &SSH"), &contextMenu);
    connect(actionConSsh, &QAction::triggered, this, &MainWindow::on_connectSsh);

    auto *actionConWeb = new QAction(Icons::getMenu(Icons::Web),
                                     tr("Conectarse por &Web"), &contextMenu);
    connect(actionConWeb, &QAction::triggered, this, &MainWindow::on_connectWeb);

    auto *actionDetails = new QAction(Icons::getMenu(Icons::History),
                                      tr("Ver historial del dispositivo"), &contextMenu);
    connect(actionDetails, &QAction::triggered, this, [this]() {
        on_showHistoryLog();
        ui->tableView->setVisible(false);
        ui->tableViewHist->setVisible(false);
        ui->tableViewHistDevice->setVisible(true);
    });

    auto *actionMuteCurrentAlarm = new QAction(Icons::getMenu(Icons::MuteOne),
                                               tr("Desactivar esta alarma"), &contextMenu);
    connect(actionMuteCurrentAlarm, &QAction::triggered, this, [this, index]() {
        const int id = index.sibling(index.row(), EquiposColumn::Id).data().toInt();
        muteAlarmForDevice(id);
    });

    auto *actionUnMuteCurrentAlarm = new QAction(Icons::getMenu(Icons::UnmuteOne),
                                                 tr("Activar alarma"), &contextMenu);
    connect(actionUnMuteCurrentAlarm, &QAction::triggered, this, [this, index]() {
        const int id = index.sibling(index.row(), EquiposColumn::Id).data().toInt();
        unmuteAlarmForDevice(id);
    });

    auto *actionChangeAdministrado = new QAction(Icons::getMenu(Icons::Unmanaged),
                                                 tr("No gestionar este dispositivo"), &contextMenu);
    connect(actionChangeAdministrado, &QAction::triggered, this, [this, index]() {
        const int id = index.sibling(index.row(), EquiposColumn::Id).data().toInt();
        setDeviceManaged(id, false);
    });

    auto *actionManageDevice = new QAction(Icons::getMenu(Icons::Managed),
                                           tr("Gestionar este dispositivo"), &contextMenu);
    connect(actionManageDevice, &QAction::triggered, this, [this, index]() {
        const int id = index.sibling(index.row(), EquiposColumn::Id).data().toInt();
        setDeviceManaged(id, true);
    });

    const QModelIndex cur = ui->tableView->currentIndex();
    const QString ipAddress = cur.sibling(cur.row(), EquiposColumn::Ip).data().toString();
    if (ipAddress.isEmpty()) {
        contextMenu.exec(globalPos);
        return;
    }

    QSqlQuery q(db);
    q.prepare("SELECT administrado, alarm FROM equipos WHERE ip = :ip");
    q.bindValue(":ip", ipAddress);
    if (!q.exec() || !q.next()) {
        contextMenu.exec(globalPos);
        return;
    }
    const QString managementState = q.value("administrado").toString();
    const QString alarmState      = q.value("alarm").toString();

    contextMenu.addAction(actionPing);
    contextMenu.addAction(actionTrace);
    contextMenu.addAction(actionDetails);
    contextMenu.addAction(actionConTelnet);
    contextMenu.addAction(actionConWeb);
    contextMenu.addAction(actionConSsh);

    if (alarmState == "Alarma activa")
        contextMenu.addAction(actionMuteCurrentAlarm);
    else if (alarmState == "Alarma desactivada")
        contextMenu.addAction(actionUnMuteCurrentAlarm);

    if (privilegeLevel == 3) {
        if (managementState == "Dispositivo administrado")
            contextMenu.addAction(actionChangeAdministrado);
        else
            contextMenu.addAction(actionManageDevice);
    }
    contextMenu.exec(globalPos);
}

// ============================================================
// Autenticación / privilegios
// ============================================================
void MainWindow::setLoggedUser(const QString &username)
{
    loggedUser = username;

    const QString fullName = m_databaseHelper.getFullName(username);
    loggedFullName = fullName.isEmpty() ? username : fullName;

    loggedUserLabel->setText("Usuario logueado: " + loggedFullName);

    QSqlQuery q(db);
    q.prepare("SELECT privilege FROM users WHERE user = :u");
    q.bindValue(":u", username);
    if (q.exec() && q.next()) {
        privilegeLevel = q.value(0).toInt();
        ui->actionDescubrir_rango_IP->setVisible(true);
        ui->actionactualizarDB->setVisible(false);
        ui->saveFileListBtn->setVisible(false);
        ui->actionEliminarHist->setVisible(privilegeLevel == 3);
    } else {
        CenteredMessageBox::critical(this, "Error de la Base de Datos",
                                     "No se han podido obtener los datos solicitados. "
                                         + q.lastError().text());
    }

    refreshMonitorCountLabel();
}

// ============================================================
// stopMonitoring (interna)
// ============================================================
void MainWindow::stopMonitoring(bool releaseLeadership)
{
    if (m_isRunning) {
        m_pingThread->stop();
        if (!m_pingThread->wait(2000))
            qWarning() << "El hilo de ping no terminó a tiempo.";
        m_isRunning = false;
    }

    ui->action_Iniciar->setEnabled(true);
    ui->action_Detener->setEnabled(false);
    ui->restartPing->setEnabled(true);
    ui->stopPing->setEnabled(false);
    ui->restartPing->setVisible(true);
    ui->stopPing->setVisible(false);
    statusBarProgressBar->setValue(0);
    countdownTimer->stop();
    pingRestartCounterLabel->setText("Se ha detenido el proceso del ping...");
    playerAlarm->stop();
    alarmTimer->stop();

    if (releaseLeadership && m_leaderElection) {
        m_leaderElection->stop();
        m_leaderElection->releaseLeadership();
        refreshLeaderDisplay();
        statusBar()->showMessage(
            tr("Monitoreo detenido. Esta instancia ha cedido el liderazgo "
               "(modo espera)."), 5000);
    }
}

// ============================================================
// Ciclo de monitoreo
// ============================================================
void MainWindow::on_action_Iniciar_triggered()
{
    if (m_isRunning) return;

    if (m_leaderElection && !m_leaderElection->isRunning()) {
        m_leaderElection->start(5000);
        return;
    }

    if (!m_leaderElection || !m_leaderElection->isLeader())
        return;

    QSqlQuery q(db);
    if (!q.exec("SELECT value FROM timers WHERE timerName = 'restartTimer'")) return;
    if (!q.next()) return;
    if (!db.isOpen()) return;

    pingRestartCounterLabel->setText("Ping trabajando...");
    secondsRemaining = q.value(0).toInt();

    {
        QSqlQuery qa(db);
        if (qa.exec("SELECT value FROM timers WHERE timerName = 'alarmTimer'") && qa.next()) {
            const int v = qa.value(0).toInt();
            if (v > 0) alarmTimer->setInterval(v * 1000);
        }
    }

    ui->action_Iniciar->setEnabled(false);
    ui->action_Detener->setEnabled(true);
    ui->restartPing->setEnabled(false);
    ui->stopPing->setEnabled(true);
    ui->restartPing->setVisible(false);
    ui->stopPing->setVisible(true);
    statusBarProgressBar->setValue(0);
    countdownTimer->stop();
    m_pingThread->start();
    m_isRunning = true;
}

void MainWindow::on_action_Detener_triggered()
{
    stopMonitoring(true);
}

void MainWindow::updateProgress(int value)
{
    statusBarProgressBar->setValue(value);

    if (value == 100 && m_isRunning) {
        // Si no hay conexión, no arrancamos el countdown: el próximo
        // ciclo fallaría igual y estaríamos gastando ciclos en balde.
        // onConnectionLost ya detuvo el pingThread; este guard cubre
        // cualquier progress(100) rezagado en el event queue.
        if (m_connMonitor && !m_connMonitor->isConnected()) {
            return;
        }

        countdownTimer->start();

        QString err;
        if (!DatabaseHelper::incrementMonitorCount(db, &err))
            qWarning() << "[MainWindow] incrementMonitorCount falló:" << err;

        refreshMonitorCountLabel();

        m_firstCyclePending = false;

        retardoActualizaDBTimer->start();
    }
#ifdef Q_OS_WIN
    if (taskBarHelper) {
        taskBarHelper->setProgressValue(value, statusBarProgressBar->maximum());
        taskBarHelper->setProgressState(value == statusBarProgressBar->maximum()
                                            ? TBPF_NOPROGRESS : TBPF_NORMAL);
    }
#endif
}

void MainWindow::updateStatus(const QString &message)
{
    if (message == "Error al obtener las IPs administradas.") {
        on_action_Detener_triggered();
        on_action_Iniciar_triggered();
        return;
    }
    statusBar()->showMessage(message, 5000);
    qInfo() << "[PingThread]" << message;
}

void MainWindow::totalCount(int value)
{
    totalOfflineIp->setText(QString("Total de dispositivos caídos: %1").arg(value));
}

void MainWindow::updatePingRestartCounter()
{
    if (secondsRemaining <= 0) return;
    --secondsRemaining;
    pingRestartCounterLabel->setText(
        QString("Iniciando ping en: %1 segundos").arg(secondsRemaining));
    if (secondsRemaining == 0) {
        on_action_Detener_triggered();
        on_action_Iniciar_triggered();
        countdownTimer->stop();
        pingRestartCounterLabel->setText("El monitoreo se está realizando...");
    }
}

void MainWindow::sonarAlarma()
{
    if (!m_leaderElection || !m_leaderElection->isLeader()) return;

    // Si no hay conexión, no podemos saber si hay alarmas activas.
    if (m_connMonitor && !m_connMonitor->isConnected()) {
        if (playerAlarm &&
            playerAlarm->playbackState() == QMediaPlayer::PlayingState)
            playerAlarm->pause();
        return;
    }

    QSqlQuery q(db);
    if (!q.exec("SELECT alarm FROM equipos "
                "WHERE alarm = 'Alarma activa' "
                "  AND administrado = 'Dispositivo administrado'")) {
        qCritical() << "Error consultando alarmas:" << q.lastError();
        return;
    }
    if (q.next() && !muteAllAlarm) {
        if (playerAlarm->playbackState() != QMediaPlayer::PlayingState)
            playerAlarm->play();
        if (!alarmTimer->isActive())
            alarmTimer->start();
    }
}

// ============================================================
// Salir
// ============================================================
void MainWindow::closeEvent(QCloseEvent *event)
{
    if (cerrrarApp || m_changingUser) { event->accept(); return; }
    event->ignore();
    on_action_Salir_triggered();
}

void MainWindow::on_action_Salir_triggered()
{
    cerrrarApp = true;
    QApplication::beep();
    if (CenteredMessageBox::question(this, "Salir",
                                     tr("¿Estás seguro que desea salir del programa?"),
                                     QMessageBox::Yes | QMessageBox::No, QMessageBox::No) == QMessageBox::Yes) {
        stopMonitoring(true);
        QApplication::exit(0);
    } else {
        cerrrarApp = false;
    }
}

void MainWindow::on_Salirbtn_clicked()     { on_action_Salir_triggered(); }
void MainWindow::on_restartPing_clicked()  { on_action_Iniciar_triggered(); }
void MainWindow::on_stopPing_clicked()     { on_action_Detener_triggered(); }

// ============================================================
// Animación
// ============================================================
void MainWindow::setupLoadingAnimation()
{
    ui->outTerminal->setReadOnly(true);
    ui->outTerminal->setVisible(true);
    ui->imgChanger->setFixedSize(24, 24);
    ui->imgChanger->setStyleSheet("");
    ui->imgChanger->setScaledContents(true);
    ui->imgChanger->setMovie(movieOn);
    movieOn->start();
}

void MainWindow::setupLoadingAnimationOff()
{
    ui->outTerminal->setReadOnly(true);
    ui->imgChanger->setFixedSize(24, 24);
    ui->imgChanger->setStyleSheet("");
    ui->imgChanger->setScaledContents(true);
    ui->imgChanger->setMovie(movieOff);
    movieOff->start();
}

// ============================================================
// Búsqueda
// ============================================================
void MainWindow::on_searchBtn_clicked()
{
    if (!ui->tableView->isVisible()) return;

    const QString raw = ui->searchText->text();
    const QString searchTerm = raw.trimmed().toLower();

    if (searchTerm.isEmpty()) {
        clearSearchHighlight();
        CenteredMessageBox::information(this, "Realizar búsqueda",
                                        "No se ha introducido ningún criterio de búsqueda.");
        ui->searchText->setFocus();
        return;
    }

    m_activeSearchTerm = searchTerm;
    m_searchActive     = true;

    applySearchHighlight(/*scrollToFirst=*/true);

    ui->tableView->setFocus();
}

void MainWindow::on_searchText_returnPressed() { on_searchBtn_clicked(); }

// ============================================================
// Atrás
// ============================================================
void MainWindow::on_atrasBtn_clicked()
{
    clearSearchHighlight();

    ui->outTerminal->setVisible(false);
    ui->atrasBtn->setVisible(false);
    ui->tableView->setVisible(true);
    ui->searchBtn->setVisible(true);
    ui->searchText->setVisible(true);
    ui->actionMostrarHist->setVisible(true);
    ui->actionEliminarHist->setVisible(privilegeLevel == 3);
    ui->tableViewHist->setVisible(false);
    ui->tableViewHistDevice->setVisible(false);
    ui->tableViewNetScan->setVisible(false);
    statusBarProgressBarScan->setVisible(false);
    statusBar()->clearMessage();
    setupLoadingAnimationOff();
    selectModelos();
    refreshMonitorCountLabel();
    ui->groupBox->setVisible(false);
    ui->groupBox_2->setVisible(false);

    if (processPing) {
        processPing->terminate();
        if (!processPing->waitForFinished(1000)) processPing->kill();
    }
    if (processTracePath) {
        processTracePath->terminate();
        if (!processTracePath->waitForFinished(1000)) processTracePath->kill();
    }
}

void MainWindow::on_action_About_triggered()
{
    AboutDialog dlg(this);
    dlg.exec();
}

// ============================================================
// Ping / traceroute interactivo
// ============================================================
void MainWindow::on_constPingStart()
{
    const QModelIndex index = ui->tableView->currentIndex();
    const QString ipAddress = index.sibling(index.row(), EquiposColumn::Ip).data().toString();
    ui->outTerminal->clear();
    if (ipAddress.isEmpty()) {
        CenteredMessageBox::warning(this, "Error de selección",
                                    "No se ha elegido una IP para realizar ping.");
        return;
    }
    if (!processPing) {
        processPing = new QProcess(this);
        connect(processPing, &QProcess::readyReadStandardOutput, this, [this]() {
            const QString out = QString::fromLocal8Bit(processPing->readAllStandardOutput());
            ui->outTerminal->moveCursor(QTextCursor::End);
            ui->outTerminal->insertPlainText(out);
        });
        connect(processPing, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
                this, [this](int, QProcess::ExitStatus) {
                    processPing->deleteLater();
                    processPing = nullptr;
                });
    }
#ifdef Q_OS_WIN
    processPing->start("ping", QStringList() << ipAddress << "-t");
#else
    processPing->start("ping", QStringList() << ipAddress);
#endif
    ui->tableView->setVisible(false);
    ui->searchBtn->setVisible(false);
    ui->searchText->setVisible(false);
    ui->outTerminal->setVisible(true);
    ui->atrasBtn->setVisible(true);
    setupLoadingAnimation();
}

void MainWindow::on_tracePath()
{
    const QModelIndex index = ui->tableView->currentIndex();
    const QString ipAddress = index.sibling(index.row(), EquiposColumn::Ip).data().toString();
    ui->outTerminal->clear();
    if (ipAddress.isEmpty()) {
        CenteredMessageBox::warning(this, "Error de selección",
                                    "No se ha elegido una IP para trazar la ruta.");
        return;
    }
    if (!processTracePath) {
        processTracePath = new QProcess(this);
        connect(processTracePath, &QProcess::readyReadStandardOutput, this, [this]() {
            const QString out = QString::fromLocal8Bit(processTracePath->readAllStandardOutput());
            ui->outTerminal->moveCursor(QTextCursor::End);
            ui->outTerminal->insertPlainText(out);
#ifdef Q_OS_WIN
            if (out.contains("Traza completa.")) setupLoadingAnimationOff();
#else
            if (out.contains("Resume:")) setupLoadingAnimationOff();
#endif
        });
        connect(processTracePath, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
                this, [this](int, QProcess::ExitStatus) {
                    processTracePath->deleteLater();
                    processTracePath = nullptr;
                });
    }
#ifdef Q_OS_WIN
    processTracePath->start("tracert", QStringList() << "-d" << ipAddress);
#else
    processTracePath->start("tracepath", QStringList() << "-b" << ipAddress);
#endif
    ui->tableView->setVisible(false);
    ui->searchBtn->setVisible(false);
    ui->searchText->setVisible(false);
    ui->outTerminal->setVisible(true);
    ui->atrasBtn->setVisible(true);
    setupLoadingAnimation();
}

// ============================================================
// Helpers de conexión remota
// ============================================================
bool MainWindow::launchDetached(const QString &program, const QStringList &args,
                                const QString &dialogTitle, QString *errMsg)
{
    const bool isPath = program.contains('/') || program.contains('\\');
    QString exe = program;
    if (isPath) {
        if (!QFile::exists(program)) {
            const QString msg = tr("No se encontró el ejecutable:\n%1\n\n"
                                   "Verifique que la carpeta exista junto a PingTool.")
                                    .arg(QDir::toNativeSeparators(program));
            if (errMsg) *errMsg = msg;
            CenteredMessageBox::critical(this, dialogTitle, msg);
            return false;
        }
    } else {
        exe = QStandardPaths::findExecutable(program);
        if (exe.isEmpty()) {
            const QString msg = tr("No se encontró el comando '%1' en el PATH del sistema.\n\n"
                                   "Instálelo con el gestor de paquetes de su distribución "
                                   "(por ejemplo: sudo apt install %1).").arg(program);
            if (errMsg) *errMsg = msg;
            CenteredMessageBox::critical(this, dialogTitle, msg);
            return false;
        }
    }
    if (!QProcess::startDetached(exe, args)) {
        const QString msg = tr("No se pudo lanzar:\n%1").arg(QDir::toNativeSeparators(exe));
        if (errMsg) *errMsg = msg;
        CenteredMessageBox::critical(this, dialogTitle, msg);
        return false;
    }
    return true;
}

void MainWindow::on_connectTelnet()
{
    const QModelIndex index = ui->tableView->currentIndex();
    const QString ipAddress = index.sibling(index.row(), EquiposColumn::Ip).data().toString();
    if (ipAddress.isEmpty()) {
        CenteredMessageBox::critical(this, tr("Conexión con el dispositivo"),
                                     tr("No se ha seleccionado una dirección IP."));
        return;
    }
    QApplication::beep();
    if (CenteredMessageBox::question(this, tr("Conexión con el dispositivo"),
                                     tr("¿Está seguro que desea conectarse al dispositivo %1 usando el protocolo Telnet?")
                                         .arg(ipAddress),
                                     QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes)
        return;
    launchTelnetConnection(ipAddress);
}

void MainWindow::on_connectSsh()
{
    const QModelIndex index = ui->tableView->currentIndex();
    const QString ipAddress = index.sibling(index.row(), EquiposColumn::Ip).data().toString();
    if (ipAddress.isEmpty()) {
        CenteredMessageBox::critical(this, tr("Conexión con el dispositivo"),
                                     tr("No se ha seleccionado una dirección IP."));
        return;
    }
    QApplication::beep();
    if (CenteredMessageBox::question(this, tr("Conexión con el dispositivo"),
                                     tr("¿Está seguro que desea conectarse al dispositivo %1 usando el protocolo SSH?")
                                         .arg(ipAddress),
                                     QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes)
        return;
    bool ok = false;
    const QString user = QInputDialog::getText(this, tr("Conexión con el dispositivo"),
                                               tr("Usuario SSH (dejar vacío para usar el actual):"),
                                               QLineEdit::Normal, "", &ok);
    if (!ok) return;
    launchSshConnection(ipAddress, user.trimmed());
}

void MainWindow::on_connectWeb()
{
    const QModelIndex index = ui->tableView->currentIndex();
    const QString ipAddress = index.sibling(index.row(), EquiposColumn::Ip).data().toString();
    if (ipAddress.isEmpty()) {
        CenteredMessageBox::critical(this, tr("Conexión con el dispositivo"),
                                     tr("No se ha seleccionado una dirección IP."));
        return;
    }
    QDesktopServices::openUrl(QUrl("http://" + ipAddress, QUrl::TolerantMode));
}

void MainWindow::launchSshConnection(const QString &ip, const QString &user)
{
    const QString title = tr("Conexión SSH");
#ifdef Q_OS_WIN
    const QString mx = QCoreApplication::applicationDirPath()
                       + QLatin1String("/MobaXterm/MobaXterm.exe");
    QStringList args;
    if (user.isEmpty()) args << "-newtab" << QString("ssh %1").arg(ip);
    else                args << "-newtab" << QString("ssh %1@%2").arg(user, ip);
    launchDetached(mx, args, title);
#else
    const LinuxTerminal term = findLinuxTerminal();
    if (term.exe.isEmpty()) {
        CenteredMessageBox::critical(this, title,
                                     tr("No se encontró ningún emulador de terminal en el sistema."));
        return;
    }
    if (QStandardPaths::findExecutable("ssh").isEmpty()) {
        CenteredMessageBox::warning(this, title,
                                    tr("El cliente 'ssh' no está instalado.\n\n"
                                       "En Debian/Ubuntu: sudo apt install openssh-client"));
        return;
    }
    QStringList args;
    args << term.runFlag << "bash" << "-c"
         << (user.isEmpty() ? QString("ssh %1").arg(ip)
                            : QString("ssh %1@%2").arg(user, ip));
    launchDetached(term.exe, args, title);
#endif
}

void MainWindow::launchTelnetConnection(const QString &ip)
{
    const QString title = tr("Conexión Telnet");
#ifdef Q_OS_WIN
    const QString pref = DatabaseHelper::getSetting(
        db, "preferredTerminal", QStringLiteral("MobaXterm"));

    const QString appDir = QCoreApplication::applicationDirPath();
    if (pref == "HyperTerminal") {
        const QString ht = appDir + "/HyperTerminal/hypertrm.exe";
        launchDetached(ht, QStringList() << ip << "/t" << ip, title);
    } else {
        const QString mx = appDir + "/MobaXterm/MobaXterm.exe";
        launchDetached(mx, QStringList() << "-newtab" << QString("telnet %1").arg(ip), title);
    }
#else
    const LinuxTerminal term = findLinuxTerminal();
    if (term.exe.isEmpty()) {
        CenteredMessageBox::critical(this, title,
                                     tr("No se encontró ningún emulador de terminal en el sistema."));
        return;
    }
    if (QStandardPaths::findExecutable("telnet").isEmpty()) {
        CenteredMessageBox::warning(this, title,
                                    tr("El cliente 'telnet' no está instalado."));
        return;
    }
    launchDetached(term.exe, QStringList() << term.runFlag << "bash" << "-c"
                                           << QString("telnet %1").arg(ip), title);
#endif
}

// ============================================================
// Configuración
// ============================================================
void MainWindow::on_openSettings()
{
    if (privilegeLevel != 3) {
        CenteredMessageBox::warning(this, tr("Acceso denegado"),
                                    tr("Esta función solo está disponible para usuarios "
                                       "con privilegios de administrador."));
        return;
    }
    const bool prev = actualizaVista;
    actualizaVista = false;

    SettingsWindow dlg(db, loggedUser, this);
    connect(&dlg, &SettingsWindow::settingsChanged, this, [this]() {
        selectModelos();
        const QString af = DatabaseHelper::getSetting(db, "alarmFile");
        if (!af.isEmpty()) playerAlarm->setSource(QUrl::fromLocalFile(af));
        if (auto *app = qobject_cast<QApplication *>(QCoreApplication::instance()))
            Theme::applyFromSettings(*app, db);
        refreshIcons();
        refreshMonitorCountLabel();
        if (m_backupManager) m_backupManager->reloadSchedule();
    });
    dlg.exec();
    selectModelos();
    refreshMonitorCountLabel();
    actualizaVista = prev;
}

void MainWindow::on_toolbtn_clicked() { on_openSettings(); }
void MainWindow::on_actionConfiguraci_n_triggered() { on_openSettings(); }

void MainWindow::on_actionactualizarDB_triggered()
{
    QApplication::beep();
    if (CenteredMessageBox::question(this, "Modificar base de datos",
                                     tr("¿Está seguro que desea modificar los valores de la base de datos?"),
                                     QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes)
        return;
    if (!db.transaction()) return;
    QSqlQuery upd(db);
    upd.prepare("UPDATE equipos SET ip = :ip, descripcion = :descripcion, "
                "administrado = :administrado WHERE ip = :ip");
    for (int iR = 0; iR < model->rowCount(); ++iR) {
        upd.bindValue(":ip", model->data(model->index(iR, EquiposColumn::Ip)).toString());
        upd.bindValue(":descripcion", model->data(model->index(iR, EquiposColumn::Descripcion)).toString());
        upd.bindValue(":administrado", model->data(model->index(iR, EquiposColumn::Administrado)).toString());
        if (!upd.exec()) { db.rollback(); return; }
    }
    if (!db.commit()) return;
    actualizaVista = true;
    CenteredMessageBox::information(this, "Actualización completada",
                                    "Se actualizó correctamente la base de datos.");
}

void MainWindow::on_saveFileListBtn_clicked() { on_actionactualizarDB_triggered(); }

void MainWindow::on_tableView_doubleClicked(const QModelIndex &index)
{
    Q_UNUSED(index);
    QSqlQuery q(db);
    q.prepare("SELECT privilege FROM users WHERE user = :u");
    q.bindValue(":u", loggedUser);
    if (q.exec() && q.next()) {
        privilegeLevel = q.value(0).toInt();
        if (privilegeLevel == 3) {
            actualizaVista = false;
            QTimer::singleShot(30000, this, [this]() { actualizaVista = true; });
        }
    }
}

// ============================================================
// Silenciar / activar alarmas
// ============================================================
void MainWindow::on_MuteAlarmbtn_clicked()
{
    QApplication::beep();
    if (CenteredMessageBox::question(this, "Silenciar alarmas",
                                     tr("¿Silenciar todas las alarmas incluyendo las nuevas?"),
                                     QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes)
        return;
    muteAllAlarm = true;
    playerAlarm->stop();
    ui->unMuteAlarmbtn->setVisible(true);
    ui->MuteAlarmbtn->setVisible(false);
    alarmTimer->stop();
}

void MainWindow::on_unMuteAlarmbtn_clicked()
{
    QApplication::beep();
    if (CenteredMessageBox::question(this, "Activar alarmas",
                                     tr("¿Activar todas las alarmas incluyendo las nuevas?"),
                                     QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes)
        return;
    muteAllAlarm = false;
    ui->MuteAlarmbtn->setVisible(true);
    ui->unMuteAlarmbtn->setVisible(false);
}

QList<int> MainWindow::getSelectedAlarmIds()
{
    QList<int> ids;
    for (int row = 0; row < model->rowCount(); ++row) {
        if (model->index(row, EquiposColumn::Check).data(Qt::CheckStateRole).toInt() == Qt::Checked)
            ids.append(model->index(row, EquiposColumn::Id).data().toInt());
    }
    return ids;
}

void MainWindow::on_MuteAlarmSelectedbtn_clicked()   { silenciarAlarmasSeleccionadas(); }
void MainWindow::on_unMuteAlarmSelectedbtn_clicked() { activarAlarmasSeleccionadas(); }

void MainWindow::silenciarAlarmasSeleccionadas()
{
    const QList<int> ids = getSelectedAlarmIds();
    if (ids.isEmpty()) {
        CenteredMessageBox::information(this, "Silenciar alarmas", "No hay alarmas seleccionadas.");
        return;
    }
    if (!db.isOpen()) return;
    QApplication::beep();
    if (CenteredMessageBox::question(this, "Silenciar alarmas seleccionadas",
                                     tr("¿Silenciar las alarmas seleccionadas?"),
                                     QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes)
        return;
    if (!db.transaction()) return;
    QSqlQuery q(db);
    q.prepare("UPDATE equipos SET alarm = 'Alarma desactivada' WHERE id = :id");
    for (int id : ids) {
        q.bindValue(":id", id);
        if (!q.exec()) { db.rollback(); return; }
    }
    if (!db.commit()) return;
    model->select();
    model->clearChecks();
    updateAlarmButtonsVisibility();
    CenteredMessageBox::information(this, "Silenciar alarmas",
                                    "Se han silenciado las alarmas seleccionadas.");
}

void MainWindow::activarAlarmasSeleccionadas()
{
    const QList<int> ids = getSelectedAlarmIds();
    if (ids.isEmpty()) {
        CenteredMessageBox::information(this, "Activar alarmas", "No hay alarmas seleccionadas.");
        return;
    }
    if (!db.isOpen()) return;
    QApplication::beep();
    if (CenteredMessageBox::question(this, "Activar alarmas seleccionadas",
                                     tr("¿Activar las alarmas seleccionadas?"),
                                     QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes)
        return;
    if (!db.transaction()) return;
    QSqlQuery q(db);
    q.prepare("UPDATE equipos SET alarm = 'Alarma activa' WHERE id = :id");
    for (int id : ids) {
        q.bindValue(":id", id);
        if (!q.exec()) { db.rollback(); return; }
    }
    if (!db.commit()) return;
    model->select();
    model->clearChecks();
    updateAlarmButtonsVisibility();
    CenteredMessageBox::information(this, "Activar alarmas",
                                    "Se han activado las alarmas seleccionadas.");
}

// ============================================================
// Escaneo de red
// ============================================================
void MainWindow::on_actionDescubrir_rango_IP_triggered()
{
    const bool isAdmin = (privilegeLevel == 3);
    ui->groupBox->setVisible(true);
    ui->groupBox_2->setVisible(isAdmin);
    ui->insertFromTableBtn->setVisible(isAdmin);
    ui->tableViewHist->setVisible(false);
    ui->tableViewHistDevice->setVisible(false);
    ui->tableView->setVisible(false);
    ui->tableViewNetScan->setVisible(true);
    ui->actionMostrarHist->setVisible(false);
    ui->actionEliminarHist->setVisible(false);
    ui->searchBtn->setVisible(false);
    ui->searchText->setVisible(false);
    ui->atrasBtn->setVisible(true);

    if (m_scanModel) {
        ui->tableViewNetScan->setModel(m_scanModel);
        configureScanTableHeader();
    }

    if (m_scanInProgress && m_scanProcessedCount) {
        statusBarProgressBarScan->setVisible(true);
        statusBarProgressBarScan->setMaximum(m_scanTotal);
        statusBarProgressBarScan->setValue(*m_scanProcessedCount);
        statusBar()->showMessage(
            tr("Escaneando… %1 / %2").arg(*m_scanProcessedCount).arg(m_scanTotal),
            0);
    } else {
        statusBarProgressBarScan->setVisible(false);
    }
}

void MainWindow::on_ipFinLineEdit_returnPressed()    { on_scanBtn_clicked(); }
void MainWindow::on_ipInicioLineEdit_returnPressed() { on_scanBtn_clicked(); }

void MainWindow::on_showHistoryLog()
{
    const QModelIndex index = ui->tableView->currentIndex();
    const QString ip = index.sibling(index.row(), EquiposColumn::Ip).data().toString();
    if (ip.isEmpty()) {
        CenteredMessageBox::warning(this, "Error de selección",
                                    "No se ha elegido una IP para mostrar el historial.");
        return;
    }
    m_lastHistoryIp = ip;

    ui->tableViewHistDevice->setVisible(true);
    ui->tableView->setVisible(false);
    ui->tableViewHist->setVisible(false);
    ui->outTerminal->setVisible(false);
    ui->atrasBtn->setVisible(true);

    if (!db.isOpen()) return;
    QSqlQuery q(db);
    q.prepare("SELECT * FROM historial WHERE ip = :ip");
    q.bindValue(":ip", ip);
    if (!q.exec()) return;
    modelHistoryDevice->setQuery(q);
    modelHistoryDevice->setHeaderData(1, Qt::Horizontal, tr("FECHA Y HORA"));
    modelHistoryDevice->setHeaderData(2, Qt::Horizontal, tr("DIRECCIÓN IP"));
    modelHistoryDevice->setHeaderData(3, Qt::Horizontal, tr("DESCRIPCIÓN"));
    modelHistoryDevice->setHeaderData(4, Qt::Horizontal, tr("ESTADO DEL DISPOSITIVO"));
    modelHistoryDevice->setHeaderData(5, Qt::Horizontal, tr("TIEMPO TOTAL EN LINEA"));
    modelHistoryDevice->setHeaderData(6, Qt::Horizontal, tr("TIEMPO TOTAL CAÍDO"));
    ui->tableViewHistDevice->setModel(modelHistoryDevice);
    ui->tableViewHistDevice->hideColumn(0);
    selectModelos();

    auto *h = ui->tableViewHistDevice->horizontalHeader();
    if (h && h->count() > 0) {
        h->setStretchLastSection(true);
        for (int c = 1; c < h->count(); ++c)
            h->setSectionResizeMode(c, QHeaderView::ResizeToContents);
    }
}

void MainWindow::on_actionMostrarHist_triggered()
{
    QList<int> selectedIds;
    if (auto *sel = ui->tableViewHist->selectionModel())
        for (const QModelIndex &idx : sel->selectedRows(0))
            selectedIds << idx.data().toInt();
    const int scrollPos = ui->tableViewHist->verticalScrollBar()->value();
    selectModeloHist();
    for (int row = 0; row < modelHistory->rowCount(); ++row) {
        const int id = modelHistory->index(row, 0).data().toInt();
        if (selectedIds.contains(id))
            ui->tableViewHist->selectionModel()->select(
                modelHistory->index(row, 0),
                QItemSelectionModel::Select | QItemSelectionModel::Rows);
    }
    ui->tableViewHist->verticalScrollBar()->setValue(scrollPos);
    ui->atrasBtn->setVisible(true);
    ui->searchBtn->setVisible(false);
    ui->searchText->setVisible(false);
    ui->tableView->setVisible(false);
    ui->tableViewHist->setVisible(true);
}

void MainWindow::on_actionEliminarHist_triggered()
{
    if (privilegeLevel != 3) {
        CenteredMessageBox::warning(this, tr("Acceso denegado"),
                                    tr("Esta función solo está disponible para usuarios "
                                       "con privilegios de administrador."));
        return;
    }
    if (!m_leaderElection || !m_leaderElection->isLeader()) {
        CenteredMessageBox::warning(this, tr("Eliminar historial"),
                                    tr("Solo la instancia que está monitoreando "
                                       "puede purgar el historial."));
        return;
    }
    QApplication::beep();
    if (CenteredMessageBox::question(this, "Eliminar historial",
                                     tr("¿Está seguro que desea eliminar el historial?"),
                                     QMessageBox::Yes | QMessageBox::No, QMessageBox::No) == QMessageBox::Yes)
        initializeHistory();
}

void MainWindow::on_insertBtn_clicked()
{
    if (privilegeLevel != 3) {
        CenteredMessageBox::warning(this, tr("Acceso denegado"),
                                    tr("Sólo un administrador puede insertar dispositivos."));
        return;
    }
    if (!db.isOpen()) return;
    const QString ip = ui->ipAddr->text().trimmed();
    const QString descripcion = ui->descripcion->text().trimmed();
    const QString manageState = ui->manageState->currentText().trimmed();
    if (ip.isEmpty() || descripcion.isEmpty() || manageState.isEmpty()) {
        CenteredMessageBox::warning(this, "Campos vacíos", "Debes llenar todos los campos.");
        return;
    }
    QSqlQuery q(db);
    q.prepare("INSERT INTO equipos (ip, descripcion, administrado) "
              "VALUES (:ip, :descripcion, :administrado)");
    q.bindValue(":ip", ip);
    q.bindValue(":descripcion", descripcion);
    q.bindValue(":administrado", manageState);
    if (!q.exec()) {
        CenteredMessageBox::critical(this, "Error",
                                     "No se pudo insertar el registro:\n" + q.lastError().text());
        return;
    }
    CenteredMessageBox::information(this, "Éxito", "Registro insertado correctamente.");
    model->select();
    ui->descripcion->clear();
    ui->ipAddr->clear();
}

// ============================================================
// Escaneo por rango
// ============================================================
QStringList MainWindow::generateIpRange(const QString &startIp, const QString &endIp)
{
    QHostAddress start(startIp), end(endIp);
    if (start.isNull() || end.isNull() ||
        start.protocol() != QAbstractSocket::IPv4Protocol ||
        end.protocol() != QAbstractSocket::IPv4Protocol) {
        CenteredMessageBox::warning(this, "Error", "Direcciones IP inválidas");
        return {};
    }
    const quint32 s = start.toIPv4Address();
    const quint32 e = end.toIPv4Address();
    if (e < s) {
        CenteredMessageBox::warning(this, "Error",
                                    "La IP final es menor que la inicial.");
        return {};
    }
    const quint32 count = e - s + 1;

    constexpr quint32 kMaxIps = 65536;
    if (count > kMaxIps) {
        CenteredMessageBox::warning(this, tr("Rango demasiado grande"),
                                    tr("El rango tiene %1 direcciones; el máximo soportado es %2 (una /16).\n\n"
                                       "Reduzca el rango o divídalo en varios escaneos.")
                                        .arg(count).arg(kMaxIps));
        return {};
    }

    QStringList ips;
    ips.reserve(int(count));
    for (quint32 i = 0; i < count; ++i)
        ips << QHostAddress(s + i).toString();
    return ips;
}

static PingResult performPingScan(const QString &ip)
{
    QProcess ping;
#ifdef Q_OS_WIN
    ping.start("ping", QStringList() << "-n" << "1" << "-w" << "1000" << ip);
#else
    ping.start("ping", QStringList() << "-c" << "1" << "-W" << "1" << ip);
#endif
    if (!ping.waitForStarted(2000)) return { ip, false };
    if (!ping.waitForFinished(5000)) {
        ping.kill();
        ping.waitForFinished(500);
        return { ip, false };
    }
    if (ping.exitStatus() != QProcess::NormalExit) return { ip, false };
    const QString output = QString::fromLocal8Bit(ping.readAllStandardOutput());
#ifdef Q_OS_WIN
    const bool alive = output.contains("TTL=", Qt::CaseInsensitive);
#else
    const bool alive = (ping.exitCode() == 0) &&
                       (output.contains("ttl=", Qt::CaseInsensitive) ||
                        output.contains("time=", Qt::CaseInsensitive));
#endif
    return { ip, alive };
}

void MainWindow::on_scanBtn_clicked()
{
    if (m_scanInProgress) {
        CenteredMessageBox::information(this, tr("Escaneo en curso"),
                                        tr("Ya hay un escaneo en curso. Espere a que termine "
                                           "para iniciar otro."));
        return;
    }

    const QStringList ips = generateIpRange(ui->ipInicioLineEdit->text(),
                                            ui->ipFinLineEdit->text());
    if (ips.isEmpty()) return;

    const int n = ips.size();

    if (n > 1024) {
        const int threads = PingPools::scanning()->maxThreadCount();
        const int worstSecsPerIp = 3;
        const quint64 waves = (quint64(n) + threads - 1) / threads;
        const quint64 worstSecs = waves * worstSecsPerIp;
        const quint64 worstMins = worstSecs / 60;

        const QString msg = tr(
                                "Va a escanear <b>%1</b> direcciones IP.<br><br>"
                                "• Hilos dedicados: <b>%2</b><br>"
                                "• Timeout por IP sin respuesta: ~%3 s<br>"
                                "• Peor caso estimado (todas caídas): <b>~%4 min</b><br>"
                                "• Mejor caso (todas responden rápido): segundos<br><br>"
                                "El escaneo se ejecuta en segundo plano; la aplicación sigue usable. "
                                "¿Desea continuar?")
                                .arg(n).arg(threads).arg(worstSecsPerIp).arg(worstMins);

        if (CenteredMessageBox::question(this, tr("Escaneo grande"), msg,
                                         QMessageBox::Yes | QMessageBox::No,
                                         QMessageBox::No) != QMessageBox::Yes)
            return;
    }

    if (m_scanModel) {
        ui->tableViewNetScan->setModel(nullptr);
        m_scanModel->deleteLater();
        m_scanModel = nullptr;
    }

    m_scanModel = new QStandardItemModel(0, 3, this);
    m_scanModel->setHeaderData(0, Qt::Horizontal, "Seleccionar");
    m_scanModel->setHeaderData(1, Qt::Horizontal, "Dirección IP");
    m_scanModel->setHeaderData(2, Qt::Horizontal, "Estado");

    m_scanModel->blockSignals(true);
    m_scanModel->setRowCount(n);
    for (int i = 0; i < n; ++i) {
        auto *check = new QStandardItem();
        check->setCheckable(true);
        check->setCheckState(Qt::Unchecked);
        check->setEditable(false);
        m_scanModel->setItem(i, 0, check);

        auto *ipItem = new QStandardItem(ips[i]);
        ipItem->setEditable(false);
        m_scanModel->setItem(i, 1, ipItem);

        auto *stateItem = new QStandardItem("Escaneando...");
        stateItem->setEditable(false);
        m_scanModel->setItem(i, 2, stateItem);
    }
    m_scanModel->blockSignals(false);

    m_scanTotal = n;

    ui->tableViewNetScan->setModel(m_scanModel);
    configureScanTableHeader();
    ui->tableViewNetScan->setVisible(true);

    statusBarProgressBarScan->setVisible(true);
    statusBarProgressBarScan->setMaximum(n);
    statusBarProgressBarScan->setValue(0);

    m_scanProcessedCount = QSharedPointer<int>::create(0);
    m_scanInProgress = true;

    m_scanWatcher   = new QFutureWatcher<PingResult>(this);
    m_scanFlushTimer = new QTimer(this);
    m_scanFlushTimer->setInterval(150);

    connect(m_scanFlushTimer, &QTimer::timeout, this, [this]() {
        if (!m_scanWatcher || !m_scanModel) return;
        const int total = m_scanWatcher->future().resultCount();
        if (total <= *m_scanProcessedCount) return;
        for (int i = *m_scanProcessedCount; i < total; ++i) {
            const PingResult r = m_scanWatcher->resultAt(i);
            if (i < m_scanModel->rowCount())
                m_scanModel->item(i, 2)->setText(r.alive ? "Online" : "Offline");
        }
        *m_scanProcessedCount = total;
        statusBarProgressBarScan->setValue(total);
        if (ui->tableViewNetScan->isVisible()) {
            statusBar()->showMessage(
                tr("Escaneando… %1 / %2").arg(total).arg(m_scanTotal), 0);
        }
    });

    connect(m_scanWatcher, &QFutureWatcher<PingResult>::finished,
            this, [this, n]() {
                if (m_scanFlushTimer) {
                    m_scanFlushTimer->stop();
                    m_scanFlushTimer->deleteLater();
                    m_scanFlushTimer = nullptr;
                }

                if (m_scanModel && m_scanWatcher) {
                    const int rows = m_scanModel->rowCount();
                    for (int i = *m_scanProcessedCount; i < rows; ++i) {
                        if (i < 0 || i >= rows) continue;
                        const PingResult r = m_scanWatcher->resultAt(i);
                        m_scanModel->item(i, 2)->setText(r.alive ? "Online" : "Offline");
                    }
                    *m_scanProcessedCount = rows;
                }

                m_scanInProgress = false;
                statusBarProgressBarScan->setValue(statusBarProgressBarScan->maximum());

                if (ui->tableViewNetScan->isVisible()) {
                    statusBar()->clearMessage();
                    statusBarProgressBarScan->setVisible(false);
                }

                int online = 0;
                if (m_scanModel) {
                    for (int i = 0; i < m_scanModel->rowCount(); ++i) {
                        if (m_scanModel->item(i, 2) &&
                            m_scanModel->item(i, 2)->text() == "Online")
                            ++online;
                    }
                }

                if (ui->tableViewNetScan->isVisible()) {
                    if (n > 0 && online == 0) {
                        CenteredMessageBox::warning(this, "Escaneo",
                                                    tr("Ningún dispositivo respondió al ping.\n\n"
                                                       "Posibles causas:\n"
                                                       "  • El binario 'ping' no tiene permisos.\n"
                                                       "  • El firewall bloquea ICMP.\n\n"
                                                       "Compruébalo con:\n  ping -c 1 %1")
                                                        .arg(m_scanModel && m_scanModel->rowCount() > 0
                                                                 ? m_scanModel->item(0, 1)->text()
                                                                 : QString("192.168.1.1")));
                    } else {
                        CenteredMessageBox::information(this, "Escaneo",
                                                        tr("Escaneo terminado. %1 de %2 en línea.")
                                                            .arg(online).arg(n));
                    }
                } else {
                    statusBar()->showMessage(
                        tr("Escaneo terminado. %1 de %2 en línea.").arg(online).arg(n),
                        8000);
                }

                if (m_scanWatcher) {
                    m_scanWatcher->deleteLater();
                    m_scanWatcher = nullptr;
                }
            });

    m_scanFlushTimer->start();
    m_scanWatcher->setFuture(
        QtConcurrent::mapped(PingPools::scanning(), ips, performPingScan));
}

void MainWindow::on_insertFromTableBtn_clicked()
{
    if (privilegeLevel != 3) {
        CenteredMessageBox::warning(this, tr("Acceso denegado"),
                                    tr("Sólo un administrador puede insertar dispositivos."));
        return;
    }

    auto *scanModel = qobject_cast<QStandardItemModel *>(ui->tableViewNetScan->model());
    if (!scanModel) {
        CenteredMessageBox::information(this, tr("Insertar"),
                                        tr("No hay resultados de escaneo. Ejecute un escaneo primero."));
        return;
    }
    if (!db.isOpen()) {
        CenteredMessageBox::critical(this, tr("Insertar"),
                                     tr("La base de datos no está abierta."));
        return;
    }

    QStringList selectedIps;
    for (int i = 0; i < scanModel->rowCount(); ++i) {
        auto *check = scanModel->item(i, 0);
        if (!check || check->checkState() != Qt::Checked) continue;
        auto *ipItem = scanModel->item(i, 1);
        if (!ipItem) continue;
        const QString ip = ipItem->text().trimmed();
        if (!ip.isEmpty()) selectedIps << ip;
    }

    if (selectedIps.isEmpty()) {
        CenteredMessageBox::information(this, tr("Insertar"),
                                        tr("No hay filas seleccionadas. Marque al menos una casilla."));
        return;
    }

    QStringList existingIps, newIps;
    {
        QSqlQuery probe(db);
        probe.prepare("SELECT 1 FROM equipos WHERE ip = :ip");
        for (const QString &ip : selectedIps) {
            probe.bindValue(":ip", ip);
            if (probe.exec() && probe.next()) existingIps << ip;
            else                              newIps      << ip;
        }
    }

    if (newIps.isEmpty()) {
        CenteredMessageBox::information(this, tr("Insertar"),
                                        tr("Todas las IPs seleccionadas (%1) ya existen en la base de datos.")
                                            .arg(existingIps.size()));
        return;
    }

    if (!db.transaction()) {
        CenteredMessageBox::critical(this, tr("Insertar"),
                                     tr("No se pudo iniciar la transacción:\n%1").arg(db.lastError().text()));
        return;
    }

    QSqlQuery ins(db);
    ins.prepare("INSERT INTO equipos (ip, descripcion, administrado) "
                "VALUES (:ip, :descripcion, :administrado)");

    int inserted = 0;
    QStringList failed;
    for (const QString &ip : newIps) {
        ins.bindValue(":ip",           ip);
        ins.bindValue(":descripcion",  QStringLiteral("Dispositivo nuevo"));
        ins.bindValue(":administrado", QStringLiteral("Dispositivo administrado"));
        if (ins.exec()) ++inserted;
        else            failed << QStringLiteral("%1 — %2").arg(ip, ins.lastError().text());
    }

    if (!failed.isEmpty()) {
        db.rollback();
        CenteredMessageBox::critical(this, tr("Insertar"),
                                     tr("No se pudieron insertar %1 IPs:\n\n%2")
                                         .arg(failed.size()).arg(failed.join('\n')));
        return;
    }

    if (!db.commit()) {
        db.rollback();
        CenteredMessageBox::critical(this, tr("Insertar"),
                                     tr("No se pudo confirmar la transacción:\n%1").arg(db.lastError().text()));
        return;
    }

    selectModelos();
    updateAlarmButtonsVisibility();

    QString msg = tr("Se insertaron %1 IPs correctamente.").arg(inserted);
    if (!existingIps.isEmpty()) {
        msg += "\n\n" + tr("Se omitieron %1 IPs ya existentes:\n%2")
        .arg(existingIps.size())
            .arg(existingIps.join(", "));
    }
    CenteredMessageBox::information(this, tr("Insertar"), msg);
}

// ============================================================
// Visibilidad de los botones de alarma
// ============================================================
void MainWindow::updateAlarmButtonsVisibility()
{
    if (!db.isOpen()) return;
    QSqlQuery q(db);
    if (!q.exec("SELECT "
                "COALESCE(SUM(CASE WHEN alarm = 'Alarma activa'      THEN 1 ELSE 0 END), 0), "
                "COALESCE(SUM(CASE WHEN alarm = 'Alarma desactivada' THEN 1 ELSE 0 END), 0) "
                "FROM equipos"))
        return;
    if (!q.next()) return;
    const int activeCount = q.value(0).toInt();
    const int mutedCount = q.value(1).toInt();
    if (activeCount == 0 && mutedCount == 0) {
        ui->MuteAlarmSelectedbtn->setVisible(false);
        ui->unMuteAlarmSelectedbtn->setVisible(false);
        return;
    }
    ui->MuteAlarmSelectedbtn->setVisible(activeCount > 0);
    ui->unMuteAlarmSelectedbtn->setVisible(mutedCount > 0);
}

// ============================================================
// F5 — refresca la vista actualmente visible
// ============================================================
void MainWindow::onRefreshCurrentView()
{
    if (ui->tableViewNetScan->isVisible()) {
        statusBar()->showMessage(
            tr("Vista de escaneo: pulse «Escanear» para actualizar."), 3000);
        return;
    }

    if (ui->tableViewHistDevice->isVisible()) {
        if (m_lastHistoryIp.isEmpty()) {
            statusBar()->showMessage(
                tr("No hay historial de dispositivo para refrescar."), 3000);
            return;
        }
        QSqlQuery q(db);
        q.prepare("SELECT * FROM historial WHERE ip = :ip");
        q.bindValue(":ip", m_lastHistoryIp);
        if (q.exec()) {
            modelHistoryDevice->setQuery(q);
            modelHistoryDevice->setHeaderData(1, Qt::Horizontal, tr("FECHA Y HORA"));
            modelHistoryDevice->setHeaderData(2, Qt::Horizontal, tr("DIRECCIÓN IP"));
            modelHistoryDevice->setHeaderData(3, Qt::Horizontal, tr("DESCRIPCIÓN"));
            modelHistoryDevice->setHeaderData(4, Qt::Horizontal, tr("ESTADO DEL DISPOSITIVO"));
            modelHistoryDevice->setHeaderData(5, Qt::Horizontal, tr("TIEMPO TOTAL EN LINEA"));
            modelHistoryDevice->setHeaderData(6, Qt::Horizontal, tr("TIEMPO TOTAL CAÍDO"));
            ui->tableViewHistDevice->hideColumn(0);
            statusBar()->showMessage(
                tr("Historial de %1 actualizado.").arg(m_lastHistoryIp), 3000);
        }
        return;
    }

    if (ui->tableViewHist->isVisible()) {
        selectModeloHist();
        statusBar()->showMessage(tr("Historial actualizado."), 3000);
        return;
    }

    if (ui->outTerminal->isVisible()) {
        statusBar()->showMessage(
            tr("Vista de terminal: use «Atrás» para volver."), 3000);
        return;
    }

    if (ui->tableView->isVisible()) {
        actualizarDB();
        statusBar()->showMessage(tr("Tabla de equipos actualizada."), 3000);
        return;
    }
}

// ============================================================
// Búsqueda persistente
// ============================================================
void MainWindow::onTableClicked(const QModelIndex &index)
{
    if (!m_searchActive) return;

    if (index.column() == EquiposColumn::Check) return;

    clearSearchHighlight();
    statusBar()->showMessage(tr("Búsqueda finalizada"), 3000);
}

void MainWindow::applySearchHighlight(bool scrollToFirst)
{
    if (!model) return;

    const QModelIndex oldCur = ui->tableView->currentIndex();
    const int oldCurId = oldCur.isValid()
                             ? oldCur.sibling(oldCur.row(), EquiposColumn::Id)
                                   .data().toInt()
                             : -1;

    const QStringList terms =
        m_activeSearchTerm.split(QLatin1Char(' '), Qt::SkipEmptyParts);

    m_searchMatchIds.clear();
    ui->tableView->clearSelection();

    auto *sel = ui->tableView->selectionModel();
    int firstMatchRow = -1;
    const int totalRows = model->rowCount();

    for (int row = 0; row < totalRows; ++row) {
        QString haystack;
        for (int col = 0; col < model->columnCount(); ++col) {
            if (ui->tableView->isColumnHidden(col))   continue;
            if (col == EquiposColumn::Check)          continue;

            haystack += model->data(model->index(row, col))
                            .toString().toLower();
            haystack += QLatin1Char(' ');
        }

        bool allMatch = true;
        for (const QString &t : terms) {
            if (!haystack.contains(t)) { allMatch = false; break; }
        }
        if (!allMatch) continue;

        const int id = model->index(row, EquiposColumn::Id).data().toInt();
        m_searchMatchIds.insert(id);

        sel->select(model->index(row, 0),
                    QItemSelectionModel::Select | QItemSelectionModel::Rows);

        if (firstMatchRow < 0) firstMatchRow = row;
    }

    if (firstMatchRow >= 0 && !m_searchMatchIds.contains(oldCurId)) {
        ui->tableView->setCurrentIndex(model->index(firstMatchRow, 0));
    }

    if (scrollToFirst && firstMatchRow >= 0) {
        ui->tableView->scrollTo(model->index(firstMatchRow, 0),
                                QAbstractItemView::PositionAtCenter);
    }

    ui->tableView->viewport()->update();

    if (m_searchMatchIds.isEmpty()) {
        statusBar()->showMessage(
            tr("Sin coincidencias para: %1").arg(m_activeSearchTerm), 5000);
    } else {
        statusBar()->showMessage(
            tr("%1 coincidencia(s) para: %2")
                .arg(m_searchMatchIds.size()).arg(m_activeSearchTerm), 5000);
    }
}

void MainWindow::clearSearchHighlight()
{
    if (!m_searchActive && m_searchMatchIds.isEmpty()) return;
    m_searchActive = false;
    m_searchMatchIds.clear();
    if (ui && ui->tableView)
        ui->tableView->viewport()->update();
}

// ============================================================
// Manejo de pérdida / restauración de conexión
// ============================================================
void MainWindow::onConnectionLost(const QString &reason)
{
    if (m_isRunning) {
        stopMonitoring(/*releaseLeadership=*/false);
    } else {
        if (countdownTimer) countdownTimer->stop();
    }

    if (m_connectionBanner) {
        m_connectionBanner->setText(
            tr("⚠ <b>Sin conexión a la base de datos</b> — reintentando… "
               "· <a href='#retry' style='color:#ffffff;'>Reintentar ahora</a>"
               " <span style='color:#ffdddd;'>(%1)</span>")
                .arg(reason.toHtmlEscaped()));
        m_connectionBanner->setStyleSheet(
            "QLabel { background:#e74c3c; color:#ffffff; "
            "         padding:8px; font-weight:600; border-radius:4px; }");
        m_connectionBanner->setVisible(true);
    }

    if (m_leaderDisplay) m_leaderDisplay->setConnectionState(false);

    setConnectionActionsEnabled(false);

    statusBar()->showMessage(
        tr("Sin conexión a BD — reintentando en segundo plano…"), 0);
}

void MainWindow::onConnectionRestored(qint64 outageMs)
{
    const qint64 secs = outageMs / 1000;

    if (m_leaderElection) {
        m_leaderElection->forceTick();
    }

    if (m_connectionBanner) {
        m_connectionBanner->setText(
            tr("✓ <b>Conexión restablecida</b> (caída: %1 s)").arg(secs));
        m_connectionBanner->setStyleSheet(
            "QLabel { background:#27ae60; color:#ffffff; "
            "         padding:8px; font-weight:600; border-radius:4px; }");
        m_connectionBanner->setVisible(true);
        QTimer::singleShot(4000, this, [this]() {
            if (m_connectionBanner &&
                m_connMonitor && m_connMonitor->isConnected()) {
                m_connectionBanner->setVisible(false);
            }
        });
    }

    if (m_leaderDisplay) m_leaderDisplay->setConnectionState(true);

    setConnectionActionsEnabled(true);

    // [NEW] selectModelos() re-aplica configureTableColumns(), por lo
    // que las columnas ocultas vuelven a su sitio tras la reconexión.
    selectModelos();
    refreshMonitorCountLabel();
    refreshLeaderDisplay();
    updateAlarmButtonsVisibility();

    if (m_leaderElection && m_leaderElection->isLeader() && !m_isRunning) {
        on_action_Iniciar_triggered();
    }

    if (m_leaderElection && m_leaderElection->isLeader()) {
        sonarAlarma();
    }

    statusBar()->showMessage(
        tr("Conexión restablecida tras %1 s.").arg(secs), 5000);
}

void MainWindow::onStillDisconnected(int failures, qint64 outageMs)
{
    Q_UNUSED(failures);
    if (!m_connectionBanner || !m_connectionBanner->isVisible()) return;

    const qint64 secs = outageMs / 1000;
    QString dur;
    if (secs < 60)         dur = tr("%1 s").arg(secs);
    else if (secs < 3600)  dur = tr("%1 min").arg(secs / 60);
    else                   dur = tr("%1 h").arg(secs / 3600);

    m_connectionBanner->setText(
        tr("⚠ <b>Sin conexión a la base de datos</b> — reintentando… "
           "· <a href='#retry' style='color:#ffffff;'>Reintentar ahora</a>"
           " <span style='color:#ffdddd;'>(hace %1)</span>")
            .arg(dur));
}

// ============================================================
// Habilitar / deshabilitar acciones que dependen de BD
// ============================================================
void MainWindow::setConnectionActionsEnabled(bool enabled)
{
    if (!ui) return;

    auto set = [enabled](QWidget *w) { if (w) w->setEnabled(enabled); };
    auto setAction = [enabled](QAction *a) { if (a) a->setEnabled(enabled); };

    set(ui->restartPing);
    set(ui->stopPing);
    set(ui->toolbtn);
    set(ui->saveFileListBtn);
    set(ui->MuteAlarmbtn);
    set(ui->unMuteAlarmbtn);
    set(ui->MuteAlarmSelectedbtn);
    set(ui->unMuteAlarmSelectedbtn);

    setAction(ui->action_Iniciar);
    setAction(ui->action_Detener);
    setAction(ui->actionDescubrir_rango_IP);
    setAction(ui->actionConfiguraci_n);
    setAction(ui->actionactualizarDB);
    setAction(ui->actionMostrarHist);
    setAction(ui->actionEliminarHist);
}

// === FIN DEL ARCHIVO ===