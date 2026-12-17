// monitoringservice.h
#ifndef MONITORINGSERVICE_H
#define MONITORINGSERVICE_H

#include <QObject>
#include <QSqlDatabase>
#include "databasehelper.h"

class LeaderElection;
class PingThread;
class QTimer;

class MonitoringService : public QObject
{
    Q_OBJECT
public:
    explicit MonitoringService(QObject *parent = nullptr);
    ~MonitoringService() override;

    bool initialize();
    void start();
    void stop();

private slots:
    void onLeadershipChanged(bool isLeader);
    void onCountdownTick();
    void onWatchdogTimeout();
    void onCycleFinished();

private:
    void startMonitoringCycle();
    void stopMonitoringCycle();
    int  loadRestartSeconds();

    DatabaseHelper m_dbHelper;
    QSqlDatabase   db;

    LeaderElection *m_leader         = nullptr;
    PingThread     *m_pingThread     = nullptr;
    QTimer         *m_countdownTimer = nullptr;
    QTimer         *m_watchdogTimer  = nullptr;

    bool m_isRunning        = false;
    int  m_secondsRemaining = 0;
    int  m_cycleCount       = 0;

    // [NEW] Contador de reintentos de conexión en initialize().
    // Sólo informativo (log); la reconexión real la hace el tick de
    // LeaderElection cada 5 s.
    int  m_initRetryCount   = 0;
};

#endif // MONITORINGSERVICE_H