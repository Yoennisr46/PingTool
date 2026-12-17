// connectionmonitor.cpp
#include "connectionmonitor.h"

#include <QTimer>
#include <QSqlQuery>
#include <QSqlError>
#include <QDebug>

ConnectionMonitor::ConnectionMonitor(QSqlDatabase &db, QObject *parent)
    : QObject(parent), m_db(db)
{
    m_timer = new QTimer(this);
    m_timer->setInterval(m_healthyIntervalMs);
    connect(m_timer, &QTimer::timeout, this, &ConnectionMonitor::tick);
}

ConnectionMonitor::~ConnectionMonitor() { stop(); }

void ConnectionMonitor::start(int healthyIntervalMs)
{
    m_healthyIntervalMs = qMax(1000, healthyIntervalMs);
    m_currentIntervalMs = m_healthyIntervalMs;
    m_timer->setInterval(m_currentIntervalMs);
    m_timer->start();
    QTimer::singleShot(0, this, &ConnectionMonitor::tick);
}

void ConnectionMonitor::stop()
{
    if (m_timer) m_timer->stop();
}

void ConnectionMonitor::checkNow()
{
    if (!m_timer) return;
    if (!m_connected) {
        m_currentIntervalMs = m_healthyIntervalMs;
        m_timer->setInterval(m_currentIntervalMs);
    }
    tick();
}

qint64 ConnectionMonitor::currentOutageMs() const
{
    return m_connected ? 0 : m_outageClock.elapsed();
}

bool ConnectionMonitor::probeAndReconnect(QString *errorOut)
{
    {
        QSqlQuery q(m_db);
        if (q.exec("SELECT 1") && q.next())
            return true;
        if (errorOut) *errorOut = q.lastError().text();
    }
    m_db.close();
    if (m_db.open())
        return true;
    if (errorOut) *errorOut = m_db.lastError().text();
    return false;
}

void ConnectionMonitor::tick()
{
    QString err;
    const bool ok = probeAndReconnect(&err);

    if (ok) {
        if (!m_connected) {
            m_connected = true;
            const qint64 outageMs = m_outageClock.elapsed();
            m_failures          = 0;
            m_currentIntervalMs = m_healthyIntervalMs;
            m_timer->setInterval(m_currentIntervalMs);
            qInfo() << "[ConnectionMonitor] ✅ Conexión restablecida tras"
                    << outageMs / 1000 << "s.";
            emit connectionRestored(outageMs);
        }
        return;
    }

    ++m_failures;
    if (m_connected) {
        m_connected = false;
        m_outageClock.start();
        qWarning() << "[ConnectionMonitor] ⚠ Conexión perdida:" << err;
        emit connectionLost(err);
    } else {
        emit stillDisconnected(m_failures, m_outageClock.elapsed());
    }

    const int next = qMin(m_currentIntervalMs * 2, kMaxIntervalMs);
    if (next != m_currentIntervalMs) {
        m_currentIntervalMs = next;
        m_timer->setInterval(m_currentIntervalMs);
        qInfo() << "[ConnectionMonitor] Próximo intento en"
                << m_currentIntervalMs / 1000 << "s.";
    }
}