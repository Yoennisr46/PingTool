// leaderelection.cpp
#include "leaderelection.h"
#include <QSqlQuery>
#include <QSqlError>
#include <QDateTime>
#include <QThread>
#include <QUuid>
#include <QSysInfo>
#include <QDebug>

QString LeaderElection::instanceUuid()
{
    static const QString uuid =
        QUuid::createUuid().toString(QUuid::WithoutBraces);
    return uuid;
}

QString LeaderElection::kindToString(Kind k)
{
    return k == Kind::Service ? QStringLiteral("service")
                              : QStringLiteral("app");
}

LeaderElection::Kind LeaderElection::kindFromString(const QString &s)
{
    return s == QLatin1String("service") ? Kind::Service : Kind::App;
}

LeaderElection::LeaderElection(QSqlDatabase db, Kind kind, QObject *parent)
    : QObject(parent), db(db), timer(new QTimer(this)),
      uuid(instanceUuid()), m_kind(kind)
{
    connect(timer, &QTimer::timeout, this, &LeaderElection::tick);
}

LeaderElection::~LeaderElection()
{
    stop();
    releaseLeadership();
}

QString LeaderElection::instanceName() const
{
    const QString host = QSysInfo::machineHostName();
    if (host.isEmpty())
        return m_kind == Kind::Service ? QStringLiteral("servicio")
                                       : QStringLiteral("app");
    return m_kind == Kind::Service
               ? QStringLiteral("servicio@%1").arg(host)
               : host;
}

QString LeaderElection::leaderDisplayName(bool *isSelf) const
{
    if (isSelf) *isSelf = false;

    if (!db.isOpen()) {
        if (isSelf) *isSelf = m_isLeader;
        return m_isLeader ? instanceName() : QStringLiteral("(BD cerrada)");
    }

    QSqlQuery q(db);
    q.prepare("SELECT leader_uuid, leader_kind, "
              "       COALESCE(leader_name, '') "
              "FROM pingtool_leader WHERE id = 1");
    if (!q.exec() || !q.next()) {
        if (isSelf) *isSelf = m_isLeader;
        return m_isLeader ? instanceName() : QStringLiteral("Sin líder");
    }

    const QString rowUuid = q.value(0).toString();
    const QString rowKind = q.value(1).toString();
    const QString rowName = q.value(2).toString();

    if (rowUuid.isEmpty()) {
        if (isSelf) *isSelf = m_isLeader;
        return m_isLeader ? instanceName() : QStringLiteral("Sin líder");
    }

    if (isSelf) *isSelf = (rowUuid == uuid);

    if (rowUuid == uuid)
        return instanceName();

    if (!rowName.isEmpty())
        return QStringLiteral("%1 (%2)").arg(rowName, rowKind);

    return QStringLiteral("%1… (%2)")
        .arg(rowUuid.left(8), rowKind);
}

void LeaderElection::start(int intervalMs)
{
    timer->stop();
    timer->setInterval(intervalMs);
    timer->start();
    m_initialStateNotified = false;
    m_connectionFailures   = 0;
    m_forcedClaimAttempts  = 0;
    tick();
}

void LeaderElection::stop()
{
    timer->stop();
}

bool LeaderElection::probeConnection(QString *errOut)
{
    {
        QSqlQuery probe(db);
        if (probe.exec("SELECT 1") && probe.next())
            return true;
        if (errOut) *errOut = probe.lastError().text();
    }
    db.close();
    if (db.open())
        return true;
    if (errOut) *errOut = db.lastError().text();
    return false;
}

void LeaderElection::tick()
{
    QString err;
    if (!probeConnection(&err)) {
        ++m_connectionFailures;
        if (m_connectionFailures == 1 || m_connectionFailures % 60 == 0) {
            qWarning() << "[Leader] Conexión BD caída ("
                       << m_connectionFailures << " intento/s):"
                       << err;
        }
        return;
    }
    if (m_connectionFailures > 0) {
        qInfo() << "[Leader] ✅ Conexión BD restablecida tras"
                << m_connectionFailures << " intento/s.";
        m_connectionFailures = 0;
    }

    if (m_isLeader) {
        renewHeartbeat();
    } else {
        if (tryBecomeLeader()) {
            m_isLeader = true;
            m_initialStateNotified = true;
            m_forcedClaimAttempts  = 0;
            qInfo() << "[Leader] adquirido por" << uuid
                    << "(" << instanceName() << ")"
                    << "tipo:" << kindToString(m_kind);
            emit leadershipChanged(true);
        } else if (!m_initialStateNotified) {
            m_initialStateNotified = true;
            bool isSelf = false;
            const QString cur = leaderDisplayName(&isSelf);
            qInfo() << "[Leader] MODO ESPERA — líder actual:" << cur
                    << "· esta instancia:" << uuid
                    << "(" << instanceName() << ")"
                    << "tipo:" << kindToString(m_kind);
            emit leadershipChanged(false);
        }
    }
}

