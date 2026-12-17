// servicecontrol.h
#ifndef SERVICECONTROL_H
#define SERVICECONTROL_H

#include <QString>

// Instalación / control del servicio del sistema (pingtool_service)
// desde línea de comandos.
//
// Linux/macOS: unidad systemd → /etc/systemd/system/pingtool.service
// Windows    : servicio Win32 nativo (CreateServiceW + SERVICE_AUTO_START
//              con delayed auto-start). Aparece en services.msc como
//              "PingTool Monitoring Service".
//
// IMPORTANTE: este servicio está pensado para ejecutarse EXCLUSIVAMENTE
// en el servidor de base de datos. Su misión es mantener actualizado el
// estado de los equipos en la BD mientras ningún cliente tiene PingTool
// abierto. Instalarlo en un cliente no aporta nada y duplica tráfico.
namespace ServiceControl {

enum Status {
    Running      = 0,
    Stopped      = 1,
    NotInstalled = 2,
    Unknown      = 3
};

// Ruta absoluta al ejecutable pingtool_service (junto a PingTool).
QString executablePath();

// Nombre lógico del servicio/tarea.
QString unitName();

// Consulta el estado. `detail` recibe un texto descriptivo con el estado
// real del gestor (systemctl / SCM) y una pista de diagnóstico si falló.
Status queryStatus(QString *detail = nullptr);

// Salida por stdout: "running" / "stopped" / "not-installed" / "unknown"
// Código de salida: 0=running, 1=stopped, 2=not-installed, 3=unknown
int printStatus();

// Devuelven 0 si todo fue bien, != 0 en caso de error.
// Si fallan, `lastError()` describe el problema con detalle.
int install();
int uninstall();
int start();
int stop();

// Última descripción de error tras un install/uninstall/start/stop fallido.
// La GUI la muestra en un QMessageBox en lugar del genérico
// "Operación completada".
QString lastError();

} // namespace ServiceControl

#endif // SERVICECONTROL_H