// databasehelper.cpp
#include "databasehelper.h"
#include "dbconfig.h"
#include <atomic>
#include <QSqlError>
#include <QCryptographicHash>
#include <QDebug>
#include <QDateTime>
#include <QThread>
#include <QtConcurrent>
#include <QMutex>
#include <QElapsedTimer>
#include <QDir>
#include <QFileInfo>

// ============================================================
// Quoting portable de identificadores SQL
// ============================================================
static QString quoteIdent(QSqlDatabase &db, const QString &name)
{
    const QString driver = db.driverName();
    if (driver == QLatin1String("QMYSQL") || driver == QLatin1String("QMARIADB"))
        return QStringLiteral("`%1`").arg(name);
    return QStringLiteral("\"%1\"").arg(name);
}

// ============================================================
// Helpers de introspección
// ============================================================
static bool columnExists(QSqlDatabase &db,
                         const QString &table,
                         const QString &column)
{
    const QString driver = db.driverName();
    QSqlQuery info(db);

    if (driver == QLatin1String("QSQLITE")) {
        info.prepare(QString("PRAGMA table_info(%1)").arg(table));
        if (!info.exec()) return false;
        while (info.next()) {
            if (info.value("name").toString().compare(column, Qt::CaseInsensitive) == 0)
                return true;
        }
        return false;
    }
    if (driver == QLatin1String("QMYSQL") || driver == QLatin1String("QMARIADB")) {
        info.prepare("SELECT 1 FROM information_schema.columns "
                     "WHERE table_schema = DATABASE() "
                     "AND table_name = :t AND column_name = :c");
        info.bindValue(":t", table);
        info.bindValue(":c", column);
        return info.exec() && info.next();
    }
    if (driver == QLatin1String("QPSQL")) {
        info.prepare("SELECT 1 FROM information_schema.columns "
                     "WHERE table_schema = current_schema() "
                     "AND table_name = :t AND column_name = :c");
        info.bindValue(":t", table);
        info.bindValue(":c", column);
        return info.exec() && info.next();
    }
    return false;
}

static bool tableExists(QSqlDatabase &db, const QString &table)
{
    const QString driver = db.driverName();
    QSqlQuery q(db);
    if (driver == QLatin1String("QSQLITE")) {
        q.prepare("SELECT 1 FROM sqlite_master "
                  "WHERE type='table' AND name = :t");
    } else if (driver == QLatin1String("QMYSQL") || driver == QLatin1String("QMARIADB")) {
        q.prepare("SELECT 1 FROM information_schema.tables "
                  "WHERE table_schema = DATABASE() AND table_name = :t");
    } else if (driver == QLatin1String("QPSQL")) {
        q.prepare("SELECT 1 FROM information_schema.tables "
                  "WHERE table_schema = current_schema() AND table_name = :t");
    } else {
        return false;
    }
    q.bindValue(":t", table);
    return q.exec() && q.next();
}

static bool settingsKeyIsPrimaryKey(QSqlDatabase &db)
{
    const QString driver = db.driverName();
    if (driver == QLatin1String("QMYSQL") || driver == QLatin1String("QMARIADB")) {
        QSqlQuery q(db);
        q.prepare("SELECT 1 FROM information_schema.statistics "
                  "WHERE table_schema = DATABASE() "
                  "  AND table_name  = 'settings' "
                  "  AND column_name = 'key' "
                  "  AND index_name  = 'PRIMARY'");
        return q.exec() && q.next();
    }
    if (driver == QLatin1String("QPSQL")) {
        QSqlQuery q(db);
        q.prepare("SELECT 1 FROM information_schema.table_constraints tc "
                  "JOIN information_schema.key_column_usage kcu "
                  "  ON tc.constraint_name = kcu.constraint_name "
                  "WHERE tc.table_name = 'settings' "
                  "  AND tc.constraint_type = 'PRIMARY KEY' "
                  "  AND kcu.column_name = 'key'");
        return q.exec() && q.next();
    }
    if (driver == QLatin1String("QSQLITE")) {
        QSqlQuery q(db);
        q.prepare("PRAGMA table_info(settings)");
        if (!q.exec()) return false;
        while (q.next()) {
            if (q.value("name").toString().compare("key", Qt::CaseInsensitive) == 0)
                return q.value("pk").toInt() > 0;
        }
    }
    return false;
}

static void addColumnIfMissing(QSqlDatabase &db,
                               const QString &table,
                               const QString &column,
                               const QString &definition)
{
    if (columnExists(db, table, column))
        return;

    QSqlQuery alter(db);
    const QString sql = QString("ALTER TABLE %1 ADD COLUMN %2 %3")
                            .arg(quoteIdent(db, table),
                                 quoteIdent(db, column),
                                 definition);
    if (!alter.exec(sql)) {
        qWarning() << "[ensureDatabaseSchema] No se pudo añadir"
                   << table + "." + column << ":" << alter.lastError().text();
    } else {
        qInfo() << "[ensureDatabaseSchema] Columna añadida:"
                << table + "." + column;
    }
}

// ============================================================
// AUTO_INCREMENT para MySQL/MariaDB
// ============================================================
static void ensureAutoIncrement(QSqlDatabase &db,
                                const QString &table,
                                const QString &column = QStringLiteral("id"))
{
    const QString driver = db.driverName();
    if (driver != QLatin1String("QMYSQL") &&
        driver != QLatin1String("QMARIADB"))
        return;
    if (!columnExists(db, table, column))
        return;

    QSqlQuery check(db);
    check.prepare("SELECT COLUMN_TYPE, EXTRA "
                  "FROM information_schema.COLUMNS "
                  "WHERE TABLE_SCHEMA = DATABASE() "
                  "  AND TABLE_NAME  = :t "
                  "  AND COLUMN_NAME = :c");
    check.bindValue(":t", table);
    check.bindValue(":c", column);
    if (!check.exec() || !check.next())
        return;

    const QString colType = check.value(0).toString();
    const QString extra   = check.value(1).toString();
    if (extra.contains("auto_increment", Qt::CaseInsensitive))
        return;

    qInfo() << "[migrate] Añadiendo AUTO_INCREMENT a"
            << table + "." + column << "(tipo actual:" << colType << ")";

    QSqlQuery alter(db);
    const QString sql = QString(
                            "ALTER TABLE %1 MODIFY COLUMN %2 %3 "
                            "NOT NULL AUTO_INCREMENT PRIMARY KEY")
                            .arg(quoteIdent(db, table),
                                 quoteIdent(db, column),
                                 colType);
    if (!alter.exec(sql)) {
        qWarning() << "[migrate] ❌ No se pudo añadir AUTO_INCREMENT a"
                   << table + "." + column << ":"
                   << alter.lastError().text();
        qWarning() << "        SQL ejecutado:" << sql;
    } else {
        qInfo() << "[migrate] ✅ AUTO_INCREMENT añadido a"
                << table + "." + column;
    }
}