bool LeaderElection::tryBecomeLeader()
{
    const QDateTime now = QDateTime::currentDateTime();
    const int leaseMs = (m_kind == Kind::Service) ? kServiceLeaseMs : kLeaseMs;
    const QDateTime threshold = now.addMSecs(-leaseMs);
    const QString kindStr     = kindToString(m_kind);
    const QString nameStr     = instanceName();

    const bool forceClaim = (m_kind == Kind::Service)
                            && (m_forcedClaimAttempts >= kForcedClaimAfter);

    if (forceClaim) {
        qWarning() << "[Leader] ⚠ Forzando reclamo tras"
                   << m_forcedClaimAttempts
                   << "intentos fallidos (posible reloj desincronizado).";
    }

    QSqlQuery q(db);
    if (m_kind == Kind::Service) {
        if (forceClaim) {
            q.prepare("UPDATE pingtool_leader "
                      "SET leader_uuid = :u, last_heartbeat = :t, "
                      "    leader_kind = :k, leader_name = :name, "
                      "    heartbeat_count = heartbeat_count + 1 "
                      "WHERE id = 1 "
                      "  AND (leader_kind IS NULL OR leader_kind != 'app' "
                      "       OR leader_uuid IS NULL)");
        } else {
            q.prepare("UPDATE pingtool_leader "
                      "SET leader_uuid = :u, last_heartbeat = :t, "
                      "    leader_kind = :k, leader_name = :name, "
                      "    heartbeat_count = heartbeat_count + 1 "
                      "WHERE id = 1 "
                      "  AND (leader_uuid IS NULL "
                      "       OR last_heartbeat IS NULL "
                      "       OR last_heartbeat < :threshold)");
        }
    } else {
        q.prepare("UPDATE pingtool_leader "
                  "SET leader_uuid = :u, last_heartbeat = :t, "
                  "    leader_kind = :k, leader_name = :name, "
                  "    heartbeat_count = heartbeat_count + 1 "
                  "WHERE id = 1 "
                  "  AND (leader_uuid IS NULL "
                  "       OR last_heartbeat IS NULL "
                  "       OR last_heartbeat < :threshold "
                  "       OR leader_kind = 'service' "
                  "       OR leader_kind IS NULL)");
    }
    q.bindValue(":u", uuid);
    q.bindValue(":t", now);
    q.bindValue(":k", kindStr);
    q.bindValue(":name", nameStr);
    if (!forceClaim)
        q.bindValue(":threshold", threshold);

    if (!q.exec()) {
        qWarning() << "[Leader] claim error:" << q.lastError().text();
        if (m_kind == Kind::Service)
            ++m_forcedClaimAttempts;
        return false;
    }

    const bool claimed = (q.numRowsAffected() == 1);
    if (!claimed && m_kind == Kind::Service)
        ++m_forcedClaimAttempts;
    else if (claimed)
        m_forcedClaimAttempts = 0;

    return claimed;
}

void LeaderElection::renewHeartbeat()
{
    const QDateTime now = QDateTime::currentDateTime();

    QSqlQuery q(db);
    q.prepare("UPDATE pingtool_leader "
              "SET last_heartbeat = :t, "
              "    heartbeat_count = heartbeat_count + 1 "
              "WHERE id = 1 AND leader_uuid = :u");
    q.bindValue(":t", now);
    q.bindValue(":u", uuid);

    if (!q.exec()) {
        ++m_connectionFailures;
        if (m_connectionFailures == 1 || m_connectionFailures % 60 == 0) {
            qWarning() << "[Leader] fallo al renovar heartbeat ("
                       << m_connectionFailures << "):"
                       << q.lastError().text();
        }
        return;
    }
    m_connectionFailures = 0;

    if (q.numRowsAffected() == 0) {
        qWarning() << "[Leader] perdido por" << uuid
                   << "(" << instanceName() << ") — otra instancia tomó el relevo.";
        m_isLeader = false;
        m_initialStateNotified = true;
        emit leadershipChanged(false);
    }
}

void LeaderElection::releaseLeadership()
{
    if (!m_isLeader || !db.isOpen()) return;

    QSqlQuery q(db);
    q.prepare("UPDATE pingtool_leader "
              "SET leader_uuid = NULL, last_heartbeat = NULL, "
              "    leader_kind = NULL, leader_name = NULL "
              "WHERE id = 1 AND leader_uuid = :u");
    q.bindValue(":u", uuid);
    q.exec();

    m_isLeader = false;
    qInfo() << "[Leader] liberado por" << uuid << "(" << instanceName() << ")";
}