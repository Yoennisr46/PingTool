// dbconfig.cpp
#include "dbconfig.h"

#include <QSettings>
#include <QFile>
#include <QFileInfo>
#include <QDir>
#include <QStandardPaths>
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QSysInfo>
#include <QDebug>

// ============================================================
// Cifrado del password de BD en reposo
// ------------------------------------------------------------
// El valor de `db/password` se guarda en el .conf/.ini CIFRADO
// (ofuscado) con una clave derivada del ID único de la máquina.
//
// Formato: "enc:<base64>"
//
//   enc:ABCD1234...   →  cifrado (versión actual)
//   cualquier otro    →  legacy en texto plano
//
// Algoritmo: XOR con keystream SHA256(machineUniqueId | salt).
//   - Sin dependencias externas (solo Qt).
//   - Reversible (podemos descifrar para conectar).
//   - Protege contra lectura casual del archivo, logs, backups.
//   - NO protege contra un atacante con root + binario.
//
// [FIX-CRÍTICO] Jerarquía de archivos de configuración
// ------------------------------------------------------------
// Antes la app prefería /etc/PingTool/PingTool.conf (o C:/ProgramData/...)
// si existía, pero la app corre como usuario normal y NO puede escribir
// ahí → los cambios se perdían silenciosamente y la app seguía usando
// la config vieja (p.ej. SQLite local) al reiniciar.
//
// Ahora:
//   1. PINGTOOL_CONFIG env var (override explícito, p.ej. el servicio).
//   2. ~/.config/PingTool/PingTool.conf  (SIEMPRE escribible).
//   3. /etc/PingTool/PingTool.conf       (solo como semilla inicial).
//   4. Default QSettings (crea ~/.config/... si no existe).
//
// La primera vez que se arranca, si existe /etc/ y no existe
// ~/.config/, se copia /etc/ → ~/.config/ (así el usuario hereda
// la config del instalador).
//
// Al guardar, siempre se escribe en ~/.config/ y, best-effort, en
// /etc/ si el usuario tiene permisos. El servicio del sistema lee
// /etc/ (o PINGTOOL_CONFIG) → si el usuario no puede escribir en
// /etc/, el servicio seguirá usando la config vieja hasta que un
// admin la actualice.
// ============================================================

