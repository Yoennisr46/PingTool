// pingthread.h
#ifndef PINGTHREAD_H
#define PINGTHREAD_H

#include <QThread>
#include <QString>
#include <atomic>
#include "databasehelper.h"

class PingThread : public QThread {
    Q_OBJECT
public:
    explicit PingThread(QObject *parent = nullptr);
    ~PingThread();

    void stop();

signals:
    void progress(int percentage);
    void log(const QString &message);
    void totalOfflineLabel(int total);
    void cycleFinished();

protected:
    void run() override;

private:
    void runCycle();

    std::atomic<bool> m_stopRequested{false};

    // [NEW] Contador de ciclos consecutivos sin poder abrir la BD.
    // Se resetea en cuanto un ciclo consigue conectarse. Se usa para
    // throttlear el log de error (1, 10, 20, 30, … en vez de cada ciclo).
    int m_dbFailStreak = 0;
};

#endif // PINGTHREAD_H