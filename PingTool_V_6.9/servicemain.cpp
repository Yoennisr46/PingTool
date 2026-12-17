// servicemain.cpp — entry point del ejecutable pingtool_service
#include "monitoringservice.h"
#include "servicecontrol.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDebug>
#include <QObject>
#include <QString>
#include <QStringList>

#include <cstdio>
#include <cstring>

#ifdef Q_OS_WIN
#  include <windows.h>
#  include <winsvc.h>
#endif

// ============================================================
// Utilidades CLI
// ============================================================
namespace {

bool hasSubcommand(int argc, char *argv[])
{
    for (int i = 1; i < argc; ++i) {
        const char *a = argv[i];
        if (std::strcmp(a, "--install")   == 0 ||
            std::strcmp(a, "--uninstall") == 0 ||
            std::strcmp(a, "--start")     == 0 ||
            std::strcmp(a, "--stop")      == 0 ||
            std::strcmp(a, "--status")    == 0 ||
            std::strcmp(a, "--help")      == 0 ||
            std::strcmp(a, "-h")          == 0) {
            return true;
        }
    }
    return false;
}

int runSubcommand(const QStringList &args)
{
    // Exportar la ruta del config ANTES de llamar a install()
    const int cfgIdx = args.indexOf("--config-src");
    if (cfgIdx >= 0 && cfgIdx + 1 < args.size())
        qputenv("PINGTOOL_INSTALL_CONFIG_SRC", args.at(cfgIdx + 1).toLocal8Bit());

    if (args.contains("--status"))    return ServiceControl::printStatus();
    if (args.contains("--install"))   return ServiceControl::install();
    if (args.contains("--uninstall")) return ServiceControl::uninstall();
    if (args.contains("--start"))     return ServiceControl::start();
    if (args.contains("--stop"))      return ServiceControl::stop();

    std::printf(
        "Uso: pingtool_service [opciones]\n"
        "  (sin args)   Ejecuta el servicio en primer plano (modo consola).\n"
        "  --install    Instala y arranca el servicio del sistema.\n"
        "  --uninstall  Detiene y desinstala el servicio.\n"
        "  --start      Arranca el servicio instalado.\n"
        "  --stop       Detiene el servicio instalado.\n"
        "  --status     Imprime el estado (running/stopped/not-installed).\n"
        "  --config-src <archivo>\n"
        "               Exporta la configuración de BD al archivo\n"
        "               compartido del sistema durante la instalación.\n");
    return 0;
}

int runConsoleMode(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    QCoreApplication::setOrganizationName(QStringLiteral("PingTool"));
    QCoreApplication::setApplicationName (QStringLiteral("PingTool"));
    QCoreApplication::setApplicationVersion(QStringLiteral("1.0"));

    qInfo().noquote() << "=== PingToolService (modo consola) ===";
    qInfo().noquote() << "Arranque:"
                      << QDateTime::currentDateTime().toString(Qt::ISODate);

    MonitoringService service;
    if (!service.initialize()) {
        qCritical().noquote() << "No se pudo inicializar el servicio. "
                                 "Revise la configuración de la BD.";
        return 1;
    }

    QObject::connect(&app, &QCoreApplication::aboutToQuit,
                     &service, &MonitoringService::stop);

    service.start();
    qInfo().noquote() << "Servicio en marcha. Ctrl+C o SIGTERM para detener.";
    return app.exec();
}

} // namespace

// ============================================================
// Windows service glue (SCM)
// ============================================================
#ifdef Q_OS_WIN

static SERVICE_STATUS_HANDLE g_statusHandle = nullptr;
static SERVICE_STATUS        g_status       = {};
static QCoreApplication     *g_app          = nullptr;
static MonitoringService    *g_service      = nullptr;

static void reportStatus(DWORD state, DWORD exitCode = NO_ERROR, DWORD waitHint = 0)
{
    static DWORD checkpoint = 1;
    g_status.dwServiceType      = SERVICE_WIN32_OWN_PROCESS;
    g_status.dwCurrentState     = state;
    g_status.dwWin32ExitCode    = exitCode;
    g_status.dwWaitHint         = waitHint;
    g_status.dwControlsAccepted =
        (state == SERVICE_START_PENDING || state == SERVICE_STOP_PENDING)
            ? 0
            : (SERVICE_ACCEPT_STOP | SERVICE_ACCEPT_SHUTDOWN);
    g_status.dwCheckPoint =
        (state == SERVICE_RUNNING || state == SERVICE_STOPPED) ? 0 : checkpoint++;
    if (g_statusHandle)
        SetServiceStatus(g_statusHandle, &g_status);
}