// ============================================================
// ensureSettingsTable
// ============================================================
static void ensureSettingsTable(QSqlDatabase &db,
                                QString *outLegacyAlarm    = nullptr,
                                QString *outLegacyTerminal = nullptr)
{
    if (!db.isOpen()) return;

    const bool exists   = tableExists(db, "settings");
    const bool hasKey   = exists && columnExists(db, "settings", "key");
    const bool hasValue = exists && columnExists(db, "settings", "value");
    const bool hasPk    = exists && hasKey && settingsKeyIsPrimaryKey(db);

    if (exists && hasKey && hasValue && hasPk)
        return;

    qWarning() << "[ensureSettingsTable] Estado detectado:"
               << "existe=" << exists
               << "hasKey=" << hasKey
               << "hasValue=" << hasValue
               << "hasPk=" << hasPk;

    QString legacyAlarm, legacyTerminal;
    if (exists && columnExists(db, "settings", "alarmFile")) {
        QSqlQuery q(db);
        if (q.exec("SELECT alarmFile, preferredTerminal "
                   "FROM settings LIMIT 1") && q.next()) {
            legacyAlarm    = q.value(0).toString();
            legacyTerminal = q.value(1).toString();
            qInfo() << "[ensureSettingsTable] Datos legacy capturados:"
                    << "alarmFile=" << legacyAlarm
                    << "preferredTerminal=" << legacyTerminal;
        }
    }

    bool alterOk = true;
    if (exists && !hasKey) {
        QSqlQuery alter(db);
        const QString sql = QString("ALTER TABLE %1 ADD COLUMN %2 VARCHAR(191)")
                                .arg(quoteIdent(db, "settings"),
                                     quoteIdent(db, "key"));
        if (!alter.exec(sql)) {
            qWarning() << "[ensureSettingsTable] ALTER 'key' falló:"
                       << alter.lastError().text();
            alterOk = false;
        } else {
            qInfo() << "[ensureSettingsTable] Columna 'key' añadida.";
        }
    }
    if (exists && !hasValue) {
        QSqlQuery alter(db);
        const QString sql = QString("ALTER TABLE %1 ADD COLUMN %2 TEXT")
                                .arg(quoteIdent(db, "settings"),
                                     quoteIdent(db, "value"));
        if (!alter.exec(sql)) {
            qWarning() << "[ensureSettingsTable] ALTER 'value' falló:"
                       << alter.lastError().text();
            alterOk = false;
        } else {
            qInfo() << "[ensureSettingsTable] Columna 'value' añadida.";
        }
    }

    const bool nowOk = alterOk
                       && columnExists(db, "settings", "key")
                       && columnExists(db, "settings", "value");

    if (nowOk) {
        if (!settingsKeyIsPrimaryKey(db)) {
            QSqlQuery alter(db);
            const QString sql = QString(
                                    "ALTER TABLE %1 ADD PRIMARY KEY (%2)")
                                    .arg(quoteIdent(db, "settings"),
                                         quoteIdent(db, "key"));
            if (!alter.exec(sql)) {
                qWarning() << "[ensureSettingsTable] ADD PRIMARY KEY falló:"
                           << alter.lastError().text()
                           << "— se continúa sin PK.";
            } else {
                qInfo() << "[ensureSettingsTable] PRIMARY KEY añadida a 'key'.";
            }
        }
        if (outLegacyAlarm)    *outLegacyAlarm    = legacyAlarm;
        if (outLegacyTerminal) *outLegacyTerminal = legacyTerminal;
        return;
    }

    qWarning() << "[ensureSettingsTable] Recreando tabla 'settings'...";

    QSqlQuery drop(db);
    if (!drop.exec("DROP TABLE IF EXISTS " + quoteIdent(db, "settings"))) {
        qCritical() << "[ensureSettingsTable] ❌ DROP TABLE falló:"
                    << drop.lastError().text();
        qCritical() << "    El usuario de BD no tiene permiso para modificar 'settings'.";
        return;
    }

    const QString createSql = QString(
                                  "CREATE TABLE %1 ("
                                  "  %2 VARCHAR(191) PRIMARY KEY,"
                                  "  %3 TEXT,"
                                  "  %4 VARCHAR(512)"
                                  ")").arg(quoteIdent(db, "settings"),
                                       quoteIdent(db, "key"),
                                       quoteIdent(db, "value"),
                                       quoteIdent(db, "description"));

    QSqlQuery create(db);
    if (!create.exec(createSql)) {
        qCritical() << "[ensureSettingsTable] ❌ CREATE TABLE falló:"
                    << create.lastError().text();
        qCritical() << "    SQL:" << createSql;
        return;
    }

    qInfo() << "[ensureSettingsTable] ✅ Tabla 'settings' recreada.";
    if (outLegacyAlarm)    *outLegacyAlarm    = legacyAlarm;
    if (outLegacyTerminal) *outLegacyTerminal = legacyTerminal;
}

