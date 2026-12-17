// monitoringservice.cpp
#include "monitoringservice.h"
#include "leaderelection.h"
#include "pingthread.h"
#include "databasehelper.h"

#include <QTimer>
#include <QSqlQuery>
#include <QSqlError>
#include <QDateTime>
#include <QDebug>

MonitoringService::MonitoringService(QObject *parent)
    : QObject(parent)
    , m_dbHelper()
    , db(m_dbHelper.getDatabase())
{
    // [FIX] Sin early-return: creamos todos los objetos siempre. Si la
    // BD no responde al arrancar, el leader tick (cada 5 s) reintentará
    // la conexión y tomará el relevo automáticamente cuando vuelva.
    if (!db.isOpen() && !db.open()) {
        qWarning() << "[Service] BD no disponible al arrancar. "
                   << "El servicio arrancará en modo degradado.";
    }

    m_leader = new LeaderElection(db, LeaderElection::Kind::Service, this);
    connect(m_leader, &LeaderElection::leadershipChanged,
            this, &MonitoringService::onLeadershipChanged);

    m_pingThread = new PingThread(this);

    m_countdownTimer = new QTimer(this);
    m_countdownTimer->setInterval(1000);
    connect(m_countdownTimer, &QTimer::timeout,
            this, &MonitoringService::onCountdownTick);

    m_watchdogTimer = new QTimer(this);
    m_watchdogTimer->setSingleShot(true);
    connect(m_watchdogTimer, &QTimer::timeout,
            this, &MonitoringService::onWatchdogTimeout);

    connect(m_pingThread, &PingThread::log, this, [](const QString &msg) {
        qInfo().noquote() << "[Ping]" << msg;
    });
    connect(m_pingThread, &PingThread::totalOfflineLabel,
            this, [](int n) {
                qInfo() << "[Ping] dispositivos caídos:" << n;
            });

    connect(m_pingThread, &PingThread::progress, this,
            [this](int pct) { Q_UNUSED(pct); });

    connect(m_pingThread, &PingThread::cycleFinished,
            this, &MonitoringService::onCycleFinished);
}

MonitoringService::~MonitoringService()
{
    stop();
}

// ------------------------------------------------------------
// [NEW] initialize() NUNCA devuelve false. Si la BD está caída,
// arranca en modo degradado; el tick del leader (cada 5 s) hace
// los reintentos de reconexión.
// ------------------------------------------------------------
bool MonitoringService::initialize()
{
    if (m_dbHelper.ensureConnected()) {
        if (m_initRetryCount > 0) {
            qInfo() << "[Service] ✅ BD recuperada tras"
                    << m_initRetryCount << " intento/s.";
            m_initRetryCount = 0;
        }
        return true;
    }

    if (m_initRetryCount == 0) {
        qWarning() << "[Service] ⚠ BD no disponible al arrancar. "
                   << "El servicio arranca en modo degradado y "
                   << "reintentará vía leader tick (cada 5 s).";
    }
    ++m_initRetryCount;
    return true;   // arrancar siempre; auto-recuperación vía leader tick
}

void MonitoringService::start()
{
    if (!m_leader) return;
    qInfo() << "[Service] UUID:" << LeaderElection::instanceUuid()
            << "— heartbeat cada 5 s, lease 60 s.";
    m_leader->start(5000);
}

void MonitoringService::stop()
{
    if (m_leader) m_leader->stop();
    stopMonitoringCycle();
}

void MonitoringService::onLeadershipChanged(bool isLeader)
{
    if (isLeader) {
        qInfo() << "[Service] === LÍDER ==="
                << "Ningún App activo. Tomando el relevo (solo monitoreo).";
        startMonitoringCycle();
    } else {
        if (m_isRunning) {
            qInfo() << "[Service] Pérdida de liderazgo "
                       "(probablemente un App arrancó). Deteniendo monitoreo.";
        } else {
            qInfo() << "[Service] MODO ESPERA — otro proceso es líder. "
                       "El servicio tomará el relevo automáticamente si el "
                       "líder cae.";
        }
        stopMonitoringCycle();
    }
}

void MonitoringService::startMonitoringCycle()
{
    if (m_isRunning) return;

    m_secondsRemaining = loadRestartSeconds();
    m_isRunning        = true;

    qInfo() << "[Service] Iniciando ciclo de monitoreo (próximo en"
            << m_secondsRemaining << "s)";

    const int watchdogMs = qMax(300, m_secondsRemaining * 10) * 1000;
    m_watchdogTimer->start(watchdogMs);

    m_pingThread->start();
}

void MonitoringService::stopMonitoringCycle()
{
    if (!m_isRunning) return;

    if (m_watchdogTimer) m_watchdogTimer->stop();

    m_pingThread->stop();
    if (!m_pingThread->wait(2000))
        qWarning() << "[Service] PingThread no terminó a tiempo.";

    m_isRunning = false;
    m_countdownTimer->stop();
}

void MonitoringService::onCountdownTick()
{
    if (m_secondsRemaining <= 0) return;
    --m_secondsRemaining;

    if (m_secondsRemaining == 0) {
        m_countdownTimer->stop();
        m_secondsRemaining = loadRestartSeconds();

        const int watchdogMs = qMax(300, m_secondsRemaining * 10) * 1000;
        m_watchdogTimer->start(watchdogMs);

        qInfo() << "[Service] Lanzando nuevo ciclo de monitoreo.";
        m_pingThread->start();
    }
}

void MonitoringService::onCycleFinished()
{
    if (!m_isRunning) return;

    if (m_watchdogTimer) m_watchdogTimer->stop();

    QString err;
    if (!DatabaseHelper::incrementMonitorCount(db, &err)) {
        qWarning() << "[Service] No se pudo incrementar monitorCount:"
                   << err;
    } else {
        qInfo() << "[Service] monitorCount ="
                << DatabaseHelper::getMonitorCount(db);
    }

    ++m_cycleCount;

    qInfo() << "[Service] Ciclo" << m_cycleCount
            << "completado. Próximo en" << loadRestartSeconds() << "s";

    m_secondsRemaining = loadRestartSeconds();
    m_countdownTimer->start();
}

void MonitoringService::onWatchdogTimeout()
{
    if (!m_isRunning) return;

    qWarning() << "[Service] ⚠ Watchdog disparado: el ciclo lleva"
               << "demasiado tiempo sin completarse. Reiniciando hilo.";

    m_pingThread->stop();
    if (!m_pingThread->wait(3000))
        qWarning() << "[Service] PingThread no terminó al forzar reinicio.";

    m_secondsRemaining = loadRestartSeconds();
    const int watchdogMs = qMax(300, m_secondsRemaining * 10) * 1000;
    m_watchdogTimer->start(watchdogMs);

    m_pingThread->start();
}

int MonitoringService::loadRestartSeconds()
{
    QSqlQuery q(db);
    q.prepare("SELECT value FROM timers WHERE timerName = 'restartTimer'");
    if (q.exec() && q.next()) {
        const int v = q.value(0).toInt();
        if (v > 0) return v;
    }
    return 30;
}