static DWORD WINAPI ctrlHandler(DWORD ctrl, DWORD, LPVOID, LPVOID)
{
    switch (ctrl) {
    case SERVICE_CONTROL_STOP:
    case SERVICE_CONTROL_SHUTDOWN:
        reportStatus(SERVICE_STOP_PENDING, NO_ERROR, 5000);
        if (g_app) g_app->quit();
        return NO_ERROR;
    case SERVICE_CONTROL_INTERROGATE:
        return NO_ERROR;
    }
    return ERROR_CALL_NOT_IMPLEMENTED;
}

static void WINAPI serviceMain(DWORD, LPWSTR *)
{
    static wchar_t kServiceName[] = L"PingToolService";
    g_statusHandle = RegisterServiceCtrlHandlerExW(
        kServiceName, ctrlHandler, nullptr);
    if (!g_statusHandle)
        return;

    reportStatus(SERVICE_START_PENDING, NO_ERROR, 15000);

    int qargc = 1;
    char name[] = "pingtool_service";
    char *qargv[] = { name, nullptr };
    g_app = new QCoreApplication(qargc, qargv);
    QCoreApplication::setOrganizationName(QStringLiteral("PingTool"));
    QCoreApplication::setApplicationName (QStringLiteral("PingTool"));
    QCoreApplication::setApplicationVersion(QStringLiteral("1.0"));

    g_service = new MonitoringService();
    if (!g_service->initialize()) {
        reportStatus(SERVICE_STOPPED, ERROR_SERVICE_SPECIFIC_ERROR, 0);
        delete g_service; g_service = nullptr;
        delete g_app;     g_app     = nullptr;
        return;
    }

    QObject::connect(g_app, &QCoreApplication::aboutToQuit,
                     g_service, &MonitoringService::stop);

    g_service->start();
    reportStatus(SERVICE_RUNNING);

    g_app->exec();

    g_service->stop();
    delete g_service; g_service = nullptr;
    delete g_app;     g_app     = nullptr;

    reportStatus(SERVICE_STOPPED);
}

#endif // Q_OS_WIN

// ============================================================
// main
// ============================================================
int main(int argc, char *argv[])
{
    // 1) Subcomandos CLI: --install, --status, --uninstall, ...
    if (hasSubcommand(argc, argv)) {
        QCoreApplication app(argc, argv);
        QCoreApplication::setOrganizationName(QStringLiteral("PingTool"));
        QCoreApplication::setApplicationName (QStringLiteral("PingTool"));
        QCoreApplication::setApplicationVersion(QStringLiteral("1.0"));
        return runSubcommand(app.arguments());
    }

#ifdef Q_OS_WIN
    // 2) Intentar como servicio Windows (SCM)
    SERVICE_TABLE_ENTRYW table[] = {
        { const_cast<LPWSTR>(L"PingToolService"),
         reinterpret_cast<LPSERVICE_MAIN_FUNCTIONW>(serviceMain) },
        { nullptr, nullptr }
    };

    if (StartServiceCtrlDispatcherW(table)) {
        // El SCM nos lanzó como servicio. StartServiceCtrlDispatcherW
        // bloquea hasta que el servicio se detiene y devuelve TRUE.
        return 0;
    }

    const DWORD err = GetLastError();
    if (err != ERROR_FAILED_SERVICE_CONTROLLER_CONNECT) {
        std::fprintf(stderr,
                     "StartServiceCtrlDispatcherW falló (error %lu).\n", err);
        return 1;
    }
    // ERROR_FAILED_SERVICE_CONTROLLER_CONNECT → no lo lanzó el SCM.
    // Caemos a modo consola (debug interactivo).
#endif

    // 3) Modo consola interactivo
    return runConsoleMode(argc, argv);
}