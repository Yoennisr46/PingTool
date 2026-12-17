// backupmanager.cpp
#include "backupmanager.h"
#include "databasehelper.h"
#include "dbconfig.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTextStream>
#include <QSqlQuery>
#include <QSqlError>
#include <QSqlRecord>
#include <QSqlField>
#include <QProcess>
#include <QProcessEnvironment>
#include <QStandardPaths>
#include <QCoreApplication>
#include <QSettings>
#include <QTimer>
#include <QDebug>
#include <QThread>
#include <QMetaType>

// ============================================================
// Helpers internos
// ============================================================
namespace {

QString quoteSqlite(const QString &id)
{
    QString escaped = id;
    escaped.replace("\"", "\"\"");
    return QStringLiteral("\"%1\"").arg(escaped);
}

QString escapeSqliteString(const QString &s)
{
    QString out = s;
    out.replace('\'', "''");
    return QStringLiteral("'%1'").arg(out);
}

QString sqlValue(const QVariant &v)
{
    if (v.isNull())
        return QStringLiteral("NULL");

    switch (v.typeId()) {
    case QMetaType::Int:
    case QMetaType::LongLong:
    case QMetaType::UInt:
    case QMetaType::ULongLong:
        return QString::number(v.toLongLong());
    case QMetaType::Double:
    case QMetaType::Float:
        return QString::number(v.toDouble(), 'g', 17);
    case QMetaType::Bool:
        return v.toBool() ? QStringLiteral("1") : QStringLiteral("0");
    case QMetaType::QByteArray:
        return QStringLiteral("X'%1'")
            .arg(QString::fromLatin1(v.toByteArray().toHex()));
    default:
        return escapeSqliteString(v.toString());
    }
}

QString makeBackupBaseName()
{
    return QStringLiteral("pingtool_backup_%1")
    .arg(QDateTime::currentDateTime().toString("yyyyMMdd_HHmmss"));
}

// ------------------------------------------------------------
// [NEW] Candidatos a directorios con mysqldump.exe / pg_dump.exe
// en Windows. Se recorren en orden; el primero que exista gana.
// ------------------------------------------------------------
#ifdef Q_OS_WIN
QStringList windowsCandidateDirs(const QString &toolName)
{
    QStringList dirs;

    if (toolName.startsWith(QLatin1String("mysqldump"))) {
        // MySQL Server
        for (const char *ver : { "9.2", "9.1", "9.0", "8.4", "8.0", "5.7" }) {
            dirs << QStringLiteral("C:/Program Files/MySQL/MySQL Server %1/bin")
            .arg(QString::fromLatin1(ver));
            dirs << QStringLiteral("C:/Program Files (x86)/MySQL/MySQL Server %1/bin")
                        .arg(QString::fromLatin1(ver));
        }
        // MariaDB
        for (const char *ver : { "11.5", "11.4", "11.3", "11.2", "11.1",
                                "11.0", "10.11", "10.6", "10.5", "10.4" }) {
            dirs << QStringLiteral("C:/Program Files/MariaDB %1/bin")
            .arg(QString::fromLatin1(ver));
            dirs << QStringLiteral("C:/Program Files (x86)/MariaDB %1/bin")
                        .arg(QString::fromLatin1(ver));
        }
        // Paquetes todo-en-uno
        dirs << QStringLiteral("C:/xampp/mysql/bin");
        dirs << QStringLiteral("C:/xampp/mariadb/bin");

        // WAMP64: C:/wamp64/bin/mysql/mysqlX.Y.Z/bin
        {
            QDir wamp(QStringLiteral("C:/wamp64/bin/mysql"));
            if (wamp.exists()) {
                const auto subs = wamp.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot);
                for (const QFileInfo &fi : subs)
                    dirs << fi.absoluteFilePath() + QStringLiteral("/bin");
            }
            dirs << QStringLiteral("C:/wamp/bin/mysql/bin");
        }
        // Laragon: C:/laragon/bin/mysql/mysql-X.Y.Z-winx64/bin
        {
            QDir laragon(QStringLiteral("C:/laragon/bin/mysql"));
            if (laragon.exists()) {
                const auto subs = laragon.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot);
                for (const QFileInfo &fi : subs)
                    dirs << fi.absoluteFilePath() + QStringLiteral("/bin");
            }
        }
        // Chocolatey
        {
            QDir choco(QStringLiteral("C:/ProgramData/chocolatey/lib"));
            if (choco.exists()) {
                const auto subs = choco.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot);
                for (const QFileInfo &fi : subs) {
                    if (fi.fileName().contains(QLatin1String("mysql"), Qt::CaseInsensitive) ||
                        fi.fileName().contains(QLatin1String("mariadb"), Qt::CaseInsensitive)) {
                        dirs << fi.absoluteFilePath() + QStringLiteral("/tools/bin");
                        dirs << fi.absoluteFilePath() + QStringLiteral("/bin");
                    }
                }
            }
        }
    } else if (toolName.startsWith(QLatin1String("pg_dump"))) {
        for (const char *ver : { "17", "16", "15", "14", "13", "12", "11" }) {
            dirs << QStringLiteral("C:/Program Files/PostgreSQL/%1/bin")
            .arg(QString::fromLatin1(ver));
            dirs << QStringLiteral("C:/Program Files (x86)/PostgreSQL/%1/bin")
                        .arg(QString::fromLatin1(ver));
        }
        dirs << QStringLiteral("C:/PostgreSQL/bin");
        dirs << QStringLiteral("C:/xampp/postgresql/bin");

        // Recorrer también cualquier versión bajo PostgreSQL/
        QDir pg(QStringLiteral("C:/Program Files/PostgreSQL"));
        if (pg.exists()) {
            const auto subs = pg.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot);
            for (const QFileInfo &fi : subs)
                dirs << fi.absoluteFilePath() + QStringLiteral("/bin");
        }
    }

    return dirs;
}
#endif