// ============================================================
// Helpers multi-instancia
// ============================================================
namespace {

static bool acquireAdvisoryLock(QSqlDatabase &db, const QString &key, int timeoutSec)
{
    const QString driver = db.driverName();
    if (driver == QLatin1String("QSQLITE")) return true;

    QSqlQuery q(db);
    if (driver == QLatin1String("QMYSQL") || driver == QLatin1String("QMARIADB")) {
        q.prepare("SELECT GET_LOCK(:k, :t)");
        q.bindValue(":k", key);
        q.bindValue(":t", timeoutSec);
        return q.exec() && q.next() && q.value(0).toInt() == 1;
    }
    if (driver == QLatin1String("QPSQL")) {
        q.prepare("SELECT pg_try_advisory_lock(hashtext(:k))");
        q.bindValue(":k", key);
        QElapsedTimer t; t.start();
        while (t.elapsed() < timeoutSec * 1000) {
            if (q.exec() && q.next() && q.value(0).toBool())
                return true;
            QThread::msleep(100);
        }
        return false;
    }
    return true;
}

static void releaseAdvisoryLock(QSqlDatabase &db, const QString &key)
{
    const QString driver = db.driverName();
    QSqlQuery q(db);
    if (driver == QLatin1String("QMYSQL") || driver == QLatin1String("QMARIADB")) {
        q.prepare("SELECT RELEASE_LOCK(:k)");
        q.bindValue(":k", key);
        q.exec();
    } else if (driver == QLatin1String("QPSQL")) {
        q.prepare("SELECT pg_advisory_unlock(hashtext(:k))");
        q.bindValue(":k", key);
        q.exec();
    }
}

static void dedupeSingletonRow(QSqlDatabase &db,
                               const QString &table,
                               const QString &whereClause)
{
    QSqlQuery cnt(db);
    if (!cnt.exec(QString("SELECT COUNT(*) FROM %1 WHERE %2").arg(table, whereClause)))
        return;
    if (!cnt.next()) return;
    const int count = cnt.value(0).toInt();
    if (count <= 1) return;

    const int excess = count - 1;
    qWarning() << "[dedupe] Eliminando" << excess << "fila(s) duplicada(s) de"
               << table << "WHERE" << whereClause;

    const QString driver = db.driverName();
    QSqlQuery del(db);
    if (driver == QLatin1String("QSQLITE")) {
        del.exec(QString("DELETE FROM %1 WHERE rowid IN "
                         "(SELECT rowid FROM %1 WHERE %2 LIMIT %3)")
                     .arg(table, whereClause).arg(excess));
    } else if (driver == QLatin1String("QMYSQL") || driver == QLatin1String("QMARIADB")) {
        del.exec(QString("DELETE FROM %1 WHERE %2 LIMIT %3")
                     .arg(table, whereClause).arg(excess));
    } else if (driver == QLatin1String("QPSQL")) {
        del.exec(QString("DELETE FROM %1 WHERE ctid IN "
                         "(SELECT ctid FROM %1 WHERE %2 LIMIT %3)")
                     .arg(table, whereClause).arg(excess));
    }
}

static bool seedAdminIfMissing(QSqlDatabase &db)
{
    QSqlQuery check(db);
    check.prepare("SELECT 1 FROM users WHERE user = 'admin'");
    if (!check.exec() || check.next()) return true;

    const QByteArray adminHash =
        QCryptographicHash::hash(QByteArrayLiteral("admin"), QCryptographicHash::Sha256);
    QSqlQuery ins(db);
    ins.prepare("INSERT INTO users (user, password, privilege, fullName) "
                "VALUES ('admin', :p, 3, 'Administrador')");
    ins.bindValue(":p", adminHash);
    if (!ins.exec()) {
        qWarning() << "[seed] admin:" << ins.lastError().text();
        return false;
    }
    qInfo() << "[seed] Usuario 'admin' creado.";
    return true;
}

static bool seedTimerIfMissing(QSqlDatabase &db,
                               const QString &timerName,
                               int defaultValue)
{
    QSqlQuery check(db);
    check.prepare("SELECT 1 FROM timers WHERE timerName = :n");
    check.bindValue(":n", timerName);
    if (!check.exec() || check.next()) return true;

    QSqlQuery ins(db);
    ins.prepare("INSERT INTO timers (timerName, value) VALUES (:n, :v)");
    ins.bindValue(":n", timerName);
    ins.bindValue(":v", defaultValue);
    if (!ins.exec()) {
        qWarning() << "[seed] timer" << timerName << ":" << ins.lastError().text();
        return false;
    }
    qInfo() << "[seed] Timer" << timerName << "creado.";
    return true;
}

static void migrateAlarmIntervalToAlarmTimer(QSqlDatabase &db)
{
    QSqlQuery checkOld(db);
    checkOld.prepare("SELECT 1 FROM timers WHERE timerName = 'alarmInterval'");
    const bool hasOld = checkOld.exec() && checkOld.next();
    if (!hasOld) return;

    QSqlQuery checkNew(db);
    checkNew.prepare("SELECT 1 FROM timers WHERE timerName = 'alarmTimer'");
    const bool hasNew = checkNew.exec() && checkNew.next();

    if (hasOld && hasNew) {
        QSqlQuery del(db);
        del.prepare("DELETE FROM timers WHERE timerName = 'alarmInterval'");
        if (del.exec())
            qInfo() << "[migrate] Eliminado 'alarmInterval' duplicado.";
        else
            qWarning() << "[migrate] No se pudo eliminar 'alarmInterval':"
                       << del.lastError().text();
    } else if (hasOld && !hasNew) {
        QSqlQuery upd(db);
        upd.prepare("UPDATE timers SET timerName = 'alarmTimer' "
                    "WHERE timerName = 'alarmInterval'");
        if (upd.exec())
            qInfo() << "[migrate] Renombrado 'alarmInterval' -> 'alarmTimer'.";
        else
            qWarning() << "[migrate] No se pudo renombrar 'alarmInterval':"
                       << upd.lastError().text();
    }
}

static void seedLeaderRow(QSqlDatabase &db)
{
    const QString driver = db.driverName();
    QSqlQuery seed(db);
    if (driver == QLatin1String("QSQLITE")) {
        seed.exec("INSERT OR IGNORE INTO pingtool_leader "
                  "(id, leader_uuid, last_heartbeat, heartbeat_count) "
                  "VALUES (1, NULL, NULL, 0)");
    } else if (driver == QLatin1String("QMYSQL") || driver == QLatin1String("QMARIADB")) {
        seed.exec("INSERT IGNORE INTO pingtool_leader "
                  "(id, leader_uuid, last_heartbeat, heartbeat_count) "
                  "VALUES (1, NULL, NULL, 0)");
    } else if (driver == QLatin1String("QPSQL")) {
        seed.exec("INSERT INTO pingtool_leader "
                  "(id, leader_uuid, last_heartbeat, heartbeat_count) "
                  "VALUES (1, NULL, NULL, 0) "
                  "ON CONFLICT (id) DO NOTHING");
    }
}

static void backfillAdminFullName(QSqlDatabase &db)
{
    QSqlQuery q(db);
    q.prepare("UPDATE users SET fullName = 'Administrador' "
              "WHERE user = 'admin' AND (fullName IS NULL OR fullName = '')");
    if (!q.exec())
        qWarning() << "[backfill] admin.fullName:" << q.lastError().text();
}

static void seedSettingsDefaults(QSqlDatabase &db,
                                 const QString &legacyAlarmFile = {},
                                 const QString &legacyPreferredTerminal = {})
{
    const QString driver  = db.driverName();
    const QString kKey    = quoteIdent(db, "key");
    const QString kValue  = quoteIdent(db, "value");
    const QString kDesc   = quoteIdent(db, "description");

    QString sql;
    if (driver == QLatin1String("QSQLITE")) {
        sql = QString("INSERT OR IGNORE INTO settings (%1, %2, %3) "
                      "VALUES (:k, :v, :d)").arg(kKey, kValue, kDesc);
    } else if (driver == QLatin1String("QMYSQL") || driver == QLatin1String("QMARIADB")) {
        sql = QString("INSERT IGNORE INTO settings (%1, %2, %3) "
                      "VALUES (:k, :v, :d)").arg(kKey, kValue, kDesc);
    } else if (driver == QLatin1String("QPSQL")) {
        sql = QString("INSERT INTO settings (%1, %2, %3) "
                      "VALUES (:k, :v, :d) ON CONFLICT (%1) DO NOTHING")
                  .arg(kKey, kValue, kDesc);
    } else {
        return;
    }

    auto seed = [&](const QString &key, const QString &value, const QString &desc) {
        QSqlQuery q(db);
        q.prepare(sql);
        q.bindValue(":k", key);
        q.bindValue(":v", value);
        q.bindValue(":d", desc);
        if (!q.exec())
            qWarning() << "[seedSettings]" << key << ":" << q.lastError().text();
    };

    seed(QStringLiteral("alarmFile"),
         legacyAlarmFile.isEmpty() ? QStringLiteral("alarm.mp3")
                                   : legacyAlarmFile,
         QStringLiteral("Ruta al archivo de audio para la alarma sonora de dispositivos offline"));
    seed(QStringLiteral("preferredTerminal"),
         legacyPreferredTerminal.isEmpty() ? QStringLiteral("MobaXterm")
                                           : legacyPreferredTerminal,
         QStringLiteral("Terminal preferida para conexiones remotas (solo Windows): MobaXterm | HyperTerminal"));
    seed(QStringLiteral("themeMode"), QStringLiteral("system"),
         QStringLiteral("Modo de tema de la interfaz: light (claro), dark (oscuro), system (sistema)"));
    seed(QStringLiteral("monitorThreads"), QStringLiteral("0"),
         QStringLiteral("Hilos dedicados para el monitoreo continuo (0 = auto según núcleos lógicos x2)"));
    seed(QStringLiteral("scanThreads"), QStringLiteral("0"),
         QStringLiteral("Hilos dedicados para el escaneo de red (0 = auto según núcleos lógicos x4)"));
    seed(QStringLiteral("monitorCount"), QStringLiteral("0"),
         QStringLiteral("Contador global de ciclos de monitoreo completados (persistente en BD)"));

    // ============================================================
    // Seeds de la pestaña "Respaldo"
    // ============================================================
    seed(QStringLiteral("backupEnabled"),      QStringLiteral("0"),
         QStringLiteral("Habilitar backup automático de la BD: 0|1"));
    seed(QStringLiteral("backupFrequency"),    QStringLiteral("disabled"),
         QStringLiteral("Frecuencia del backup automático: daily|weekly|monthly|disabled"));
    seed(QStringLiteral("backupHour"),         QStringLiteral("2"),
         QStringLiteral("Hora (0-23) de ejecución del backup automático"));
    seed(QStringLiteral("backupDayOfWeek"),    QStringLiteral("0"),
         QStringLiteral("Día de la semana del backup (0=Lunes..6=Domingo)"));
    seed(QStringLiteral("backupDayOfMonth"),   QStringLiteral("1"),
         QStringLiteral("Día del mes del backup (1-28)"));
    seed(QStringLiteral("backupDir"),          QStringLiteral(""),
         QStringLiteral("Directorio de respaldos (vacío = AppLocalData/backups)"));
    seed(QStringLiteral("backupMaxKeep"),      QStringLiteral("10"),
         QStringLiteral("Número máximo de copias de respaldo a conservar"));
    seed(QStringLiteral("backupCompressZip"),  QStringLiteral("1"),
         QStringLiteral("Comprimir los respaldos en ZIP: 0|1"));
    seed(QStringLiteral("backupLastRun"),      QStringLiteral(""),
         QStringLiteral("Fecha/hora del último backup ejecutado (ISO 8601)"));

    // ============================================================
    // [NEW] Rutas manuales de las herramientas de volcado
    // ============================================================
    seed(QStringLiteral("mysqldumpPath"),      QStringLiteral(""),
         QStringLiteral("Ruta manual a mysqldump.exe (vacío = autodetectar). "
                        "Windows ej: C:\\Program Files\\MySQL\\MySQL Server 8.0\\bin\\mysqldump.exe"));
    seed(QStringLiteral("pgdumpPath"),         QStringLiteral(""),
         QStringLiteral("Ruta manual a pg_dump.exe (vacío = autodetectar). "
                        "Windows ej: C:\\Program Files\\PostgreSQL\\16\\bin\\pg_dump.exe"));
}

} // namespace

