// waitingconnectiondialog.cpp
#include "waitingconnectiondialog.h"
#include "dbconfig.h"

#include <QLabel>
#include <QPushButton>
#include <QTimer>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QMessageBox>
#include <QStandardPaths>
#include <QDir>
#include <QFileInfo>
#include <QSqlQuery>
#include <QSqlDatabase>
#include <QDebug>

WaitingConnectionDialog::WaitingConnectionDialog(QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(tr("Conexión a la base de datos"));
    setModal(true);
    setMinimumWidth(520);

    auto *lay = new QVBoxLayout(this);
    lay->setContentsMargins(24, 20, 24, 16);
    lay->setSpacing(10);

    m_titleLabel = new QLabel(
        tr("<h2>No se puede conectar a la base de datos</h2>"), this);
    m_titleLabel->setTextFormat(Qt::RichText);
    lay->addWidget(m_titleLabel);

    const DbConfig cfg = DbConfig::load();
    m_targetLabel = new QLabel(this);
    m_targetLabel->setTextFormat(Qt::RichText);
    m_targetLabel->setText(
        tr("<b>Destino:</b> <code>%1</code>")
            .arg(cfg.description().toHtmlEscaped()));
    m_targetLabel->setWordWrap(true);
    lay->addWidget(m_targetLabel);

    m_statusLabel = new QLabel(tr("Reintentando… (intento 1)"), this);
    m_statusLabel->setStyleSheet("color:#7f8c8d; font-size:9.5pt;");
    lay->addWidget(m_statusLabel);

    m_backupNoteLabel = new QLabel(
        tr("<i>Si elige «Usar SQLite local», la configuración remota "
           "actual se guardará como respaldo y podrá restaurarla "
           "desde Configuración → General → Base de datos.</i>"), this);
    m_backupNoteLabel->setTextFormat(Qt::RichText);
    m_backupNoteLabel->setWordWrap(true);
    m_backupNoteLabel->setStyleSheet("color:#7f8c8d; font-size:9pt;");
    lay->addWidget(m_backupNoteLabel);

    auto *btnRow = new QHBoxLayout();
    m_btnLocal  = new QPushButton(tr("Usar SQLite local"), this);
    m_btnCancel = new QPushButton(tr("Cancelar"), this);
    btnRow->addStretch();
    btnRow->addWidget(m_btnLocal);
    btnRow->addWidget(m_btnCancel);
    lay->addLayout(btnRow);

    connect(m_btnLocal,  &QPushButton::clicked,
            this, &WaitingConnectionDialog::onSwitchToLocal);
    connect(m_btnCancel, &QPushButton::clicked, this, [this]() {
        m_result = Cancelled;
        reject();
    });

    m_timer = new QTimer(this);
    m_timer->setInterval(3000);
    connect(m_timer, &QTimer::timeout, this, &WaitingConnectionDialog::tick);
    m_timer->start();

    // Primer intento inmediato (en el próximo ciclo del event loop).
    QTimer::singleShot(0, this, &WaitingConnectionDialog::tick);
}

void WaitingConnectionDialog::tick()
{
    ++m_attempts;

    if (m_helper.ensureConnected()) {
        if (m_timer) m_timer->stop();
        m_result = Connected;
        qInfo() << "[WaitingConnection] BD disponible tras"
                << m_attempts << " intento/s.";
        accept();
        return;
    }

    m_statusLabel->setText(
        tr("Reintentando… (intento %1)").arg(m_attempts));
}

void WaitingConnectionDialog::onSwitchToLocal()
{
    if (m_timer) m_timer->stop();

    // 1. Guardar backup de la config remota actual (si aplica).
    QString backupPath;
    const DbConfig oldCfg = DbConfig::load();
    if (oldCfg.mode == DbConfig::Remote) {
        backupPath = QDir(QStandardPaths::writableLocation(
                              QStandardPaths::AppConfigLocation))
                         .filePath("PingTool.remote.bak");
        QDir().mkpath(QFileInfo(backupPath).absolutePath());
        oldCfg.saveTo(backupPath);
        qInfo() << "[WaitingConnection] Backup de config remota guardado en:"
                << backupPath;
    }

    // 2. Cambiar a SQLite local.
    DbConfig newCfg;
    newCfg.mode = DbConfig::LocalSqlite;
    QString err;
    if (!newCfg.save(&err)) {
        QMessageBox::critical(
            this, tr("Error"),
            tr("No se pudo guardar la nueva configuración:\n\n%1").arg(err));
        if (m_timer) m_timer->start();
        return;
    }

    // 3. Informar y cerrar.
    QString infoText = tr("La configuración se ha cambiado a SQLite local.");
    if (!backupPath.isEmpty()) {
        infoText += "\n\n" + tr(
            "La configuración remota anterior se guardó en:\n%1")
            .arg(QDir::toNativeSeparators(backupPath));
    }
    QMessageBox::information(this, tr("Cambiado a SQLite local"), infoText);

    m_result = SwitchedToLocal;
    accept();
}