// ------------------------------------------------------------
// Volcado SQLite nativo
// ------------------------------------------------------------
bool dumpSqlite(QSqlDatabase &db, const QString &sqlPath, QString *errorOut)
{
    QFile f(sqlPath);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (errorOut) *errorOut = "No se pudo crear " + sqlPath;
        return false;
    }

    QTextStream out(&f);
    out << "-- PingTool SQLite backup\n"
        << "-- Generado: "
        << QDateTime::currentDateTime().toString(Qt::ISODate) << "\n"
        << "-- Driver: " << db.driverName() << "\n\n"
        << "PRAGMA foreign_keys=OFF;\n"
        << "BEGIN TRANSACTION;\n\n";

    struct Entry { QString name, type, sql; };
    QVector<Entry> tables, indexes, triggers, views;

    {
        QSqlQuery q(db);
        if (!q.exec("SELECT name, type, sql FROM sqlite_master "
                    "WHERE sql IS NOT NULL ORDER BY type, name")) {
            if (errorOut) *errorOut = q.lastError().text();
            f.close();
            return false;
        }
        while (q.next()) {
            Entry e{q.value(0).toString(),
                    q.value(1).toString(),
                    q.value(2).toString()};
            if (e.type == "table")        tables.append(e);
            else if (e.type == "index")   indexes.append(e);
            else if (e.type == "trigger") triggers.append(e);
            else if (e.type == "view")    views.append(e);
        }
    }

    for (const Entry &t : tables) {
        if (t.name.startsWith("sqlite_")) continue;
        out << "-- ===== Tabla: " << t.name << " =====\n";
        out << "DROP TABLE IF EXISTS " << quoteSqlite(t.name) << ";\n";
        out << t.sql << ";\n";

        QSqlQuery rows(db);
        if (!rows.exec(QStringLiteral("SELECT * FROM %1")
                           .arg(quoteSqlite(t.name)))) {
            out << "-- ERROR leyendo filas: " << rows.lastError().text() << "\n\n";
            continue;
        }
        const QSqlRecord rec = rows.record();
        const int n = rec.count();

        while (rows.next()) {
            QStringList cols, vals;
            for (int i = 0; i < n; ++i) {
                cols << quoteSqlite(rec.fieldName(i));
                vals << sqlValue(rows.value(i));
            }
            out << "INSERT INTO " << quoteSqlite(t.name)
                << " (" << cols.join(", ") << ") VALUES ("
                << vals.join(", ") << ");\n";
        }
        out << "\n";
    }

    for (const Entry &i : indexes)  out << i.sql << ";\n";
    if (!indexes.isEmpty()) out << "\n";
    for (const Entry &t : triggers) out << t.sql << ";\n";
    if (!triggers.isEmpty()) out << "\n";
    for (const Entry &v : views)    out << v.sql << ";\n";
    if (!views.isEmpty()) out << "\n";

    out << "COMMIT;\n"
        << "PRAGMA foreign_keys=ON;\n";
    f.close();
    return true;
}

