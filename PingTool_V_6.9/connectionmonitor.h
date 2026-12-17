// connectionmonitor.h
#ifndef CONNECTIONMONITOR_H
#define CONNECTIONMONITOR_H

#include <QObject>
#include <QSqlDatabase>
#include <QElapsedTimer>

class QTimer;

// Watchdog de conexión a BD.
//
// Corre un QTimer en el hilo dueño (main / service thread) que ejecuta
// `SELECT 1` sobre la conexión compartida. Si falla, intenta cerrar y
// reabrir el QSqlDatabase (preserva QSqlTableModel y otros clientes
// que referencian la conexión por NOMBRE, no por handle).
//
// Ciclo:
//   - Conectado:  probe cada `healthyIntervalMs` (20 s por defecto).
//   - Desconectado: backoff exponencial 40 → 60 → 120 → 300 s (tope).
//   - Botón "Reintentar ahora" → checkNow() fuerza un probe inmediato
//     y resetea el backoff.
//
// Emite:
//   connectionLost(reason)              → 1 vez al detectar la caída.
//   stillDisconnected(failures, ms)     → cada tick mientras siga caída.
//   connectionRestored(ms)              → 1 vez al recuperar.
class ConnectionMonitor : public QObject
{
    Q_OBJECT
public:
    explicit ConnectionMonitor(QSqlDatabase &db, QObject *parent = nullptr);
    ~ConnectionMonitor() override;

    void start(int healthyIntervalMs = 20000);
    void stop();
    void checkNow();

    bool   isConnected()       const { return m_connected; }
    qint64 currentOutageMs()   const;

signals:
    void connectionLost(const QString &reason);
    void connectionRestored(qint64 outageMs);
    void stillDisconnected(int consecutiveFailures, qint64 outageMs);

private slots:
    void tick();

private:
    bool probeAndReconnect(QString *errorOut = nullptr);

    QSqlDatabase &m_db;
    QTimer       *m_timer          = nullptr;
    bool          m_connected      = true;
    QElapsedTimer m_outageClock;
    int           m_failures       = 0;
    int           m_healthyIntervalMs = 20000;
    int           m_currentIntervalMs = 20000;

    static constexpr int kMaxIntervalMs = 300000;  // 5 min
};

#endif // CONNECTIONMONITOR_H