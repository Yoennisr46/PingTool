// leaderelection.h
#ifndef LEADERELECTION_H
#define LEADERELECTION_H

#include <QObject>
#include <QString>
#include <QSqlDatabase>
#include <QTimer>

class LeaderElection : public QObject
{
    Q_OBJECT
public:
    enum class Kind { App, Service };

    static QString instanceUuid();
    static QString kindToString(Kind k);
    static Kind    kindFromString(const QString &s);

    explicit LeaderElection(QSqlDatabase db,
                            Kind kind = Kind::App,
                            QObject *parent = nullptr);
    ~LeaderElection() override;

    void start(int heartbeatIntervalMs = 5000);
    void stop();

    // [NEW] Fuerza un tick inmediato (probe + renew/claim).
    // Útil cuando el ConnectionMonitor detecta que la red volvió y
    // queremos verificar el liderazgo YA, sin esperar hasta 5 s.
    void forceTick() { tick(); }

    bool isLeader()  const { return m_isLeader; }
    bool isRunning() const { return timer && timer->isActive(); }
    Kind kind()      const { return m_kind; }

    void releaseLeadership();

    QString instanceName() const;
    QString leaderDisplayName(bool *isSelf = nullptr) const;

signals:
    void leadershipChanged(bool isLeader);

private slots:
    void tick();

private:
    bool tryBecomeLeader();
    void renewHeartbeat();
    bool probeConnection(QString *errOut = nullptr);

    QSqlDatabase db;
    QTimer *timer = nullptr;
    QString uuid;
    Kind m_kind;
    bool m_isLeader = false;
    bool m_initialStateNotified = false;

    int m_connectionFailures = 0;

    int m_forcedClaimAttempts = 0;
    static constexpr int kForcedClaimAfter = 24;

    static constexpr int kLeaseMs        = 30000;
    static constexpr int kServiceLeaseMs = 60000;
};

#endif // LEADERELECTION_H