// ------------------------------------------------------------
// Volcado MySQL / MariaDB con mysqldump
//
// [NEW] `dbForSettings` permite leer `mysqldumpPath` desde la BD.
//       Si es nullptr, solo se buscan rutas automáticas.
// ------------------------------------------------------------
bool dumpMysql(const DbConfig &cfg, const QString &sqlPath, QString *errorOut,
               QSqlDatabase *dbForSettings = nullptr)
{
    QString debugInfo;
    const QString prog = BackupManager::resolveDumpTool(
        QStringLiteral("mysqldump"), dbForSettings, &debugInfo);

    if (prog.isEmpty()) {
        if (errorOut) {
            *errorOut = QStringLiteral(
                            "No se encontró <b>mysqldump</b> en este sistema.\n\n"
                            "<b>Búsquedas realizadas:</b><br>%1<br><br>"
                            "<b>Soluciones:</b>\n"
                            "  • Instale el cliente de MySQL o MariaDB.\n"
                            "  • Añada el directorio <code>bin</code> al PATH.\n"
                            "  • Copie <code>mysqldump.exe</code> junto a PingTool.\n"
                            "  • O configure la ruta manual en "
                            "<b>Configuración → Respaldo → Ruta de mysqldump</b>.")
                            .arg(debugInfo.toHtmlEscaped()
                                     .replace('\n', QLatin1String("<br>")));
        }
        return false;
    }

    qInfo() << "[BackupManager] mysqldump:" << prog;

    QStringList args;
    args << "--host=" + cfg.host
         << "--port=" + QString::number(cfg.port)
         << "--user=" + cfg.user
         << "--single-transaction"
         << "--routines"
         << "--triggers"
         << "--default-character-set=utf8mb4"
         << "--result-file=" + sqlPath
         << cfg.dbName;

    QProcess p;
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert("MYSQL_PWD", cfg.password);
    p.setProcessEnvironment(env);
    p.start(prog, args);
    if (!p.waitForFinished(300000)) {
        p.kill();
        if (errorOut) *errorOut = "mysqldump agotó el tiempo de espera.";
        return false;
    }
    if (p.exitCode() != 0) {
        if (errorOut)
            *errorOut = "mysqldump falló: "
                        + QString::fromLocal8Bit(p.readAllStandardError());
        return false;
    }
    return QFile::exists(sqlPath);
}

// ------------------------------------------------------------
// Volcado PostgreSQL con pg_dump
// ------------------------------------------------------------
bool dumpPostgres(const DbConfig &cfg, const QString &sqlPath, QString *errorOut,
                  QSqlDatabase *dbForSettings = nullptr)
{
    QString debugInfo;
    const QString prog = BackupManager::resolveDumpTool(
        QStringLiteral("pg_dump"), dbForSettings, &debugInfo);

    if (prog.isEmpty()) {
        if (errorOut) {
            *errorOut = QStringLiteral(
                            "No se encontró <b>pg_dump</b> en este sistema.\n\n"
                            "<b>Búsquedas realizadas:</b><br>%1<br><br>"
                            "<b>Soluciones:</b>\n"
                            "  • Instale el cliente de PostgreSQL.\n"
                            "  • Añada el directorio <code>bin</code> al PATH.\n"
                            "  • Copie <code>pg_dump.exe</code> junto a PingTool.\n"
                            "  • O configure la ruta manual en "
                            "<b>Configuración → Respaldo → Ruta de pg_dump</b>.")
                            .arg(debugInfo.toHtmlEscaped()
                                     .replace('\n', QLatin1String("<br>")));
        }
        return false;
    }

    qInfo() << "[BackupManager] pg_dump:" << prog;

    QStringList args;
    args << "--host=" + cfg.host
         << "--port=" + QString::number(cfg.port)
         << "--username=" + cfg.user
         << "--no-password"
         << "--no-owner"
         << "--no-privileges"
         << "--format=plain"
         << "--file=" + sqlPath
         << cfg.dbName;

    QProcess p;
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert("PGPASSWORD", cfg.password);
    p.setProcessEnvironment(env);
    p.start(prog, args);
    if (!p.waitForFinished(300000)) {
        p.kill();
        if (errorOut) *errorOut = "pg_dump agotó el tiempo de espera.";
        return false;
    }
    if (p.exitCode() != 0) {
        if (errorOut)
            *errorOut = "pg_dump falló: "
                        + QString::fromLocal8Bit(p.readAllStandardError());
        return false;
    }
    return QFile::exists(sqlPath);
}

