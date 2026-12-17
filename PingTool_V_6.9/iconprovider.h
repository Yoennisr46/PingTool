// iconprovider.h
#ifndef ICONPROVIDER_H
#define ICONPROVIDER_H

#include <QIcon>
#include <QColor>

// Proveedor centralizado de iconos.
//
// REGLA: solo se usan los SVG propios en :/icons/*.svg.
// No hay fallback al tema del sistema ni a QStyle::standardIcon.
// Si un recurso falta, se emite un qWarning y se devuelve QIcon() vacío
// (el widget quedará sin icono visible, sin ambigüedad).
//
// -----------------------------------------------------------------
// Tres variantes según el CONTEXTO donde se pinta el icono:
//
//   Icons::get()              →  widgets genéricos (QPushButton,
//                                QToolButton de la barra IZQUIERDA,
//                                headers, etc.).
//                                Tinte del tema; al hover/pressed NO
//                                se vuelve blanco.
//
//   Icons::getMenu()          →  ítems de menú (barra superior y menús
//                                contextuales).
//                                Tinte del tema; al resaltarse en QMenu
//                                sí se vuelve blanco.
//
//   Icons::getToolbarBadge()  →  QToolButton de la barra superior
//                                DERECHA. Fondo redondeado azul +
//                                símbolo blanco.
//
//   Icons::appIcon()          →  icono de la aplicación: ventana,
//                                taskbar, dock, Alt+Tab. Multi-resolución
//                                (16→512). Mismo diseño que el logo del
//                                login (network.svg con tinte del tema).
//                                En Windows se ve como icono de ventana;
//                                en Linux necesita además el .desktop
//                                file instalado (lo hace install.sh).
// -----------------------------------------------------------------
namespace Icons {

enum Id {
    // Navegación
    Back, Search,
    // Monitoreo
    PingStart, PingStop,
    // Alarmas
    MuteOne, UnmuteOne, MuteAll, UnmuteAll,
    // Archivo
    Save, Exit, Login,
    // Herramientas
    Settings, Map, Ping, Discover,
    History, DeleteHistory, Delete,
    Trace, Telnet, Ssh, Web,
    Managed, Unmanaged,
    // Ayuda
    Help, About,
    // Selección
    SelectAll, DeselectAll, Select,
    // Vista de mapa
    Refresh, Fit, ZoomIn, ZoomOut, Reset, SaveLayout,
    // Configuración
    Add, Password, Revert, Plug,
    // Marca
    Network
};

// ---------- Widgets genéricos ----------
QIcon get(Id id);
QIcon get(Id id, const QColor &tint);

// ---------- Ítems de menú ----------
QIcon getMenu(Id id);
QIcon getMenu(Id id, const QColor &tint);

// ---------- QToolButton de la barra superior DERECHA ----------
QIcon getToolbarBadge(Id id);
QIcon getToolbarBadge(Id id, const QColor &tint);

// ---------- Icono de la aplicación ----------
// Multi-resolución, mismo diseño que el logo del login (network.svg
// tintado con defaultIconColor()). Registra 16, 24, 32, 48, 64, 96,
// 128, 256 y 512 px.
//
// Uso:
//     app.setWindowIcon(Icons::appIcon());
//     setWindowIcon(Icons::appIcon());
QIcon appIcon();

// Icono sin tintar (color original del SVG). Para debug.
QIcon getRaw(Id id);

// Recorre todos los IDs y avisa por qWarning de los SVG que falten.
void printMissingResources();

} // namespace Icons

#endif // ICONPROVIDER_H