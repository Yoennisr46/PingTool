// servicecontrol.cpp
#include "servicecontrol.h"
#include "dbconfig.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>
#include <QStringList>
#include <QDebug>
#include <QThread>

#include <cstdio>
#include <string>

#ifdef Q_OS_WIN
#  include <windows.h>
#  include <winsvc.h>
#else
#  include <unistd.h>
#endif

// ============================================================
// Estado compartido con lastError()
// ============================================================
namespace {
QString g_lastError;

void setLastError(const QString &msg)
{
    g_lastError = msg;
    qCritical().noquote() << "[ServiceControl]" << msg;
}

QString systemConfigPath()
{
#ifdef Q_OS_WIN
    return QStringLiteral("C:/ProgramData/PingTool/PingTool.ini");
#else
    return QStringLiteral("/etc/PingTool/PingTool.conf");
#endif
}

// ============================================================
// [FIX-CRÍTICO] ensureSystemConfig
// ------------------------------------------------------------
// Antes: si el destino existía, hacía return. Eso dejaba al
// servicio con una config vieja para siempre cuando el usuario
// cambiaba de BD en la app.
//
// Ahora: compara el contenido src vs dst y solo sobreescribe si
// difieren. Si el destino no existe, copia. Si no hay src, crea
// con valores por defecto SOLO si el destino tampoco existe.
// ============================================================
void ensureSystemConfig(const QString &srcOverride)
{
    const QString dst = systemConfigPath();
    QString src = srcOverride;

#ifndef Q_OS_WIN
    if (src.isEmpty()) {
        const QString sudoUser = qgetenv("SUDO_USER");
        if (!sudoUser.isEmpty()) {
            const QString candidate =
                QStringLiteral("/home/%1/.config/PingTool/PingTool.conf")
                    .arg(sudoUser);
            if (QFile::exists(candidate))
                src = candidate;
        }
    }
#else
    if (src.isEmpty()) {
        const QString candidate =
            QDir(QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation))
                .filePath("PingTool.ini");
        if (QFile::exists(candidate))
            src = candidate;
    }
#endif

    const bool dstExists = QFile::exists(dst);

    if (!src.isEmpty() && QFile::exists(src)) {
        bool shouldCopy = !dstExists;

        if (dstExists) {
            QFile srcFile(src), dstFile(dst);
            if (srcFile.open(QIODevice::ReadOnly) &&
                dstFile.open(QIODevice::ReadOnly)) {
                const QByteArray srcData = srcFile.readAll();
                const QByteArray dstData = dstFile.readAll();
                shouldCopy = (srcData != dstData);
            }
            srcFile.close();
            dstFile.close();
        }

        if (shouldCopy) {
            QDir().mkpath(QFileInfo(dst).absolutePath());
            if (QFile::exists(dst))
                QFile::remove(dst);
            if (QFile::copy(src, dst)) {
#ifndef Q_OS_WIN
                QFile::setPermissions(dst,
                                      QFileDevice::ReadOwner | QFileDevice::WriteOwner |
                                          QFileDevice::ReadGroup | QFileDevice::ReadOther);
#endif
                qInfo() << "[ensureSystemConfig] Configuración sincronizada:"
                        << src << "→" << dst;
                return;
            }
            qWarning() << "[ensureSystemConfig] No se pudo copiar"
                       << src << "→" << dst;
        } else {
            qInfo() << "[ensureSystemConfig] Configuración sin cambios:"
                    << dst;
            return;
        }
    }

    // Si no hay origen: crear con valores por defecto solo si no existe.
    if (!dstExists) {
        qWarning().noquote()
        << "IMPORTANTE: no se encontró configuración de BD para exportar.\n"
           "  El servicio usará valores por defecto (SQLite local).\n"
           "  Abra PingTool → Configuración → General → Base de datos,\n"
           "  configure el servidor, guarde, y vuelva a instalar el servicio.";
        QDir().mkpath(QFileInfo(dst).absolutePath());
        DbConfig().saveTo(dst);
    }
}

} // namespace