// ------------------------------------------------------------
// Compresión ZIP multiplataforma
// ------------------------------------------------------------
bool compressZip(const QString &sqlPath, const QString &zipPath, QString *errorOut)
{
#ifdef Q_OS_WIN
    {
        QProcess p;
        p.start("tar.exe",
                {"-a", "-c", "-f", zipPath,
                 "-C", QFileInfo(sqlPath).absolutePath(),
                 QFileInfo(sqlPath).fileName()});
        if (p.waitForFinished(120000) && p.exitCode() == 0
            && QFile::exists(zipPath))
            return true;
    }
    {
        QProcess p;
        p.start("powershell",
                {"-NoProfile", "-NonInteractive", "-Command",
                 QStringLiteral("Compress-Archive -LiteralPath '%1' "
                                "-DestinationPath '%2' -Force")
                     .arg(sqlPath, zipPath)});
        if (p.waitForFinished(180000) && p.exitCode() == 0
            && QFile::exists(zipPath))
            return true;
        if (errorOut)
            *errorOut = "No se pudo comprimir (tar y Compress-Archive fallaron).";
    }
#else
    {
        QProcess p;
        p.start("zip", {"-j", "-9", zipPath, sqlPath});
        if (!p.waitForFinished(120000)) { p.kill(); }
        if (p.exitCode() == 0 && QFile::exists(zipPath))
            return true;
        if (errorOut)
            *errorOut = "zip falló: "
                        + QString::fromLocal8Bit(p.readAllStandardError());
    }
#endif
    return false;
}

// ------------------------------------------------------------
// Limpieza de copias antiguas
// ------------------------------------------------------------
void cleanupOldBackups(const QString &dir, int maxKeep)
{
    if (maxKeep <= 0) return;
    QDir d(dir);
    if (!d.exists()) return;

    const QStringList filters = {
        "pingtool_backup_*.zip",
        "pingtool_backup_*.sql"
    };
    QFileInfoList files = d.entryInfoList(filters, QDir::Files, QDir::Time);
    std::sort(files.begin(), files.end(),
              [](const QFileInfo &a, const QFileInfo &b){
                  return a.lastModified() < b.lastModified();
              });

    while (files.size() > maxKeep) {
        QFile::remove(files.first().absoluteFilePath());
        files.removeFirst();
    }
}

} // namespace

// ============================================================
// BackupManager
// ============================================================
BackupManager::BackupManager(QSqlDatabase &db, QObject *parent)
    : QObject(parent), m_db(db)
{
    m_checkTimer = new QTimer(this);
    m_checkTimer->setInterval(60 * 1000);
    connect(m_checkTimer, &QTimer::timeout, this, &BackupManager::onTimerTick);
}

BackupManager::~BackupManager() { stopScheduler(); }

// ------------------------------------------------------------
// [NEW] resolveDumpTool — búsqueda en cascada
// ------------------------------------------------------------
QString BackupManager::resolveDumpTool(const QString &toolName,
                                       QSqlDatabase *db,
                                       QString *debugInfo)
{
    QStringList tried;
    auto record = [&](const QString &s) { tried << s; };

#ifdef Q_OS_WIN
    const QString exeName = toolName + QStringLiteral(".exe");
#else
    const QString exeName = toolName;
#endif

    // 1) Setting manual
    if (db && db->isOpen()) {
        const QString key = (toolName.startsWith(QLatin1String("mysqldump")))
        ? QStringLiteral("mysqldumpPath")
        : QStringLiteral("pgdumpPath");
        const QString manual = DatabaseHelper::getSetting(*db, key).trimmed();
        if (!manual.isEmpty()) {
            record(QStringLiteral("setting ") + key + QStringLiteral(": ") + manual);
            const QFileInfo fi(manual);
            if (fi.exists() && fi.isFile())
                return QDir::toNativeSeparators(fi.absoluteFilePath());
        }
    }

    // 2) Junto al ejecutable de PingTool
    {
        const QString local = QDir(QCoreApplication::applicationDirPath())
        .filePath(exeName);
        record(QStringLiteral("junto al exe: ") + local);
        const QFileInfo fi(local);
        if (fi.exists() && fi.isFile())
            return QDir::toNativeSeparators(fi.absoluteFilePath());
    }

    // 3) PATH del sistema
    {
        const QString inPath = QStandardPaths::findExecutable(exeName);
        record(QStringLiteral("PATH: ") + (inPath.isEmpty() ? "(no)" : inPath));
        if (!inPath.isEmpty())
            return inPath;
    }

#ifdef Q_OS_WIN
    // 4) Rutas estándar de Windows (MySQL, MariaDB, XAMPP, WAMP,
    //    Laragon, Chocolatey, PostgreSQL).
    {
        const QStringList candidates = windowsCandidateDirs(toolName);
        for (const QString &dir : candidates) {
            const QString candidate = QDir(dir).filePath(exeName);
            record(QStringLiteral("ruta estándar: ") + candidate);
            if (QFileInfo::exists(candidate))
                return QDir::toNativeSeparators(candidate);
        }
    }

    // 5) Registro de Windows (HKLM\SOFTWARE\MySQL AB)
    if (toolName.startsWith(QLatin1String("mysqldump"))) {
        QSettings reg(QStringLiteral("HKEY_LOCAL_MACHINE\\SOFTWARE\\MySQL AB"),
                      QSettings::NativeFormat);
        for (const QString &grp : reg.childGroups()) {
            reg.beginGroup(grp);
            const QString loc = reg.value(QStringLiteral("Location")).toString();
            reg.endGroup();
            if (loc.isEmpty()) continue;
            const QString candidate =
                QDir(loc).filePath(QStringLiteral("bin/") + exeName);
            record(QStringLiteral("registro HKLM: ") + candidate);
            if (QFileInfo::exists(candidate))
                return QDir::toNativeSeparators(candidate);
        }
    }
#endif

    if (debugInfo)
        *debugInfo = QStringLiteral("• ") + tried.join(QStringLiteral("\n• "));
    return QString();
}

