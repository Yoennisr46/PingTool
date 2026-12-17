// backupmanager.h
#ifndef BACKUPMANAGER_H
#define BACKUPMANAGER_H

#include <QObject>
#include <QString>
#include <QDateTime>
#include <QSqlDatabase>

class QTimer;

// Gestor de respaldos de la base de datos.
//
// Formato de salida: pingtool_backup_YYYYMMDD_HHMMSS.sql  (o .zip)
//
// Estrategia de volcado:
//   - SQLite   → dumper nativo propio (tablas + índices + triggers + views)
//   - MySQL    → mysqldump (single-transaction, routines)
//   - Postgres → pg_dump (--no-owner --no-privileges)
// Si la herramienta nativa no está disponible, se reporta error.
//
// Búsqueda de la herramienta de volcado (orden de prioridad):
//   1. Ruta manual configurada en settings (mysqldumpPath / pgdumpPath)
//   2. Junto al ejecutable de PingTool
//   3. PATH del sistema
//   4. [Windows] Rutas estándar: MySQL Server, MariaDB, XAMPP, WAMP,
//      Laragon, PostgreSQL, Chocolatey
//   5. [Windows] Clave de registro HKLM\SOFTWARE\MySQL AB
//
// Compresión:
//   - Linux/macOS → `zip -j -9`
//   - Windows     → `tar.exe -a -c -f` (bsdtar, Windows 10+)
//                   fallback: PowerShell `Compress-Archive`
//
// El backup manual es un método ESTÁTICO para que SettingsWindow
// pueda invocarlo sin necesitar una instancia del planificador.
// La programación automática vive en la instancia de MainWindow.
class BackupManager : public QObject
{
    Q_OBJECT
public:
    enum Frequency {
        Daily    = 0,
        Weekly   = 1,
        Monthly  = 2,
        Disabled = 3
    };

    explicit BackupManager(QSqlDatabase &db, QObject *parent = nullptr);
    ~BackupManager() override;

    // ---- Backup manual ----
    static QString backupNow(QSqlDatabase &db,
                             const QString &outputDir,
                             bool compressZip,
                             QString *errorOut = nullptr);

    // ---- [NEW] Resolución de la herramienta de volcado ----
    // toolName: "mysqldump" o "pg_dump"
    // db: si no es nullptr, se lee primero el setting manual
    //     (mysqldumpPath / pgdumpPath).
    // debugInfo: si se pasa, se rellena con la lista de rutas probadas
    //            (útil para mostrar al usuario en el diálogo de error).
    //
    // Devuelve ruta absoluta al ejecutable, o QString() si no se encuentra.
    static QString resolveDumpTool(const QString &toolName,
                                   QSqlDatabase *db = nullptr,
                                   QString *debugInfo = nullptr);

    // ---- Programación ----
    void startScheduler();
    void stopScheduler();
    void reloadSchedule();

    // ---- Helpers estáticos (lectura de ajustes) ----
    static QString  defaultBackupDir();
    static QString  frequencyToString(Frequency f);
    static Frequency frequencyFromString(const QString &s);

    static bool     loadEnabled(QSqlDatabase &db);
    static Frequency loadFrequency(QSqlDatabase &db);
    static int      loadHour(QSqlDatabase &db);
    static int      loadDayOfWeek(QSqlDatabase &db);
    static int      loadDayOfMonth(QSqlDatabase &db);
    static int      loadMaxKeep(QSqlDatabase &db);
    static QString  loadBackupDir(QSqlDatabase &db);
    static bool     loadCompressZip(QSqlDatabase &db);
    static QDateTime loadLastRun(QSqlDatabase &db);

signals:
    void backupCompleted(bool success, const QString &message);

private slots:
    void onTimerTick();

private:
    bool shouldRunNow(const QDateTime &now) const;

    QString doBackup(QString *errorOut);

    QSqlDatabase &m_db;
    QTimer  *m_checkTimer = nullptr;
    bool     m_enabled     = false;
    Frequency m_freq       = Disabled;
    int      m_hour        = 2;
    int      m_dayOfWeek   = 0;
    int      m_dayOfMonth  = 1;
    int      m_maxKeep     = 10;
    QString  m_dir;
    bool     m_compress    = true;
};

#endif // BACKUPMANAGER_H