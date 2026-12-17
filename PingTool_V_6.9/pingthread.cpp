// pingthread.cpp
#include "pingthread.h"
#include "threadpoolhelper.h"

#include <QProcess>
#include <QSqlQuery>
#include <QSqlError>
#include <QHostAddress>
#include <QAbstractSocket>
#include <QtConcurrent>
#include <QFutureWatcher>
#include <algorithm>

static QPair<QString, bool> performPing(const QString &ip, std::atomic<bool> *stopFlag) {
    if (stopFlag->load()) return qMakePair(ip, false);

    QHostAddress addr(ip);
    if (addr.protocol() == QAbstractSocket::UnknownNetworkLayerProtocol)
        return qMakePair(ip, false);

    QProcess ping;
#ifdef Q_OS_WIN
    ping.start("ping", QStringList() << "-n" << "1" << ip);
#else
    ping.start("ping", QStringList() << "-c" << "1" << "-W" << "3" << ip);
#endif

    if (!ping.waitForFinished(3000)) {
        ping.kill();
        ping.waitForFinished();
    }

    if (stopFlag->load()) return qMakePair(ip, false);

    const QString output = QString::fromLocal8Bit(ping.readAllStandardOutput());

#ifdef Q_OS_WIN
    const bool success = (ping.exitCode() == 0) &&
                         output.contains("TTL=", Qt::CaseInsensitive);
#else
    const bool success = (ping.exitCode() == 0) &&
                         (output.contains("ttl=",  Qt::CaseInsensitive) ||
                          output.contains("time", Qt::CaseInsensitive));
#endif

    return qMakePair(ip, success);
}

PingThread::PingThread(QObject *parent) : QThread(parent) {}
PingThread::~PingThread() {}

void PingThread::stop() { m_stopRequested.store(true); }

void PingThread::run() {
    m_stopRequested.store(false);

    runCycle();

    emit progress(100);
    emit cycleFinished();
}

void PingThread::runCycle() {
    DatabaseHelper dbHelper;
    QSqlDatabase db = dbHelper.getDatabase();

    // [NEW] Throttle del log: sólo avisamos en el 1er fallo y luego
    // cada 10 ciclos. Evita spam cuando la BD está caída 10 minutos.
    if (!db.isOpen() && !db.open()) {
        ++m_dbFailStreak;
        if (m_dbFailStreak == 1 || m_dbFailStreak % 10 == 0) {
            emit log(QStringLiteral(
                         "Sin conexión a BD (intento %1). "
                         "Se reintentará en el próximo ciclo.")
                         .arg(m_dbFailStreak));
        }
        return;
    }
    if (m_dbFailStreak > 0) {
        emit log(QStringLiteral(
                     "Conexión a BD restablecida (tras %1 ciclo/s).")
                     .arg(m_dbFailStreak));
        m_dbFailStreak = 0;
    }

    QVector<QString> ipList;
    {
        QSqlQuery query(db);
        query.prepare("SELECT ip FROM equipos WHERE administrado = 'Dispositivo administrado'");
        if (!query.exec()) {
            emit log("Error al obtener las IPs administradas: "
                     + query.lastError().text());
            return;
        }
        while (query.next() && !m_stopRequested.load())
            ipList.append(query.value(0).toString());
    }

    const int total = ipList.size();
    if (total == 0) {
        emit log("No se encontraron dispositivos administrados "
                 "(0 IPs en la tabla equipos).");
        return;
    }

    if (m_stopRequested.load())
        return;

    QFutureWatcher<QPair<QString, bool>> watcher;
    QList<QPair<QString, bool>> results;

    connect(&watcher, &QFutureWatcher<QPair<QString, bool>>::progressValueChanged,
            this, [this, total](int finished) {
                const int pct = std::min(99, (finished * 100) / total);
                emit progress(pct);
            });

    auto future = QtConcurrent::mapped(
        PingPools::monitoring(),
        ipList,
        [this](const QString &ip) { return performPing(ip, &m_stopRequested); });

    watcher.setFuture(future);

    QEventLoop loop;
    connect(&watcher, &QFutureWatcher<QPair<QString, bool>>::finished,
            &loop, &QEventLoop::quit);
    loop.exec();

    const int count = watcher.future().resultCount();
    results.reserve(count);
    for (int i = 0; i < count; ++i)
        results.append(watcher.future().resultAt(i));

    const int offlineCount = std::count_if(
        results.begin(), results.end(),
        [](const auto &p){ return !p.second; });
    emit totalOfflineLabel(offlineCount);

    for (const auto &r : results) {
        if (m_stopRequested.load()) break;
        const QString state = r.second ? "Dispositivo activo"
                                       : "¡Dispositivo inalcanzable!";
        if (!dbHelper.updateEquipmentState(r.first, state,
                                           QDateTime::currentDateTime()))
            qWarning() << "Error al actualizar estado de IP:" << r.first;
    }
}