// ============================================================
// ensureDatabaseSchema
// ============================================================
void DatabaseHelper::ensureDatabaseSchema(QSqlDatabase &db)
{
    if (!db.isOpen() && !db.open()) {
        qWarning() << "[ensureDatabaseSchema] No se pudo abrir la BD.";
        return;
    }

    static QMutex s_mutex;
    QMutexLocker locker(&s_mutex);

    const QString driver  = db.driverName();
    const QString lockKey = QStringLiteral("pingtool_schema_v1");

    if (!acquireAdvisoryLock(db, lockKey, 10)) {
        qWarning() << "[ensureDatabaseSchema] Otra instancia está migrando. Se omite.";
        return;
    }

    QString autoPk = QStringLiteral("INTEGER PRIMARY KEY");
    if (driver == QLatin1String("QSQLITE"))
        autoPk = QStringLiteral("INTEGER PRIMARY KEY AUTOINCREMENT");
    else if (driver == QLatin1String("QMYSQL") || driver == QLatin1String("QMARIADB"))
        autoPk = QStringLiteral("INTEGER PRIMARY KEY AUTO_INCREMENT");
    else if (driver == QLatin1String("QPSQL"))
        autoPk = QStringLiteral("SERIAL PRIMARY KEY");

    QString blobType = QStringLiteral("BLOB");
    if (driver == QLatin1String("QMYSQL") || driver == QLatin1String("QMARIADB"))
        blobType = QStringLiteral("VARBINARY(255)");
    else if (driver == QLatin1String("QPSQL"))
        blobType = QStringLiteral("BYTEA");

    QSqlQuery q(db);

    q.exec(QString(
               "CREATE TABLE IF NOT EXISTS users ("
               "  user      VARCHAR(191) PRIMARY KEY,"
               "  password  %1,"
               "  privilege INTEGER NOT NULL DEFAULT 1,"
               "  fullName  VARCHAR(255)"
               ")").arg(blobType));

    {
        const QString sql = QString(
                                "CREATE TABLE IF NOT EXISTS equipos ("
                                "  id            %1,"
                                "  online        VARCHAR(255),"
                                "  totalonline   VARCHAR(255),"
                                "  offline       VARCHAR(255),"
                                "  totaloffline  VARCHAR(255),"
                                "  ip            VARCHAR(64) NOT NULL UNIQUE,"
                                "  descripcion   VARCHAR(255),"
                                "  estado        VARCHAR(255),"
                                "  administrado  VARCHAR(255),"
                                "  alarm         VARCHAR(255)"
                                ")").arg(autoPk);
        QSqlQuery eq(db);
        if (!eq.exec(sql))
            qWarning() << "[ensureDatabaseSchema] No se pudo crear 'equipos':"
                       << eq.lastError().text();
        else
            qInfo() << "[ensureDatabaseSchema] Tabla 'equipos' OK.";
    }

    addColumnIfMissing(db, "equipos", "parentId", "INTEGER");
    addColumnIfMissing(db, "equipos", "mapX", "INTEGER");
    addColumnIfMissing(db, "equipos", "mapY", "INTEGER");
    addColumnIfMissing(db, "equipos", "mapIcon", "VARCHAR(512)");

    addColumnIfMissing(db, "equipos", "totalonline",  "VARCHAR(255)");
    addColumnIfMissing(db, "equipos", "totaloffline", "VARCHAR(255)");
    addColumnIfMissing(db, "equipos", "online",       "VARCHAR(255)");
    addColumnIfMissing(db, "equipos", "offline",      "VARCHAR(255)");
    addColumnIfMissing(db, "equipos", "estado",       "VARCHAR(255)");
    addColumnIfMissing(db, "equipos", "administrado", "VARCHAR(255)");
    addColumnIfMissing(db, "equipos", "alarm",        "VARCHAR(255)");

    q.exec(QString(
               "CREATE TABLE IF NOT EXISTS historial ("
               "  id           %1,"
               "  fecha        VARCHAR(64),"
               "  ip           VARCHAR(64),"
               "  descripcion  VARCHAR(255),"
               "  estado       VARCHAR(255),"
               "  tiempo_on    VARCHAR(64),"
               "  tiempo_off   VARCHAR(64)"
               ")").arg(autoPk));

    q.exec("CREATE TABLE IF NOT EXISTS timers ("
           "  timerName VARCHAR(191) PRIMARY KEY,"
           "  value     INTEGER"
           ")");

    {
        const QString sql = QString(
                                "CREATE TABLE IF NOT EXISTS settings ("
                                "  %1 VARCHAR(191) PRIMARY KEY,"
                                "  %2 TEXT,"
                                "  %3 VARCHAR(512)"
                                ")").arg(quoteIdent(db, "key"),
                                     quoteIdent(db, "value"),
                                     quoteIdent(db, "description"));
        QSqlQuery sq(db);
        if (!sq.exec(sql))
            qWarning() << "[ensureDatabaseSchema] No se pudo crear 'settings':"
                       << sq.lastError().text();
        else
            qInfo() << "[ensureDatabaseSchema] Tabla 'settings' OK.";
    }

    QString legacyAlarm, legacyTerminal;
    ensureSettingsTable(db, &legacyAlarm, &legacyTerminal);
    seedSettingsDefaults(db, legacyAlarm, legacyTerminal);

    q.exec("CREATE TABLE IF NOT EXISTS pingtool_leader ("
           "  id              INTEGER NOT NULL,"
           "  leader_uuid     VARCHAR(64),"
           "  last_heartbeat  TIMESTAMP NULL,"
           "  heartbeat_count INTEGER NOT NULL DEFAULT 0,"
           "  PRIMARY KEY (id)"
           ")");
    seedLeaderRow(db);

    addColumnIfMissing(db, "pingtool_leader", "leader_kind", "VARCHAR(16)");
    addColumnIfMissing(db, "pingtool_leader", "leader_name", "VARCHAR(255)");
    addColumnIfMissing(db, "users", "fullName", "VARCHAR(255)");

    ensureAutoIncrement(db, "equipos",   "id");
    ensureAutoIncrement(db, "historial", "id");

    dedupeSingletonRow(db, "users",           "user = 'admin'");
    dedupeSingletonRow(db, "timers",          "timerName = 'restartTimer'");
    dedupeSingletonRow(db, "pingtool_leader", "id = 1");

    seedAdminIfMissing(db);
    migrateAlarmIntervalToAlarmTimer(db);
    dedupeSingletonRow(db, "timers", "timerName = 'alarmTimer'");

    seedTimerIfMissing(db, QStringLiteral("restartTimer"),    60);
    seedTimerIfMissing(db, QStringLiteral("alarmTimer"),      30);
    seedTimerIfMissing(db, QStringLiteral("mapRefreshTimer"), 30);

    backfillAdminFullName(db);

    releaseAdvisoryLock(db, lockKey);
}