// ============================================================
// API pública común
// ============================================================
namespace ServiceControl {

QString lastError() { return g_lastError; }

QString executablePath()
{
#ifdef Q_OS_WIN
    return QDir(QCoreApplication::applicationDirPath())
        .filePath("pingtool_service.exe");
#else
    const QString local = QDir(QCoreApplication::applicationDirPath())
                              .filePath("pingtool_service");
    if (QFileInfo::exists(local))
        return local;
    const QString installed = QStandardPaths::findExecutable("pingtool_service");
    return installed.isEmpty() ? local : installed;
#endif
}

QString unitName() { return QStringLiteral("pingtool"); }

int printStatus()
{
    QString detail;
    Status s = queryStatus(&detail);
    const char *names[] = { "running", "stopped", "not-installed", "unknown" };
    std::printf("%s\n", names[s]);
    if (!detail.isEmpty())
        std::printf("%s\n", qPrintable(detail));
    return static_cast<int>(s);
}

// ============================================================
// Linux / macOS — systemd
// ============================================================
#ifndef Q_OS_WIN

static const QString kUnitPath =
    QStringLiteral("/etc/systemd/system/pingtool.service");

static bool isRoot() { return ::geteuid() == 0; }

Status queryStatus(QString *detail)
{
    if (!QFileInfo::exists(kUnitPath)) {
        if (detail) *detail = QStringLiteral("Unit no instalada en ") + kUnitPath;
        return NotInstalled;
    }

    QProcess p;
    p.start("systemctl", {"is-active", "pingtool.service"});
    if (!p.waitForFinished(5000)) {
        if (detail) *detail = QStringLiteral("Timeout consultando systemctl");
        return Unknown;
    }
    const QString active =
        QString::fromLocal8Bit(p.readAllStandardOutput()).trimmed();

    QProcess pe;
    pe.start("systemctl", {"is-enabled", "pingtool.service"});
    QString enabled;
    if (pe.waitForFinished(3000))
        enabled = QString::fromLocal8Bit(pe.readAllStandardOutput()).trimmed();

    if (detail) {
        *detail = QStringLiteral("Estado: %1 · Auto-arranque: %2\n"
                                 "Unit: %3")
                      .arg(active.isEmpty() ? "unknown" : active,
                           enabled.isEmpty() ? "unknown" : enabled,
                           kUnitPath);
        if (active == "failed") {
            *detail += QStringLiteral(
                "\n\nEl servicio falló al arrancar. Diagnóstico:\n"
                "    journalctl -u pingtool.service -n 50 --no-pager");
        }
    }

    if (active == QLatin1String("active"))   return Running;
    if (active == QLatin1String("inactive") ||
        active == QLatin1String("failed"))   return Stopped;
    return Unknown;
}

int install()
{
    g_lastError.clear();

    if (!isRoot()) {
        setLastError(QStringLiteral(
            "Se requieren privilegios de root.\n"
            "Ejecute: sudo pingtool_service --install"));
        return 1;
    }

    const QString exe = executablePath();
    if (!QFileInfo::exists(exe)) {
        setLastError(QStringLiteral("No se encuentra el binario: ") + exe);
        return 2;
    }

    const QFileInfo exeFi(exe);
    if (!exeFi.isExecutable()) {
        setLastError(QStringLiteral("El binario no es ejecutable: ") + exe +
                     QStringLiteral("\n  chmod +x ") + exe);
        return 6;
    }

    const QString absPath = exeFi.absoluteFilePath();
    if (absPath.contains("/build/") || absPath.startsWith("/tmp/") ||
        absPath.startsWith(QDir::tempPath())) {
        qWarning().noquote() << "AVISO: ExecStart apunta a una ruta temporal/de build:";
        qWarning().noquote() << "  " << absPath;
        qWarning().noquote() << "Recomendación:";
        qWarning().noquote() << "  sudo cp" << absPath << "/usr/local/bin/pingtool_service";
    }

    if (!QFile::exists(systemConfigPath())) {
        qWarning().noquote() << "Falta el archivo de configuración del sistema:";
        qWarning().noquote() << "  " << systemConfigPath();
        qWarning() << "Se usarán valores por defecto (SQLite local).";
    }

    const QString envCfg = qEnvironmentVariable("PINGTOOL_INSTALL_CONFIG_SRC");
    ensureSystemConfig(envCfg);

    // [FIX] Añadido WorkingDirectory para que cualquier ruta relativa
    // (SQLite legacy, etc.) se resuelva contra el directorio del binario.
    const QString unit =
        QStringLiteral(
            "[Unit]\n"
            "Description=PingTool Monitoring Service\n"
            "After=network-online.target\n"
            "Wants=network-online.target\n"
            "\n"
            "[Service]\n"
            "Type=simple\n"
            "WorkingDirectory=%1\n"
            "ExecStart=%2\n"
            "Restart=always\n"
            "RestartSec=10\n"
            "Environment=\"PINGTOOL_CONFIG=%3\"\n"
            "StandardOutput=journal\n"
            "StandardError=journal\n"
            "\n"
            "[Install]\n"
            "WantedBy=multi-user.target\n"
            ).arg(exeFi.absolutePath(), absPath, systemConfigPath());

    QFile f(kUnitPath);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        setLastError(QStringLiteral("No se pudo escribir %1: %2")
                         .arg(kUnitPath, f.errorString()));
        return 3;
    }
    f.write(unit.toUtf8());
    f.close();
    qInfo() << "Unit escrito en" << kUnitPath;