namespace {

constexpr const char* K_MODE     = "db/mode";
constexpr const char* K_DRIVER   = "db/driver";
constexpr const char* K_HOST     = "db/host";
constexpr const char* K_PORT     = "db/port";
constexpr const char* K_NAME     = "db/name";
constexpr const char* K_USER     = "db/user";
constexpr const char* K_PASSWORD = "db/password";

const QString kEncPrefix = QStringLiteral("enc:");

QString systemConfigPath()
{
#ifdef Q_OS_WIN
    return QStringLiteral("C:/ProgramData/PingTool/PingTool.ini");
#else
    return QStringLiteral("/etc/PingTool/PingTool.conf");
#endif
}

// [NEW] Ruta del archivo de configuración del USUARIO.
//       Siempre escribible por el usuario (sin sudo).
QString userConfigPath()
{
    const QString dir = QStandardPaths::writableLocation(
        QStandardPaths::AppConfigLocation);
    QDir().mkpath(dir);
    return QDir(dir).filePath("PingTool.conf");
}

// [NEW] Si la config del usuario no existe pero la del sistema sí,
//       copiarla como semilla la primera vez. Así el usuario hereda
//       lo que el instalador dejó en /etc/.
void ensureUserConfigExists()
{
    const QString userPath = userConfigPath();
    if (QFile::exists(userPath))
        return;

    const QString sysPath = systemConfigPath();
    if (!QFile::exists(sysPath))
        return;

    QDir().mkpath(QFileInfo(userPath).absolutePath());
    if (QFile::copy(sysPath, userPath)) {
#ifndef Q_OS_WIN
        QFile::setPermissions(userPath,
                              QFileDevice::ReadOwner | QFileDevice::WriteOwner);
#endif
        qInfo() << "[DbConfig] Configuración inicial copiada de"
                << sysPath << "a" << userPath;
    } else {
        qWarning() << "[DbConfig] No se pudo copiar" << sysPath
                   << "a" << userPath;
    }
}

// [NEW] Devuelve el QSettings a usar. Prioridad:
//       1. PINGTOOL_CONFIG env var.
//       2. ~/.config/PingTool/PingTool.conf (siempre escribible).
//       3. /etc/PingTool/PingTool.conf (solo si ~/.config/ no existe).
//       4. Default QSettings (crea ~/.config/... si no existe).
QSettings makeSettings()
{
    const QByteArray env = qgetenv("PINGTOOL_CONFIG");
    if (!env.isEmpty())
        return QSettings(QString::fromLocal8Bit(env), QSettings::IniFormat);

    ensureUserConfigExists();

    const QString userPath = userConfigPath();
    if (QFile::exists(userPath))
        return QSettings(userPath, QSettings::IniFormat);

    // Si llegamos aquí es que /etc/ tampoco existía → creamos la
    // config del usuario con valores por defecto en el primer write.
    return QSettings(userPath, QSettings::IniFormat);
}

void restrictPermissions(const QString &path)
{
    if (path.isEmpty()) return;
    if (!QFile::exists(path)) return;
    QFile::setPermissions(path,
                          QFileDevice::ReadOwner | QFileDevice::WriteOwner);
}

QByteArray deriveKey()
{
    QByteArray material = QSysInfo::machineUniqueId();
    if (material.isEmpty())
        material = QSysInfo::machineHostName().toUtf8();
    if (material.isEmpty())
        material = QByteArrayLiteral("fallback");

    material += QByteArrayLiteral("|PingTool|db-key-v1");
    return QCryptographicHash::hash(material, QCryptographicHash::Sha256);
}

QString encryptPassword(const QString &plain)
{
    if (plain.isEmpty()) return {};

    const QByteArray key  = deriveKey();
    const QByteArray data = plain.toUtf8();
    QByteArray out(data.size(), '\0');

    for (int i = 0; i < data.size(); ++i)
        out[i] = data[i] ^ key.at(i % key.size());

    return kEncPrefix + QString::fromLatin1(out.toBase64());
}

QString decryptPassword(const QString &stored)
{
    if (stored.isEmpty()) return {};

    if (!stored.startsWith(kEncPrefix)) {
        qInfo() << "[DbConfig] Password en texto plano detectado. "
                   "Se cifrará la próxima vez que se guarde la configuración.";
        return stored;
    }

    QByteArray data = QByteArray::fromBase64(
        stored.mid(kEncPrefix.size()).toLatin1());
    if (data.isEmpty())
        return {};

    const QByteArray key = deriveKey();
    QByteArray out(data.size(), '\0');
    for (int i = 0; i < data.size(); ++i)
        out[i] = data[i] ^ key.at(i % key.size());

    const QString result = QString::fromUtf8(out);
    if (result.contains(QChar::ReplacementCharacter)) {
        qWarning() << "[DbConfig] El password cifrado no se pudo "
                      "descifrar en esta máquina (¿config copiada desde "
                      "otro equipo?). Se ignorará hasta que se vuelva a "
                      "introducir la contraseña en la configuración.";
        return {};
    }
    return result;
}

void writeValues(QSettings &s, const DbConfig &c)
{
    s.setValue(K_MODE,     c.mode == DbConfig::Remote ? "remote" : "sqlite");
    s.setValue(K_DRIVER,   c.driver);
    s.setValue(K_HOST,     c.host);
    s.setValue(K_PORT,     c.port);
    s.setValue(K_NAME,     c.dbName);
    s.setValue(K_USER,     c.user);
    s.setValue(K_PASSWORD, encryptPassword(c.password));
}

void readValues(QSettings &s, DbConfig &c)
{
    c.mode     = s.value(K_MODE, "sqlite").toString() == "remote"
                 ? DbConfig::Remote : DbConfig::LocalSqlite;
    c.driver   = s.value(K_DRIVER).toString();
    c.host     = s.value(K_HOST).toString();
    c.port     = s.value(K_PORT, 0).toInt();
    c.dbName   = s.value(K_NAME).toString();
    c.user     = s.value(K_USER).toString();
    c.password = decryptPassword(s.value(K_PASSWORD).toString());

    if (c.mode == DbConfig::Remote) {
        if (c.driver.isEmpty()) c.driver = QStringLiteral("QMYSQL");
        c.applyDriverDefaults();
    }
}

// [NEW] Sincronización best-effort con /etc/ (o C:/ProgramData/).
//       No bloquea el guardado del usuario: si no se puede escribir
//       (permisos), solo se avisa en el log y se sigue.
void syncToSystemPath(const DbConfig &c)
{
    const QString sysPath = systemConfigPath();
    const QFileInfo sysFi(sysPath);
    const QDir parentDir = sysFi.absoluteDir();

    bool canWrite = false;
    if (sysFi.exists())
        canWrite = sysFi.isWritable();
    else if (parentDir.exists())
        canWrite = QFileInfo(parentDir.absolutePath()).isWritable();

    if (!canWrite) {
        qInfo() << "[DbConfig] Sin permiso para sincronizar con"
                << sysPath
                << "— el servicio de vigilancia seguirá usando la config "
                   "anterior hasta que un administrador la actualice.";
        return;
    }

    QSettings sysSettings(sysPath, QSettings::IniFormat);
    writeValues(sysSettings, c);
    sysSettings.sync();
    restrictPermissions(sysPath);

    if (sysSettings.status() == QSettings::NoError) {
        qInfo() << "[DbConfig] Configuración sincronizada con" << sysPath;
    } else {
        qWarning() << "[DbConfig] Error al sincronizar con" << sysPath;
    }
}

void migratePlainPasswordIfNeeded(QSettings &s, const DbConfig &c)
{
    static bool s_migrated = false;
    if (s_migrated) return;
    s_migrated = true;

    const QString raw = s.value(K_PASSWORD).toString();
    if (raw.isEmpty() || raw.startsWith(kEncPrefix))
        return;

    if (!s.isWritable()) {
        qWarning() << "[DbConfig] Password en texto plano en"
                   << s.fileName()
                   << "— sin permiso de escritura para migrarlo a cifrado.";
        return;
    }

    writeValues(s, c);
    s.sync();

    if (s.status() == QSettings::NoError) {
        restrictPermissions(s.fileName());
        qInfo() << "[DbConfig] ✅ Password migrado a cifrado en:"
                << s.fileName();
    } else {
        qWarning() << "[DbConfig] ❌ No se pudo migrar el password a cifrado en:"
                   << s.fileName()
                   << "— compruebe permisos.";
    }
}

} // namespace