// ============================================================
// repairSettingsTable
// ============================================================
bool DatabaseHelper::repairSettingsTable(QSqlDatabase &db, QString *errorOut)
{
    if (!db.isOpen()) {
        if (errorOut) *errorOut = "La base de datos no está abierta.";
        return false;
    }

    QString legacyAlarm, legacyTerminal;
    ensureSettingsTable(db, &legacyAlarm, &legacyTerminal);

    const bool ok = tableExists(db, "settings")
                    && columnExists(db, "settings", "key")
                    && columnExists(db, "settings", "value");
    if (!ok && errorOut) {
        *errorOut = "La reparación de 'settings' no pudo completarse. "
                    "Revise los logs con prefijo [ensureSettingsTable].";
    }
    if (ok)
        seedSettingsDefaults(db, legacyAlarm, legacyTerminal);
    return ok;
}

// ============================================================
// getSetting
// ============================================================
QString DatabaseHelper::getSetting(QSqlDatabase &db, const QString &key,
                                   const QString &defaultValue)
{
    if (!db.isOpen()) return defaultValue;

    QSqlQuery q(db);
    q.prepare(QString("SELECT %1 FROM settings WHERE %2 = :k")
                  .arg(quoteIdent(db, "value"),
                       quoteIdent(db, "key")));
    q.bindValue(":k", key);
    if (!q.exec() || !q.next())
        return defaultValue;

    const QVariant v = q.value(0);
    return v.isNull() ? defaultValue : v.toString();
}

// ============================================================
// setSetting — UPSERT NATIVO por motor
// ============================================================
bool DatabaseHelper::setSetting(QSqlDatabase &db, const QString &key,
                                const QString &value,
                                QString *errorOut)
{
    if (errorOut) errorOut->clear();

    if (!db.isOpen()) {
        const QString msg = "La base de datos no está abierta.";
        qWarning() << "[setSetting]" << msg << "(" << key << ")";
        if (errorOut) *errorOut = msg;
        return false;
    }

    const QString driver = db.driverName();
    const QString kKey   = quoteIdent(db, "key");
    const QString kValue = quoteIdent(db, "value");

    QSqlQuery q(db);
    bool prepared = false;

    if (driver == QLatin1String("QMYSQL") || driver == QLatin1String("QMARIADB")) {
        prepared = q.prepare(
            QString("INSERT INTO settings (%1, %2) VALUES (:k, :v) "
                    "ON DUPLICATE KEY UPDATE %2 = VALUES(%2)")
                .arg(kKey, kValue));
    } else if (driver == QLatin1String("QSQLITE")) {
        prepared = q.prepare(
            QString("INSERT INTO settings (%1, %2) VALUES (:k, :v) "
                    "ON CONFLICT(%1) DO UPDATE SET %2 = excluded.%2")
                .arg(kKey, kValue));
    } else if (driver == QLatin1String("QPSQL")) {
        prepared = q.prepare(
            QString("INSERT INTO settings (%1, %2) VALUES (:k, :v) "
                    "ON CONFLICT (%1) DO UPDATE SET %2 = EXCLUDED.%2")
                .arg(kKey, kValue));
    } else {
        QSqlQuery check(db);
        check.prepare(QString("SELECT 1 FROM settings WHERE %1 = :k").arg(kKey));
        check.bindValue(":k", key);
        if (!check.exec()) {
            const QString err = check.lastError().text();
            qWarning() << "[setSetting] SELECT falló para" << key << ":" << err;
            if (errorOut) *errorOut = err;
            return false;
        }
        const bool exists = check.next();

        if (exists) {
            QSqlQuery upd(db);
            upd.prepare(QString("UPDATE settings SET %1 = :v WHERE %2 = :k")
                            .arg(kValue, kKey));
            upd.bindValue(":v", value);
            upd.bindValue(":k", key);
            if (!upd.exec()) {
                const QString err = upd.lastError().text();
                qWarning() << "[setSetting] UPDATE falló para" << key << ":" << err;
                if (errorOut) *errorOut = err;
                return false;
            }
        } else {
            QSqlQuery ins(db);
            ins.prepare(QString("INSERT INTO settings (%1, %2) VALUES (:k, :v)")
                            .arg(kKey, kValue));
            ins.bindValue(":k", key);
            ins.bindValue(":v", value);
            if (!ins.exec()) {
                const QString err = ins.lastError().text();
                qWarning() << "[setSetting] INSERT falló para" << key << ":" << err;
                if (errorOut) *errorOut = err;
                return false;
            }
        }
        return true;
    }

    if (!prepared) {
        const QString err = q.lastError().text();
        qWarning() << "[setSetting] prepare falló para" << key << ":" << err
                   << "· driver:" << driver;
        if (errorOut) *errorOut = err;
        return false;
    }

    q.bindValue(":k", key);
    q.bindValue(":v", value);
    if (!q.exec()) {
        const QString err = q.lastError().text();
        qWarning() << "[setSetting] UPSERT falló para" << key << ":" << err;
        if (errorOut) *errorOut = err;
        return false;
    }

    return true;
}

// ============================================================
// getMonitorCount / incrementMonitorCount / resetMonitorCount
// ============================================================
int DatabaseHelper::getMonitorCount(QSqlDatabase &db)
{
    const QString s = getSetting(db, QStringLiteral("monitorCount"),
                                 QStringLiteral("0"));
    bool ok = false;
    const int v = s.toInt(&ok);
    return (ok && v >= 0) ? v : 0;
}