    auto run = [](const QStringList &args) {
        QProcess p;
        p.start("systemctl", args);
        if (!p.waitForFinished(20000)) return false;
        return p.exitCode() == 0;
    };

    if (!run({"daemon-reload"})) {
        setLastError(QStringLiteral("systemctl daemon-reload falló"));
        return 4;
    }
    if (!run({"enable", "--now", "pingtool.service"})) {
        setLastError(QStringLiteral(
            "systemctl enable --now falló.\n"
            "Comprueba: journalctl -u pingtool.service"));
        return 4;
    }

    QThread::msleep(1200);
    QProcess check;
    check.start("systemctl", {"is-active", "pingtool.service"});
    check.waitForFinished(5000);
    const QString active =
        QString::fromLocal8Bit(check.readAllStandardOutput()).trimmed();

    if (active != QLatin1String("active")) {
        QProcess logs;
        logs.start("journalctl",
                   {"-u", "pingtool.service", "-n", "30", "--no-pager"});
        logs.waitForFinished(5000);
        const QString logTail =
            QString::fromLocal8Bit(logs.readAllStandardOutput()).trimmed();

        setLastError(QStringLiteral(
                         "El servicio se instaló pero NO arrancó. Estado: %1\n\n"
                         "Últimas líneas del journal:\n%2")
                         .arg(active.isEmpty() ? QStringLiteral("unknown") : active,
                              logTail.isEmpty() ? QStringLiteral("(sin salida)") : logTail));
        return 7;
    }

    qInfo() << "Servicio instalado y arrancado correctamente.";
    return 0;
}

int uninstall()
{
    g_lastError.clear();
    if (!isRoot()) {
        setLastError(QStringLiteral(
            "Se requieren privilegios de root.\n"
            "Ejecute: sudo pingtool_service --uninstall"));
        return 1;
    }

    auto run = [](const QStringList &args) {
        QProcess p;
        p.start("systemctl", args);
        p.waitForFinished(20000);
    };
    run({"disable", "--now", "pingtool.service"});
    QFile::remove(kUnitPath);
    run({"daemon-reload"});
    qInfo() << "Servicio desinstalado.";
    return 0;
}