// ============================================================
// defaultSqlitePath
// ============================================================
QString DbConfig::defaultSqlitePath()
{
#ifdef Q_OS_WIN
    const QString sysDir = QStringLiteral("C:/ProgramData/PingTool");
    QDir d(sysDir);
    if (d.exists())
        return d.filePath("database.db");
    const QString userDir =
        QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    QDir().mkpath(userDir);
    return QDir(userDir).filePath("database.db");
#else
    const QString sysDir = QStringLiteral("/var/lib/pingtool");
    QFileInfo sysFi(sysDir);
    if (sysFi.exists() && sysFi.isDir()
        && sysFi.isReadable() && sysFi.isWritable()) {
        return QDir(sysDir).filePath("database.db");
    }
    const QString userDir =
        QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    QDir().mkpath(userDir);
    return QDir(userDir).filePath("database.db");
#endif
}

void DbConfig::applyDriverDefaults()
{
    if (driver == QLatin1String("QMYSQL") || driver == QLatin1String("QMARIADB")) {
        if (port == 0 || port == 5432) port = 3306;
    } else if (driver == QLatin1String("QPSQL")) {
        if (port == 0 || port == 3306) port = 5432;
    }
}

void DbConfig::save() const
{
    save(nullptr);
}

bool DbConfig::save(QString *errorOut) const
{
    if (errorOut) errorOut->clear();

    QSettings s = makeSettings();
    writeValues(s, *this);
    s.sync();
    restrictPermissions(s.fileName());

    if (s.status() != QSettings::NoError) {
        const QString msg = QStringLiteral(
                                "No se pudo escribir la configuración en:\n  %1\n\n"
                                "Verifique los permisos del archivo o ejecute PingTool "
                                "con permisos suficientes.").arg(s.fileName());
        qWarning() << "[DbConfig]" << msg;
        if (errorOut) *errorOut = msg;
        return false;
    }

    // [NEW] Sincronización best-effort con el archivo del sistema
    //       (el que lee el servicio). No bloquea el guardado.
    syncToSystemPath(*this);

    return true;
}

void DbConfig::saveTo(const QString &path) const
{
    QSettings s(path, QSettings::IniFormat);
    writeValues(s, *this);
    s.sync();
    restrictPermissions(path);
}

DbConfig DbConfig::load()
{
    QSettings s = makeSettings();
    DbConfig c;
    readValues(s, c);
    migratePlainPasswordIfNeeded(s, c);
    return c;
}

DbConfig DbConfig::loadFrom(const QString &path)
{
    QSettings s(path, QSettings::IniFormat);
    DbConfig c;
    readValues(s, c);
    return c;
}

QString DbConfig::description() const
{
    if (mode == LocalSqlite)
        return QStringLiteral("SQLite local (%1)").arg(defaultSqlitePath());
    return QString("%1://%2@%3:%4/%5")
        .arg(driver, user, host)
        .arg(port)
        .arg(dbName);
}