bool DatabaseHelper::incrementMonitorCount(QSqlDatabase &db, QString *errorOut)
{
    if (errorOut) errorOut->clear();

    if (!db.isOpen()) {
        const QString msg = "La base de datos no está abierta.";
        qWarning() << "[incrementMonitorCount]" << msg;
        if (errorOut) *errorOut = msg;
        return false;
    }

    const QString driver = db.driverName();
    const QString kKey   = quoteIdent(db, "key");
    const QString kValue = quoteIdent(db, "value");

    QSqlQuery q(db);
    bool prepared = false;

    if (driver == QLatin1String("QMYSQL") || driver == QLatin1String("QMARIADB")) {
        prepared = q.prepare(
            QString("INSERT INTO settings (%1, %2) VALUES ('monitorCount', '1') "
                    "ON DUPLICATE KEY UPDATE %2 = "
                    "    CAST(CAST(%2 AS UNSIGNED) + 1 AS CHAR)")
                .arg(kKey, kValue));
    } else if (driver == QLatin1String("QSQLITE")) {
        prepared = q.prepare(
            QString("INSERT INTO settings (%1, %2) VALUES ('monitorCount', '1') "
                    "ON CONFLICT(%1) DO UPDATE SET %2 = "
                    "    CAST(CAST(%2 AS INTEGER) + 1 AS TEXT)")
                .arg(kKey, kValue));
    } else if (driver == QLatin1String("QPSQL")) {
        prepared = q.prepare(
            QString("INSERT INTO settings (%1, %2) VALUES ('monitorCount', '1') "
                    "ON CONFLICT (%1) DO UPDATE SET %2 = "
                    "    ((CAST(settings.%2 AS INTEGER) + 1)::text)")
                .arg(kKey, kValue));
    } else {
        const int current = getMonitorCount(db);
        return setSetting(db, QStringLiteral("monitorCount"),
                          QString::number(current + 1), errorOut);
    }

    if (!prepared) {
        const QString err = q.lastError().text();
        qWarning() << "[incrementMonitorCount] prepare falló:" << err
                   << "· driver:" << driver;
        if (errorOut) *errorOut = err;
        return false;
    }
    if (!q.exec()) {
        const QString err = q.lastError().text();
        qWarning() << "[incrementMonitorCount] exec falló:" << err;
        if (errorOut) *errorOut = err;
        return false;
    }
    return true;
}

bool DatabaseHelper::resetMonitorCount(QSqlDatabase &db, QString *errorOut)
{
    return setSetting(db, QStringLiteral("monitorCount"),
                      QStringLiteral("0"), errorOut);
}

// ============================================================
// resetDatabase
// ============================================================
bool DatabaseHelper::resetDatabase(QSqlDatabase &db,
                                   const QString &keepUser,
                                   QString *errorOut)
{
    if (errorOut) errorOut->clear();

    if (!db.isOpen()) {
        const QString msg = "La base de datos no está abierta.";
        if (errorOut) *errorOut = msg;
        return false;
    }

    if (!db.transaction()) {
        const QString msg = "No se pudo iniciar la transacción: "
                            + db.lastError().text();
        if (errorOut) *errorOut = msg;
        return false;
    }

    auto fail = [&](const QString &msg) {
        db.rollback();
        if (errorOut) *errorOut = msg;
        qWarning() << "[resetDatabase]" << msg;
        return false;
    };

    // ---- 1. Preservar usuario actual (password como hash) ----
    QByteArray keepPwd;
    int        keepPriv     = 3;
    QString    keepFullName;
    bool       haveUser     = false;

    if (!keepUser.isEmpty()) {
        QSqlQuery q(db);
        q.prepare("SELECT password, privilege, fullName "
                  "FROM users WHERE user = :u");
        q.bindValue(":u", keepUser);
        if (q.exec() && q.next()) {
            keepPwd      = q.value(0).toByteArray();
            keepPriv     = q.value(1).toInt();
            keepFullName = q.value(2).toString();
            haveUser     = true;
        }
    }

    // ---- 2. DELETE historial ----
    {
        QSqlQuery q(db);
        if (!q.exec("DELETE FROM historial"))
            return fail("DELETE historial: " + q.lastError().text());
    }

    // ---- 3. Reset equipos (preservar id, ip, descripcion, administrado) ----
    {
        static const char *kColumnsToReset[] = {
            "online", "totalonline", "offline", "totaloffline",
            "estado", "alarm",
            "parentId", "mapX", "mapY", "mapIcon"
        };

        QStringList setClauses;
        for (const char *col : kColumnsToReset) {
            if (columnExists(db, "equipos", QString::fromLatin1(col)))
                setClauses << QStringLiteral("%1 = NULL").arg(col);
        }

        if (!setClauses.isEmpty()) {
            QSqlQuery q(db);
            const QString sql = QStringLiteral("UPDATE equipos SET ")
                                + setClauses.join(QStringLiteral(", "));
            if (!q.exec(sql))
                return fail("UPDATE equipos: " + q.lastError().text());
        } else {
            qWarning() << "[resetDatabase] Ninguna columna reseteable existe "
                          "en 'equipos'; se omite el UPDATE.";
        }
    }

    // ---- 4. DELETE usuarios, restaurar el actual, reseed admin ----
    {
        QSqlQuery q(db);
        if (!q.exec("DELETE FROM users"))
            return fail("DELETE users: " + q.lastError().text());
    }
    if (haveUser) {
        QSqlQuery q(db);
        q.prepare("INSERT INTO users (user, password, privilege, fullName) "
                  "VALUES (:u, :p, :pr, :fn)");
        q.bindValue(":u",  keepUser);
        q.bindValue(":p",  keepPwd);
        q.bindValue(":pr", keepPriv);
        q.bindValue(":fn", keepFullName);
        if (!q.exec())
            return fail("Restaurar usuario actual: " + q.lastError().text());
    }
    if (!seedAdminIfMissing(db))
        return fail("No se pudo sembrar 'admin' tras la renovación.");

    // ---- 5. Reset settings a valores de fábrica (con UPSERT nativo) ----
    {
        struct Def { const char *key; const char *value; };
        const Def defaults[] = {
            { "alarmFile",         "alarm.mp3"  },
            { "preferredTerminal", "MobaXterm"  },
            { "themeMode",         "system"     },
            { "monitorThreads",    "0"          },
            { "scanThreads",       "0"          },
            { "monitorCount",      "0"          },
            { "backupEnabled",     "0"          },
            { "backupFrequency",   "disabled"   },
            { "backupHour",        "2"          },
            { "backupDayOfWeek",   "0"          },
            { "backupDayOfMonth",  "1"          },
            { "backupDir",         ""           },
            { "backupMaxKeep",     "10"         },
            { "backupCompressZip", "1"          },
            { "backupLastRun",     ""           },
            { "mysqldumpPath",     ""           },  // [NEW]
            { "pgdumpPath",        ""           },  // [NEW]
        };
        for (const auto &d : defaults) {
            QString err;
            if (!setSetting(db,
                            QString::fromUtf8(d.key),
                            QString::fromUtf8(d.value),
                            &err)) {
                return fail(QString("UPSERT setting '%1': %2")
                                .arg(QString::fromUtf8(d.key), err));
            }
        }
    }

    // ---- 6. Reset timers a valores de fábrica ----
    {
        struct TimerDef { const char *name; int value; };
        const TimerDef timerDefaults[] = {
                                          { "restartTimer",    60 },
                                          { "alarmTimer",      30 },
                                          { "mapRefreshTimer", 30 },
                                          };

        for (const auto &td : timerDefaults) {
            const QString name = QString::fromUtf8(td.name);

            QSqlQuery chk(db);
            chk.prepare("SELECT 1 FROM timers WHERE timerName = :n");
            chk.bindValue(":n", name);
            if (!chk.exec())
                return fail(QString("SELECT timer '%1': %2")
                                .arg(name, chk.lastError().text()));

            const bool exists = chk.next();

            QSqlQuery q(db);
            if (exists) {
                q.prepare("UPDATE timers SET value = :v WHERE timerName = :n");
            } else {
                q.prepare("INSERT INTO timers (timerName, value) "
                          "VALUES (:n, :v)");
            }
            q.bindValue(":v", td.value);
            q.bindValue(":n", name);
            if (!q.exec())
                return fail(QString("%1 timer '%2': %3")
                                .arg(exists ? "UPDATE" : "INSERT",
                                     name, q.lastError().text()));
        }
    }

    // ---- 7. Reset líder (tolerante a columnas ausentes) ----
    {
        static const char *kLeaderCols[] = {
            "leader_uuid", "last_heartbeat",
            "leader_kind", "leader_name",
            "heartbeat_count"
        };

        QStringList setClauses;
        for (const char *col : kLeaderCols) {
            const QString c = QString::fromLatin1(col);
            if (columnExists(db, "pingtool_leader", c)) {
                if (c == QLatin1String("heartbeat_count"))
                    setClauses << QStringLiteral("%1 = 0").arg(c);
                else
                    setClauses << QStringLiteral("%1 = NULL").arg(c);
            }
        }

        if (!setClauses.isEmpty()) {
            QSqlQuery q(db);
            const QString sql = QStringLiteral("UPDATE pingtool_leader SET ")
                                + setClauses.join(QStringLiteral(", "))
                                + QStringLiteral(" WHERE id = 1");
            if (!q.exec(sql))
                return fail("UPDATE pingtool_leader: " + q.lastError().text());
        }
    }

    if (!db.commit()) {
        const QString msg = "commit: " + db.lastError().text();
        db.rollback();
        if (errorOut) *errorOut = msg;
        return false;
    }

    qInfo() << "[resetDatabase] ✅ Base de datos renovada. Preservados:"
            << "equipos(id,ip,descripcion,administrado) y usuario"
            << (keepUser.isEmpty() ? QStringLiteral("(ninguno)")
                                   : keepUser);
    return true;
}