int start()
{
    g_lastError.clear();
    QProcess p;
    p.start("systemctl", {"start", "pingtool.service"});
    if (p.waitForFinished(20000) && p.exitCode() == 0)
        return 0;
    setLastError(QStringLiteral("systemctl start falló: %1")
                     .arg(QString::fromLocal8Bit(p.readAllStandardError()).trimmed()));
    return 2;
}

int stop()
{
    g_lastError.clear();
    QProcess p;
    p.start("systemctl", {"stop", "pingtool.service"});
    if (p.waitForFinished(20000) && p.exitCode() == 0)
        return 0;
    setLastError(QStringLiteral("systemctl stop falló: %1")
                     .arg(QString::fromLocal8Bit(p.readAllStandardError()).trimmed()));
    return 2;
}

// ============================================================
// Windows — servicio Win32 nativo (SCM)
// ============================================================
#else

static const wchar_t *kWinServiceName = L"PingToolService";
static const wchar_t *kWinDisplayName = L"PingTool Monitoring Service";
static const wchar_t *kWinDescription =
    L"Monitorea la red cuando ninguna ventana de PingTool esta abierta. "
    L"Debe instalarse SOLO en el servidor de base de datos.";

static SC_HANDLE openSCM(DWORD access)
{
    return OpenSCManagerW(nullptr, nullptr, access);
}

Status queryStatus(QString *detail)
{
    SC_HANDLE scm = openSCM(SC_MANAGER_CONNECT);
    if (!scm) {
        if (detail)
            *detail = QStringLiteral("OpenSCManager falló (error %1)")
                          .arg(GetLastError());
        return Unknown;
    }

    SC_HANDLE svc = OpenServiceW(scm, kWinServiceName, SERVICE_QUERY_STATUS);
    if (!svc) {
        const DWORD err = GetLastError();
        CloseServiceHandle(scm);
        if (err == ERROR_SERVICE_DOES_NOT_EXIST) {
            if (detail) *detail = QStringLiteral("Servicio no instalado");
            return NotInstalled;
        }
        if (detail)
            *detail = QStringLiteral("OpenService falló (error %1)").arg(err);
        return Unknown;
    }

    SERVICE_STATUS_PROCESS ssp = {};
    DWORD needed = 0;
    const BOOL ok = QueryServiceStatusEx(
        svc, SC_STATUS_PROCESS_INFO,
        reinterpret_cast<LPBYTE>(&ssp), sizeof(ssp), &needed);
    CloseServiceHandle(svc);
    CloseServiceHandle(scm);

    if (!ok) {
        if (detail)
            *detail = QStringLiteral("QueryServiceStatusEx falló (error %1)")
                          .arg(GetLastError());
        return Unknown;
    }

    if (detail) {
        const char *stateStr = "?";
        switch (ssp.dwCurrentState) {
        case SERVICE_STOPPED:          stateStr = "STOPPED";           break;
        case SERVICE_START_PENDING:    stateStr = "START_PENDING";     break;
        case SERVICE_STOP_PENDING:     stateStr = "STOP_PENDING";      break;
        case SERVICE_RUNNING:          stateStr = "RUNNING";           break;
        case SERVICE_CONTINUE_PENDING: stateStr = "CONTINUE_PENDING";  break;
        case SERVICE_PAUSE_PENDING:    stateStr = "PAUSE_PENDING";     break;
        case SERVICE_PAUSED:           stateStr = "PAUSED";            break;
        }
        *detail = QStringLiteral("Estado: %1 (PID %2)")
                      .arg(QString::fromLatin1(stateStr))
                      .arg(ssp.dwProcessId);
    }

    if (ssp.dwCurrentState == SERVICE_RUNNING) return Running;
    if (ssp.dwCurrentState == SERVICE_STOPPED) return Stopped;
    return Unknown;
}

