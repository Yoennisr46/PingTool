// threadpoolhelper.cpp
#include "threadpoolhelper.h"
#include "databasehelper.h"

#include <QThread>
#include <QSqlDatabase>
#include <QDebug>
#include <QtGlobal>

namespace {

// [FIX] Factor de rendimiento por plataforma.
//
// En Windows cada `ping.exe` es un proceso real del SO (no un thread
// ligero). Crear 32 procesos concurrentes satura el gestor de procesos
// y deja sin recursos a la UI. Por eso limitamos al 70% del cálculo
// teórico. En Linux/macOS `ping` es mucho más ligero y usamos el 100%.
double platformFactor()
{
#ifdef Q_OS_WIN
    return 0.70;
#else
    return 1.00;
#endif
}

// Lee el override desde la tabla settings. 0/"" => auto.
int resolve(QSqlDatabase &db, const QString &key, int def)
{
    const QString s = DatabaseHelper::getSetting(db, key);
    if (s.isEmpty()) return def;
    bool ok = false;
    const int v = s.toInt(&ok);
    return (ok && v > 0) ? v : def;
}

int monitoringDefault()
{
    const int ideal = QThread::idealThreadCount();
    const int n     = qRound(ideal * 2 * platformFactor());

#ifdef Q_OS_WIN
    const int minV = qRound(8  * platformFactor());
    const int maxV = qRound(32 * platformFactor());
#else
    const int minV = 8;
    const int maxV = 32;
#endif
    return qBound(minV, n, maxV);
}

int scanningDefault()
{
    const int ideal = QThread::idealThreadCount();
    const int n     = qRound(ideal * 4 * platformFactor());

#ifdef Q_OS_WIN
    const int minV = qRound(16 * platformFactor());
    const int maxV = qRound(64 * platformFactor());
#else
    const int minV = 16;
    const int maxV = 64;
#endif
    return qBound(minV, n, maxV);
}

} // namespace

QThreadPool *PingPools::monitoring()
{
    static QThreadPool pool;
    static bool init = false;
    if (!init) {
        DatabaseHelper helper;
        QSqlDatabase db = helper.getDatabase();
        const int n = resolve(db, QStringLiteral("monitorThreads"),
                              monitoringDefault());
        pool.setMaxThreadCount(n);
        pool.setObjectName(QStringLiteral("PingMonitoringPool"));
#ifdef Q_OS_WIN
        qInfo() << "[PingPools] Monitoreo (Windows, 70%):" << n << "hilos"
                << "(idealThreadCount =" << QThread::idealThreadCount() << ")";
#else
        qInfo() << "[PingPools] Monitoreo:" << n << "hilos"
                << "(idealThreadCount =" << QThread::idealThreadCount() << ")";
#endif
        init = true;
    }
    return &pool;
}

QThreadPool *PingPools::scanning()
{
    static QThreadPool pool;
    static bool init = false;
    if (!init) {
        DatabaseHelper helper;
        QSqlDatabase db = helper.getDatabase();
        const int n = resolve(db, QStringLiteral("scanThreads"),
                              scanningDefault());
        pool.setMaxThreadCount(n);
        pool.setObjectName(QStringLiteral("PingScanningPool"));
#ifdef Q_OS_WIN
        qInfo() << "[PingPools] Escaneo (Windows, 70%):" << n << "hilos";
#else
        qInfo() << "[PingPools] Escaneo:" << n << "hilos";
#endif
        init = true;
    }
    return &pool;
}