// ============================================================
// getAllSettings
// ============================================================
QVector<DatabaseHelper::SettingEntry> DatabaseHelper::getAllSettings(QSqlDatabase &db)
{
    QVector<SettingEntry> out;
    if (!db.isOpen()) return out;

    const QString sql = QString("SELECT %1, %2, %3 FROM settings ORDER BY %1")
                            .arg(quoteIdent(db, "key"),
                                 quoteIdent(db, "value"),
                                 quoteIdent(db, "description"));

    QSqlQuery q(db);
    if (!q.exec(sql))
        return out;

    while (q.next()) {
        SettingEntry e;
        e.key         = q.value(0).toString();
        e.value       = q.value(1).toString();
        e.description = q.value(2).toString();
        out.append(e);
    }
    return out;
}

// ============================================================
// Constructor
// ============================================================
DatabaseHelper::DatabaseHelper() {
    static std::atomic<quint64> s_counter{0};
    const quint64 id = s_counter.fetch_add(1, std::memory_order_relaxed);
    m_connectionName = QString("my_connection_%1_%2")
                           .arg(reinterpret_cast<quintptr>(QThread::currentThreadId()))
                           .arg(id);

    if (QSqlDatabase::contains(m_connectionName))
        return;

    const DbConfig cfg = DbConfig::load();

    if (cfg.mode == DbConfig::LocalSqlite) {
        db = QSqlDatabase::addDatabase("QSQLITE", m_connectionName);
        const QString sqlitePath = DbConfig::defaultSqlitePath();
        qInfo() << "[DatabaseHelper] SQLite en:" << sqlitePath;
        QDir().mkpath(QFileInfo(sqlitePath).absolutePath());
        db.setDatabaseName(sqlitePath);
    } else {
        db = QSqlDatabase::addDatabase(cfg.driver, m_connectionName);
        db.setHostName(cfg.host);
        db.setPort(cfg.port);
        db.setDatabaseName(cfg.dbName);
        db.setUserName(cfg.user);
        db.setPassword(cfg.password);
    }

    if (!db.open()) {
        qCritical() << "Error al conectar con la base de datos:"
                    << db.lastError().text()
                    << "\n  Destino:" << cfg.description()
                    << "\n  Sugerencia: abra PingTool → Configuración → "
                       "General y revise la sección 'Base de datos'.";
        return;
    }

    qWarning() << "Conexión a DB establecida:" << m_connectionName
               << "->" << cfg.description();

    ensureDatabaseSchema(db);
}

// ============================================================
// Destructor
// ============================================================
DatabaseHelper::~DatabaseHelper() {
    if (db.isOpen()) db.close();
    db = QSqlDatabase();
    if (!m_connectionName.isEmpty())
        QSqlDatabase::removeDatabase(m_connectionName);
}

// ============================================================
// ensureConnected — reconecta si es necesario
// ============================================================
bool DatabaseHelper::ensureConnected()
{
    if (!db.isValid()) return false;

    {
        QSqlQuery probe(db);
        if (probe.exec("SELECT 1") && probe.next())
            return true;
    }

    qWarning() << "[DatabaseHelper] Conexión perdida, reconectando...";
    db.close();
    if (!db.open()) {
        qWarning() << "[DatabaseHelper] Reconexión falló:"
                   << db.lastError().text();
        return false;
    }

    ensureDatabaseSchema(db);

    qInfo() << "[DatabaseHelper] ✅ Reconexión exitosa.";
    return true;
}

// ============================================================
// validateUser
// ============================================================
bool DatabaseHelper::validateUser(const QString &username, const QByteArray &passwordHash) {
    QSqlQuery query(db);
    query.prepare("SELECT password FROM users WHERE user = :username");
    query.bindValue(":username", username);
    if (query.exec() && query.next()) {
        QByteArray storedPasswordHash = query.value(0).toByteArray();
        return storedPasswordHash == passwordHash;
    }
    qWarning() << "Error en la consulta o usuario no encontrado:"
               << query.lastError().text();
    return false;
}

// ============================================================
// getFullName
// ============================================================
QString DatabaseHelper::getFullName(const QString &username)
{
    if (!db.isOpen() && !db.open()) return QString();
    QSqlQuery q(db);
    q.prepare("SELECT fullName FROM users WHERE user = :u");
    q.bindValue(":u", username);
    if (!q.exec() || !q.next()) return QString();
    return q.value(0).toString().trimmed();
}

// ============================================================
// getAdministeredIPs
// ============================================================
bool DatabaseHelper::getAdministeredIPs(QVector<QString> &ipList) {
    QSqlQuery query(db);
    query.prepare("SELECT ip FROM equipos WHERE administrado = 'Dispositivo administrado'");
    if (!query.exec()) {
        qWarning() << "Error al obtener las IPs administradas:"
                   << query.lastError().text();
        return false;
    }
    while (query.next())
        ipList.append(query.value(0).toString());
    return true;
}

// ============================================================
// Helpers de tiempo
// ============================================================
int convertTimeToSeconds(const QString &timeStr) {
    QStringList parts = timeStr.split(",");
    int days = 0;
    QString timePart;
    if (parts.size() == 2) {
        days = parts[0].trimmed().toInt();
        timePart = parts[1].trimmed();
    } else {
        timePart = parts[0].trimmed();
    }
    QStringList hms = timePart.split(":");
    if (hms.size() != 3) return 0;
    int hours   = hms[0].toInt();
    int minutes = hms[1].toInt();
    int seconds = hms[2].toInt();
    return days * 86400 + hours * 3600 + minutes * 60 + seconds;
}