// ------------------------------------------------------------
// Backup manual (estático)
// ------------------------------------------------------------
QString BackupManager::backupNow(QSqlDatabase &db,
                                 const QString &outputDir,
                                 bool compressZipFlag,
                                 QString *errorOut)
{
    if (errorOut) errorOut->clear();

    if (!db.isOpen()) {
        if (errorOut) *errorOut = "La base de datos no está abierta.";
        return QString();
    }

    QString dir = outputDir.isEmpty() ? defaultBackupDir() : outputDir;
    if (!QDir().mkpath(dir)) {
        if (errorOut) *errorOut = "No se pudo crear el directorio " + dir;
        return QString();
    }

    const QString base = makeBackupBaseName();
    const QString sqlPath  = QDir(dir).filePath(base + ".sql");
    const QString zipPath  = QDir(dir).filePath(base + ".zip");

    const DbConfig cfg = DbConfig::load();
    bool ok = false;

    if (cfg.mode == DbConfig::LocalSqlite)
        ok = dumpSqlite(db, sqlPath, errorOut);
    else if (cfg.driver == QLatin1String("QMYSQL")
             || cfg.driver == QLatin1String("QMARIADB"))
        ok = dumpMysql(cfg, sqlPath, errorOut, &db);       // [NEW] pasar db
    else if (cfg.driver == QLatin1String("QPSQL"))
        ok = dumpPostgres(cfg, sqlPath, errorOut, &db);    // [NEW] pasar db
    else {
        if (errorOut) *errorOut = "Driver no soportado: " + cfg.driver;
        return QString();
    }

    if (!ok) {
        QFile::remove(sqlPath);
        return QString();
    }

    if (compressZipFlag) {
        QString zipErr;
        if (compressZip(sqlPath, zipPath, &zipErr)) {
            QFile::remove(sqlPath);
            return zipPath;
        }
        qWarning() << "[BackupManager] ZIP falló:" << zipErr
                   << "— se conserva el .sql sin comprimir.";
    }
    return sqlPath;
}

// ------------------------------------------------------------
// Programación
// ------------------------------------------------------------
void BackupManager::startScheduler()
{
    reloadSchedule();
    if (m_enabled && m_freq != Disabled)
        m_checkTimer->start();
    else
        m_checkTimer->stop();
}

void BackupManager::stopScheduler()
{
    if (m_checkTimer) m_checkTimer->stop();
}

void BackupManager::reloadSchedule()
{
    m_enabled     = loadEnabled(m_db);
    m_freq        = loadFrequency(m_db);
    m_hour        = loadHour(m_db);
    m_dayOfWeek   = loadDayOfWeek(m_db);
    m_dayOfMonth  = loadDayOfMonth(m_db);
    m_maxKeep     = loadMaxKeep(m_db);
    m_dir         = loadBackupDir(m_db);
    m_compress    = loadCompressZip(m_db);

    if (m_dir.isEmpty()) m_dir = defaultBackupDir();

    qInfo() << "[BackupManager] Programación:"
            << "enabled=" << m_enabled
            << "freq=" << frequencyToString(m_freq)
            << "hour=" << m_hour
            << "dir=" << m_dir
            << "keep=" << m_maxKeep;
}