int install()
{
    g_lastError.clear();

    const QString exe = executablePath();
    const QFileInfo exeFi(exe);
    if (!exeFi.exists()) {
        setLastError(QStringLiteral(
                         "No se encuentra pingtool_service.exe en:\n  ") + exe);
        return 2;
    }

    const QString absPath = QDir::toNativeSeparators(exeFi.absoluteFilePath());
    const QString exeDir  = QDir::toNativeSeparators(exeFi.absolutePath());

    if (!QFileInfo::exists(exeDir + QLatin1String("/Qt6Core.dll"))) {
        setLastError(QStringLiteral(
                         "Falta Qt6Core.dll junto al ejecutable:\n  %1\n\n"
                         "Ejecuta 'windeployqt %1' antes de instalar.")
                         .arg(absPath));
        return 7;
    }

    if (absPath.contains("/Users/", Qt::CaseInsensitive) ||
        absPath.contains("\\Users\\", Qt::CaseInsensitive) ||
        absPath.contains("/AppData/", Qt::CaseInsensitive) ||
        absPath.contains("\\AppData\\", Qt::CaseInsensitive) ||
        absPath.startsWith(QDir::tempPath(), Qt::CaseInsensitive)) {
        setLastError(QStringLiteral(
                         "El ejecutable está en una ruta no accesible por SYSTEM:\n"
                         "  %1\n\n"
                         "Copia pingtool_service.exe (y sus DLLs de Qt) a:\n"
                         "  C:\\ProgramData\\PingTool\\\n\n"
                         "y ejecuta desde allí:\n"
                         "  C:\\ProgramData\\PingTool\\pingtool_service.exe --install")
                         .arg(absPath));
        return 8;
    }

    ensureSystemConfig(qEnvironmentVariable("PINGTOOL_INSTALL_CONFIG_SRC"));
    if (!QFile::exists(systemConfigPath())) {
        qWarning() << "No se pudo crear" << systemConfigPath();
        qWarning() << "Se usarán valores por defecto (SQLite local).";
    }

    SC_HANDLE scm = openSCM(SC_MANAGER_ALL_ACCESS);
    if (!scm) {
        setLastError(QStringLiteral(
                         "OpenSCManager falló (error %1).\n"
                         "Ejecuta esta operación como Administrador.")
                         .arg(GetLastError()));
        return 5;
    }

    const std::wstring wpath = absPath.toStdWString();

    SC_HANDLE existing = OpenServiceW(scm, kWinServiceName, SERVICE_ALL_ACCESS);
    if (existing) {
        SERVICE_STATUS ss = {};
        ControlService(existing, SERVICE_CONTROL_STOP, &ss);
        QThread::msleep(500);
        DeleteService(existing);
        CloseServiceHandle(existing);
        QThread::msleep(500);
    }

    SC_HANDLE svc = CreateServiceW(
        scm,
        kWinServiceName,
        kWinDisplayName,
        SERVICE_ALL_ACCESS,
        SERVICE_WIN32_OWN_PROCESS,
        SERVICE_AUTO_START,
        SERVICE_ERROR_NORMAL,
        wpath.c_str(),
        nullptr, nullptr, nullptr, nullptr, nullptr);

    if (!svc) {
        const DWORD err = GetLastError();
        CloseServiceHandle(scm);
        setLastError(QStringLiteral("CreateService falló (error %1)").arg(err));
        return 6;
    }

    SERVICE_DESCRIPTIONW desc = {};
    desc.lpDescription = const_cast<LPWSTR>(kWinDescription);
    ChangeServiceConfig2W(svc, SERVICE_CONFIG_DESCRIPTION, &desc);

    SERVICE_DELAYED_AUTO_START_INFO delayed = { TRUE };
    ChangeServiceConfig2W(svc, SERVICE_CONFIG_DELAYED_AUTO_START_INFO, &delayed);

    if (!StartServiceW(svc, 0, nullptr)) {
        const DWORD err = GetLastError();
        if (err != ERROR_SERVICE_ALREADY_RUNNING) {
            qWarning() << "StartService falló (error" << err
                       << ") — el servicio quedó instalado pero no arrancó.";
            qWarning() << "Prueba manual:  sc start PingToolService";
        }
    }

    CloseServiceHandle(svc);
    CloseServiceHandle(scm);

    qInfo() << "Servicio instalado como servicio Win32 (auto-start).";
    qInfo() << "Verifícalo en: services.msc → 'PingTool Monitoring Service'";
    return 0;
}