QString convertSecondsToTime(int totalSecs) {
    int days = totalSecs / 86400; totalSecs %= 86400;
    int hours = totalSecs / 3600; totalSecs %= 3600;
    int minutes = totalSecs / 60;
    int seconds = totalSecs % 60;
    return QString("%1, %2:%3:%4")
        .arg(days,    2, 10, QChar('0'))
        .arg(hours,   2, 10, QChar('0'))
        .arg(minutes, 2, 10, QChar('0'))
        .arg(seconds, 2, 10, QChar('0'));
}

// ============================================================
// updateEquipmentState
// ============================================================
bool DatabaseHelper::updateEquipmentState(const QString &ip,
                                          const QString &newState,
                                          const QDateTime &currentTimestamp)
{
    if (!db.isOpen() && !db.open()) {
        qWarning() << "No se pudo abrir la base de datos para la IP:" << ip;
        return false;
    }

    QSqlQuery query(db);
    query.prepare("SELECT * FROM equipos WHERE ip = :ip");
    query.bindValue(":ip", ip);

    if (!query.exec() || !query.next()) {
        qWarning() << "Error en SELECT para IP:" << ip
                   << "->" << query.lastError().text();
        return false;
    }

    QString prevState            = query.value("estado").toString();
    QString descripcion          = query.value("descripcion").toString();
    QString onlineTimestampStr   = query.value("online").toString();
    QString offlineTimestampStr  = query.value("offline").toString();
    QString totalOnlineStr       = query.value("totalonline").toString();
    QString totalOfflineStr      = query.value("totaloffline").toString();
    QString alarmStateStr        = query.value("alarm").toString();

    int totalOnlineSecs  = totalOnlineStr.isEmpty()  ? 0 : convertTimeToSeconds(totalOnlineStr);
    int totalOfflineSecs = totalOfflineStr.isEmpty() ? 0 : convertTimeToSeconds(totalOfflineStr);

    bool stateChanged = (newState != prevState);

    QSqlQuery updateQuery(db);
    QSqlQuery updateHistoryQuery(db);

    if (!stateChanged) {
        if (!db.transaction()) {
            qWarning() << "No se pudo iniciar la transacción:" << db.lastError().text();
            return false;
        }
        if (prevState == "Dispositivo activo") {
            QDateTime start = QDateTime::fromString(onlineTimestampStr, "dd/MM/yyyy HH:mm:ss");
            if (start.isValid())
                totalOnlineSecs = start.secsTo(currentTimestamp);

            updateQuery.prepare("UPDATE equipos SET totalonline = :totalOnline, alarm = NULL WHERE ip = :ip");
            updateQuery.bindValue(":totalOnline", convertSecondsToTime(totalOnlineSecs));
        } else {
            QDateTime start = QDateTime::fromString(offlineTimestampStr, "dd/MM/yyyy HH:mm:ss");
            if (start.isValid())
                totalOfflineSecs = start.secsTo(currentTimestamp);

            if (alarmStateStr == "Alarma desactivada")
                updateQuery.prepare("UPDATE equipos SET totaloffline = :totalOffline WHERE ip = :ip");
            else
                updateQuery.prepare("UPDATE equipos SET totaloffline = :totalOffline, alarm = 'Alarma activa' WHERE ip = :ip");

            updateQuery.bindValue(":totalOffline", convertSecondsToTime(totalOfflineSecs));
        }
        updateQuery.bindValue(":ip", ip);
    } else {
        if (!db.transaction()) {
            qWarning() << "No se pudo iniciar la transacción:" << db.lastError().text();
            return false;
        }
        if (newState == "Dispositivo activo") {
            QDateTime start = QDateTime::fromString(offlineTimestampStr, "dd/MM/yyyy HH:mm:ss");
            int lastOfflineSecs = 0;
            if (start.isValid())
                lastOfflineSecs = start.secsTo(currentTimestamp);
            totalOfflineSecs += lastOfflineSecs;

            updateQuery.prepare("UPDATE equipos SET estado = :estado, online = :timestamp, offline = NULL, totalonline = NULL, alarm = NULL, totaloffline = :totalOffline WHERE ip = :ip");
            updateQuery.bindValue(":totalOffline", convertSecondsToTime(totalOfflineSecs));

            updateHistoryQuery.prepare("INSERT INTO historial (ip, descripcion, estado, fecha, tiempo_off) "
                                       "VALUES(:ip, :descripcion, :estado, :fecha, :tiempo_off)");
            updateHistoryQuery.bindValue(":ip", ip);
            updateHistoryQuery.bindValue(":estado", newState);
            updateHistoryQuery.bindValue(":fecha", QDateTime::currentDateTime().toString("dd/MM/yyyy HH:mm:ss"));
            updateHistoryQuery.bindValue(":tiempo_off", convertSecondsToTime(lastOfflineSecs));
            updateHistoryQuery.bindValue(":descripcion", descripcion);
        } else {
            QDateTime start = QDateTime::fromString(onlineTimestampStr, "dd/MM/yyyy HH:mm:ss");
            int lastOnlineSecs = 0;
            if (start.isValid())
                lastOnlineSecs = start.secsTo(currentTimestamp);
            totalOnlineSecs += lastOnlineSecs;

            updateQuery.prepare("UPDATE equipos SET estado = :estado, offline = :timestamp, totalonline = :totalOnline, online = NULL, totaloffline = NULL, alarm = 'Alarma activa' WHERE ip = :ip");
            updateQuery.bindValue(":totalOnline", convertSecondsToTime(totalOnlineSecs));

            updateHistoryQuery.prepare("INSERT INTO historial (ip, descripcion, estado, fecha, tiempo_on) "
                                       "VALUES(:ip, :descripcion, :estado, :fecha, :tiempo_on)");
            updateHistoryQuery.bindValue(":ip", ip);
            updateHistoryQuery.bindValue(":estado", newState);
            updateHistoryQuery.bindValue(":fecha", QDateTime::currentDateTime().toString("dd/MM/yyyy HH:mm:ss"));
            updateHistoryQuery.bindValue(":tiempo_on", convertSecondsToTime(lastOnlineSecs));
            updateHistoryQuery.bindValue(":descripcion", descripcion);
        }
        updateQuery.bindValue(":estado", newState);
        updateQuery.bindValue(":timestamp", currentTimestamp.toString("dd/MM/yyyy HH:mm:ss"));
        updateQuery.bindValue(":ip", ip);
    }

    if (!updateQuery.exec() ||
        (!updateHistoryQuery.lastQuery().isEmpty() && !updateHistoryQuery.exec())) {
        qWarning() << "Error en actualización para IP:" << ip
                   << "->" << updateQuery.lastError().text();
        db.rollback();
        return false;
    }

    if (!db.commit()) {
        qWarning() << "Error al confirmar la transacción:" << db.lastError().text();
        return false;
    }
    return true;
}

// ============================================================
// getDatabase
// ============================================================
QSqlDatabase DatabaseHelper::getDatabase() {
    if (QSqlDatabase::contains(m_connectionName))
        return QSqlDatabase::database(m_connectionName);
    qWarning() << "La conexión con nombre" << m_connectionName << "no existe.";
    return QSqlDatabase();
}