void BackupManager::onTimerTick()
{
    if (!m_enabled || m_freq == Disabled) return;
    if (!shouldRunNow(QDateTime::currentDateTime())) return;

    QString err;
    const QString path = doBackup(&err);

    if (path.isEmpty()) {
        qWarning() << "[BackupManager] Backup automático falló:" << err;
        emit backupCompleted(false, err);
        return;
    }

    cleanupOldBackups(QFileInfo(path).absolutePath(), m_maxKeep);
    DatabaseHelper::setSetting(
        m_db, QStringLiteral("backupLastRun"),
        QDateTime::currentDateTime().toString(Qt::ISODate));

    qInfo() << "[BackupManager] Backup automático OK:" << path;
    emit backupCompleted(true, path);
}

bool BackupManager::shouldRunNow(const QDateTime &now) const
{
    const QDateTime lastRun = loadLastRun(m_db);
    if (lastRun.isValid() && lastRun.date() == now.date())
        return false;

    switch (m_freq) {
    case Daily:
        break;
    case Weekly:
        if ((now.date().dayOfWeek() - 1) != m_dayOfWeek) return false;
        break;
    case Monthly:
        if (now.date().day() != m_dayOfMonth) return false;
        break;
    default:
        return false;
    }

    if (now.time().hour() < m_hour) return false;
    return true;
}

QString BackupManager::doBackup(QString *errorOut)
{
    if (errorOut) errorOut->clear();

    QString err;
    const QString path = backupNow(m_db, m_dir, m_compress, &err);

    if (path.isEmpty()) {
        if (errorOut) *errorOut = err;
        return QString();
    }
    return path;
}

// ============================================================
// Helpers estáticos
// ============================================================
QString BackupManager::defaultBackupDir()
{
    const QString base = QStandardPaths::writableLocation(
        QStandardPaths::AppLocalDataLocation);
    return QDir(base).filePath("backups");
}

QString BackupManager::frequencyToString(Frequency f)
{
    switch (f) {
    case Daily:    return "daily";
    case Weekly:   return "weekly";
    case Monthly:  return "monthly";
    default:       return "disabled";
    }
}

BackupManager::Frequency BackupManager::frequencyFromString(const QString &s)
{
    const QString v = s.trimmed().toLower();
    if (v == "daily")   return Daily;
    if (v == "weekly")  return Weekly;
    if (v == "monthly") return Monthly;
    return Disabled;
}

bool BackupManager::loadEnabled(QSqlDatabase &db)
{
    return DatabaseHelper::getSetting(db, "backupEnabled", "0") == "1";
}

BackupManager::Frequency BackupManager::loadFrequency(QSqlDatabase &db)
{
    return frequencyFromString(
        DatabaseHelper::getSetting(db, "backupFrequency", "disabled"));
}

int BackupManager::loadHour(QSqlDatabase &db)
{
    return DatabaseHelper::getSetting(db, "backupHour", "2").toInt();
}

int BackupManager::loadDayOfWeek(QSqlDatabase &db)
{
    return DatabaseHelper::getSetting(db, "backupDayOfWeek", "0").toInt();
}

int BackupManager::loadDayOfMonth(QSqlDatabase &db)
{
    return DatabaseHelper::getSetting(db, "backupDayOfMonth", "1").toInt();
}

int BackupManager::loadMaxKeep(QSqlDatabase &db)
{
    return qMax(1, DatabaseHelper::getSetting(db, "backupMaxKeep", "10").toInt());
}

QString BackupManager::loadBackupDir(QSqlDatabase &db)
{
    return DatabaseHelper::getSetting(db, "backupDir");
}

bool BackupManager::loadCompressZip(QSqlDatabase &db)
{
    return DatabaseHelper::getSetting(db, "backupCompressZip", "1") == "1";
}

QDateTime BackupManager::loadLastRun(QSqlDatabase &db)
{
    const QString s = DatabaseHelper::getSetting(db, "backupLastRun");
    if (s.isEmpty()) return QDateTime();
    return QDateTime::fromString(s, Qt::ISODate);
}

// === FIN DEL ARCHIVO ===