int uninstall()
{
    g_lastError.clear();
    SC_HANDLE scm = openSCM(SC_MANAGER_CONNECT);
    if (!scm) {
        setLastError(QStringLiteral("OpenSCManager falló (error %1)")
                         .arg(GetLastError()));
        return 5;
    }

    SC_HANDLE svc = OpenServiceW(scm, kWinServiceName,
                                 SERVICE_STOP | DELETE | SERVICE_QUERY_STATUS);
    if (!svc) {
        const DWORD err = GetLastError();
        CloseServiceHandle(scm);
        if (err == ERROR_SERVICE_DOES_NOT_EXIST) {
            qInfo() << "El servicio no estaba instalado.";
            return 0;
        }
        setLastError(QStringLiteral("OpenService falló (error %1)").arg(err));
        return 5;
    }

    SERVICE_STATUS ss = {};
    ControlService(svc, SERVICE_CONTROL_STOP, &ss);
    QThread::msleep(800);

    const BOOL ok = DeleteService(svc);
    CloseServiceHandle(svc);
    CloseServiceHandle(scm);

    if (!ok) {
        setLastError(QStringLiteral("DeleteService falló (error %1)")
                         .arg(GetLastError()));
        return 5;
    }
    qInfo() << "Servicio desinstalado.";
    return 0;
}

int start()
{
    g_lastError.clear();
    SC_HANDLE scm = openSCM(SC_MANAGER_CONNECT);
    if (!scm) {
        setLastError(QStringLiteral("OpenSCManager falló (error %1)")
                         .arg(GetLastError()));
        return 2;
    }
    SC_HANDLE svc = OpenServiceW(scm, kWinServiceName, SERVICE_START);
    if (!svc) {
        const DWORD err = GetLastError();
        CloseServiceHandle(scm);
        setLastError(QStringLiteral("OpenService falló (error %1)").arg(err));
        return 2;
    }
    const BOOL ok = StartServiceW(svc, 0, nullptr);
    const DWORD err = GetLastError();
    CloseServiceHandle(svc);
    CloseServiceHandle(scm);

    if (!ok && err != ERROR_SERVICE_ALREADY_RUNNING) {
        setLastError(QStringLiteral("StartService falló (error %1)").arg(err));
        return 2;
    }
    return 0;
}

int stop()
{
    g_lastError.clear();
    SC_HANDLE scm = openSCM(SC_MANAGER_CONNECT);
    if (!scm) {
        setLastError(QStringLiteral("OpenSCManager falló (error %1)")
                         .arg(GetLastError()));
        return 2;
    }
    SC_HANDLE svc = OpenServiceW(scm, kWinServiceName, SERVICE_STOP);
    if (!svc) {
        const DWORD err = GetLastError();
        CloseServiceHandle(scm);
        setLastError(QStringLiteral("OpenService falló (error %1)").arg(err));
        return 2;
    }
    SERVICE_STATUS ss = {};
    const BOOL ok = ControlService(svc, SERVICE_CONTROL_STOP, &ss);
    const DWORD err = GetLastError();
    CloseServiceHandle(svc);
    CloseServiceHandle(scm);

    if (!ok) {
        setLastError(QStringLiteral("ControlService(STOP) falló (error %1)")
                         .arg(err));
        return 2;
    }
    return 0;
}

#endif // Q_OS_WIN

} // namespace ServiceControl