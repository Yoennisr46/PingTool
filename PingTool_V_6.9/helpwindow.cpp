// helpwindow.cpp
#include "helpwindow.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QPushButton>
#include <QLabel>
#include <QTextBrowser>
#include <QShortcut>
#include <QGuiApplication>
#include <QScreen>
#include <QUrl>
#include <QTextCursor>
#include <QIcon>
#include <QApplication>
#include <QDesktopServices>

HelpWindow::HelpWindow(QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(tr("Ayuda — PingTool"));
    setWindowFlags(windowFlags() & ~Qt::WindowContextHelpButtonHint);
    setModal(false);

    const int kPrefW = 960;
    const int kPrefH = 720;
    const int kMinW  = 520;
    const int kMinH  = 380;

    int w = kPrefW, h = kPrefH;
    if (auto *screen = QGuiApplication::primaryScreen()) {
        const QRect avail = screen->availableGeometry();
        w = qMin(kPrefW, int(avail.width()  * 0.9));
        h = qMin(kPrefH, int(avail.height() * 0.9));
    }
    resize(qMax(w, kMinW), qMax(h, kMinH));
    setMinimumSize(kMinW, kMinH);

    auto *mainLay = new QVBoxLayout(this);
    mainLay->setContentsMargins(8, 8, 8, 8);
    mainLay->setSpacing(6);

    auto *searchLay = new QHBoxLayout();
    searchLay->setSpacing(6);

    auto *searchIcon = new QLabel(this);
    searchIcon->setPixmap(QIcon(":/images/search.png").pixmap(18, 18));

    m_search = new QLineEdit(this);
    m_search->setPlaceholderText(
        tr("Buscar en el manual… (Ctrl+F, Enter = siguiente)"));
    m_search->setClearButtonEnabled(true);

    m_prevBtn = new QPushButton(tr("◀ Anterior"), this);
    m_nextBtn = new QPushButton(tr("Siguiente ▶"), this);
    auto *btnClose = new QPushButton(tr("Cerrar"), this);

    searchLay->addWidget(searchIcon);
    searchLay->addWidget(m_search, 1);
    searchLay->addWidget(m_prevBtn);
    searchLay->addWidget(m_nextBtn);
    searchLay->addWidget(btnClose);
    mainLay->addLayout(searchLay);

    m_browser = new QTextBrowser(this);
    m_browser->setOpenLinks(false);
    m_browser->setOpenExternalLinks(true);
    m_browser->setHtml(manualHtml());
    m_browser->setStyleSheet("QTextBrowser { background: #ffffff; padding: 12px; }");
    m_browser->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    mainLay->addWidget(m_browser, 1);

    connect(m_search, &QLineEdit::textChanged,
            this, &HelpWindow::onSearchTextChanged);
    connect(m_search, &QLineEdit::returnPressed,
            this, &HelpWindow::onFindNext);
    connect(m_nextBtn, &QPushButton::clicked, this, &HelpWindow::onFindNext);
    connect(m_prevBtn, &QPushButton::clicked, this, &HelpWindow::onFindPrevious);
    connect(m_browser, &QTextBrowser::anchorClicked,
            this, &HelpWindow::onAnchorClicked);
    connect(btnClose, &QPushButton::clicked, this, &QDialog::accept);

    auto *scFind = new QShortcut(QKeySequence::Find, this);
    connect(scFind, &QShortcut::activated, this, [this]() {
        m_search->setFocus();
        m_search->selectAll();
    });

    auto *scEsc = new QShortcut(QKeySequence(Qt::Key_Escape), this);
    connect(scEsc, &QShortcut::activated, this, &QDialog::accept);

    if (auto *screen = QGuiApplication::primaryScreen()) {
        const QRect sg = screen->availableGeometry();
        move(sg.center() - frameGeometry().center() + pos());
    }

    m_search->setFocus();
}

void HelpWindow::onSearchTextChanged(const QString &text)
{
    if (text.trimmed().isEmpty()) {
        m_browser->moveCursor(QTextCursor::Start);
    } else {
        m_browser->find(text, QTextDocument::FindFlags());
    }
}

void HelpWindow::onFindNext()
{
    const QString text = m_search->text();
    if (text.isEmpty()) return;
    if (!m_browser->find(text, QTextDocument::FindFlags()))
        m_browser->moveCursor(QTextCursor::Start);
}

void HelpWindow::onFindPrevious()
{
    const QString text = m_search->text();
    if (text.isEmpty()) return;
    if (!m_browser->find(text, QTextDocument::FindBackward))
        m_browser->moveCursor(QTextCursor::End);
}

void HelpWindow::onAnchorClicked(const QUrl &url)
{
    if (url.scheme().isEmpty() && !url.fragment().isEmpty()) {
        m_browser->scrollToAnchor(url.fragment());
    } else {
        QDesktopServices::openUrl(url);
    }
}

// ============================================================
// HTML del manual
// ------------------------------------------------------------
// Cambios respecto a la versión anterior:
//   1. §3.1 NUEVA      → Arranque sin conexión (WaitingConnectionDialog).
//   2. §4.3 ACTUALIZADA → LED multi-modo (líder / conexión / reloj).
//   3. §5 REESCRITA    → Búsqueda persistente entre refrescos.
//   4. §13 AMPLIADA    → Liderazgo conservado durante caídas.
//   5. §14 NUEVA       → Pérdida de conexión a la BD (banner, retry,
//                        auto-recuperación, reanudación del monitoreo).
//   6. Reenumeración   → 14→15 atajos · 15→16 problemas ·
//                        16→17 migraciones · 17→18 settings ·
//                        18→19 instalación · 19→20 autor.
//   7. §16.12–16.15    → Errores típicos de pérdida de conexión.
//   8. Índice          → sincronizado con la nueva numeración.
// ============================================================
QString HelpWindow::manualHtml()
{
    return QStringLiteral(R"HTML(<!DOCTYPE html>
<html>
<head>
<meta charset="utf-8"/>
<style>
body {
    font-family: "Segoe UI", "Roboto", "Noto Sans", sans-serif;
    font-size: 10pt;
    color: #2c3e50;
    line-height: 1.5;
    padding: 4px 12px 24px 12px;
}
h1 {
    color: #1f2d3d;
    border-bottom: 3px solid #3498db;
    padding-bottom: 6px;
    font-size: 18pt;
}
h2 {
    color: #2980b9;
    margin-top: 26px;
    font-size: 13.5pt;
    border-left: 4px solid #3498db;
    padding-left: 10px;
}
h3 {
    color: #34495e;
    margin-top: 18px;
    font-size: 11.5pt;
}
h4 {
    color: #4a6272;
    margin-top: 14px;
    font-size: 10.5pt;
}
code, kbd {
    background: #ecf0f1;
    padding: 1px 6px;
    border-radius: 3px;
    font-family: "Consolas", "Monaco", monospace;
    font-size: 9pt;
    color: #c0392b;
}
kbd {
    border: 1px solid #bdc3c7;
    border-bottom-width: 2px;
    color: #2c3e50;
}
table {
    border-collapse: collapse;
    margin: 10px 0;
    width: 100%;
}
th, td {
    border: 1px solid #d0d9e2;
    padding: 7px 12px;
    text-align: left;
    vertical-align: top;
}
th { background: #ecf0f1; font-weight: 600; }
tr:nth-child(even) td { background: #f9fbfc; }
.note {
    background: #e8f4fc;
    border-left: 4px solid #3498db;
    padding: 10px 14px;
    margin: 12px 0;
    border-radius: 0 4px 4px 0;
}
.warn {
    background: #fef5e7;
    border-left: 4px solid #f39c12;
    padding: 10px 14px;
    margin: 12px 0;
    border-radius: 0 4px 4px 0;
}
.danger {
    background: #fdedec;
    border-left: 4px solid #e74c3c;
    padding: 10px 14px;
    margin: 12px 0;
    border-radius: 0 4px 4px 0;
}
.ok {
    background: #eafaf1;
    border-left: 4px solid #27ae60;
    padding: 10px 14px;
    margin: 12px 0;
    border-radius: 0 4px 4px 0;
}
.toc {
    background: #f8f9fa;
    border: 1px solid #d0d9e2;
    padding: 12px 20px;
    border-radius: 6px;
    margin: 16px 0;
}
.toc ol { margin: 6px 0; padding-left: 22px; }
.toc li { margin: 3px 0; }
a { color: #2980b9; text-decoration: none; }
a:hover { text-decoration: underline; }
.back { text-align: right; font-size: 9pt; margin-top: 6px; }
.shortcut-table td:first-child { width: 220px; }
</style>
</head>
<body>

<h1>PingTool — Manual de usuario</h1>

<div class="toc">
<strong>Índice de contenidos</strong>
<ol>
<li><a href="#intro">Introducción</a></li>
<li><a href="#requisitos">Requisitos del sistema</a></li>
<li><a href="#primeros-pasos">Primeros pasos</a></li>
<li><a href="#vista-principal">Vista principal</a></li>
<li><a href="#busqueda">Búsqueda y filtrado</a></li>
<li><a href="#menu-contextual">Menú contextual de la tabla</a></li>
<li><a href="#escaneo">Escaneo de red</a></li>
<li><a href="#mapa">Mapa de dispositivos</a></li>
<li><a href="#configuracion">Configuración (administradores)</a></li>
<li><a href="#apariencia">Apariencia y temas</a></li>
<li><a href="#usuarios">Gestión de usuarios</a></li>
<li><a href="#alarmas">Alarmas y notificaciones</a></li>
<li><a href="#multi-instancia">Uso multi‑instancia</a></li>
<li><a href="#sin-conexion">Pérdida de conexión a la base de datos</a></li>
<li><a href="#atajos">Atajos de teclado</a></li>
<li><a href="#problemas">Solución de problemas</a></li>
<li><a href="#migraciones">Migraciones automáticas de esquema</a></li>
<li><a href="#tabla-settings">Apéndice: tabla settings</a></li>
<li><a href="#instalacion">Instalación y modos de despliegue</a></li>
<li><a href="#autor">Acerca del autor</a></li>
</ol>
</div>

<!-- ===================================================== -->
<h2 id="intro">1. Introducción</h2>
<p>
<b>PingTool</b> es una aplicación de escritorio para monitorizar la
disponibilidad de dispositivos de red mediante <i>ping</i> ICMP periódico.
Permite registrar equipos por dirección IP, detectar cuándo caen y cuándo
vuelven a estar en línea, mantener un historial de cambios de estado y
avisar mediante alarma sonora cuando un dispositivo deja de responder.
</p>
<p>
Además incluye un <b>escáner de red</b> para descubrir dispositivos en un
rango de IP, un <b>mapa visual</b> de las dependencias entre equipos, un
panel de <b>configuración</b> para administradores con gestión de usuarios,
temporizadores y base de datos, un sistema de <b>respaldos automáticos
y manuales</b> de la propia base de datos, y un <b>monitor de conexión
a BD</b> que se auto‑recupera de caídas de red sin intervención del
usuario.
</p>
<div class="back"><a href="#">↑ Volver al índice</a></div>

<!-- ===================================================== -->
<h2 id="requisitos">2. Requisitos del sistema</h2>
<table>
<tr><th>Componente</th><th>Requisito</th></tr>
<tr><td>Sistema operativo</td><td>Windows 10/11, Linux (x86_64) o macOS</td></tr>
<tr><td>Qt</td><td>Qt 6.x (compilado con Qt 6.9.3 o superior)</td></tr>
<tr><td>Red</td><td>ICMP (ping) permitido hacia los equipos destino</td></tr>
<tr><td>Permisos</td><td>En Linux, el binario <code>ping</code> debe tener <code>CAP_NET_RAW</code> o setuid root</td></tr>
<tr><td>Base de datos</td><td>SQLite local (por defecto) o servidor MySQL/MariaDB/PostgreSQL</td></tr>
<tr><td>Respaldos (BD remota)</td><td><code>mysqldump</code> o <code>pg_dump</code> en el equipo de PingTool</td></tr>
</table>
<div class="note">
<b>Nota:</b> en distribuciones Linux modernas, el binario <code>ping</code>
ya viene con los permisos correctos (<code>cap_net_raw+ep</code>). Si no es
el caso, consulte la sección <a href="#problemas">Solución de problemas</a>.
</div>
<div class="back"><a href="#">↑ Volver al índice</a></div>

<!-- ===================================================== -->
<h2 id="primeros-pasos">3. Primeros pasos</h2>

<h3>3.1. Arranque sin conexión a la base de datos</h3>
<p>
Antes de mostrar la pantalla de login, PingTool comprueba que la base
de datos configurada responde. Si no lo hace, aparece un diálogo
bloqueante:
</p>
<pre><code>No se puede conectar a la base de datos
Destino: QMYSQL://pingtool_user@10.0.0.5:3306/pingtool
Reintentando… (intento 3)

[Usar SQLite local]                    [Cancelar]</code></pre>

<table>
<tr><th>Opción</th><th>Comportamiento</th></tr>
<tr>
    <td><b>Esperar (implícito)</b></td>
    <td>El diálogo reintenta la conexión cada <b>3 s</b> en segundo plano.
        En cuanto responde, se cierra y aparece el login normal.
        El contador “intento N” indica cuántos reintentos han fallado.</td>
</tr>
<tr>
    <td><b>Usar SQLite local</b></td>
    <td>Cambia la configuración a <code>SQLite local</code> y arranca
        con una base de datos embebida (<code>database.db</code>).
        <b>Antes</b> guarda la configuración remota anterior en
        <code>~/.config/PingTool/PingTool.remote.bak</code>
        (<code>%APPDATA%\PingTool\PingTool.remote.bak</code> en Windows),
        por si quiere restaurarla después desde
        <b>Configuración → General → Base de datos</b>.</td>
</tr>
<tr>
    <td><b>Cancelar</b></td>
    <td>Cierra PingTool sin arrancar. Útil cuando sabe que el servidor
        está apagado y no quiere crear una BD local vacía.</td>
</tr>
</table>

<div class="warn">
<b>Importante:</b> si elige <i>Usar SQLite local</i>, la aplicación
trabajará con datos <b>locales</b> hasta que vuelva a configurar la
conexión remota. Los dispositivos, historial y usuarios del servidor
remoto <b>no se sincronizan</b> con la BD local.
</div>

<h3>3.2. Inicio de sesión</h3>
<p>Al abrir PingTool se muestra la ventana de login:</p>
<ul>
<li><b>Usuario:</b> nombre de usuario registrado en la BD.</li>
<li><b>Contraseña:</b> se almacena como hash SHA‑256 en la base de datos.</li>
<li><b>Acceder</b> o <kbd>Enter</kbd> inicia la sesión.</li>
<li><kbd>Esc</kbd> cierra la aplicación.</li>
</ul>
<div class="warn">
Tras <b>3 intentos fallidos</b> consecutivos, la aplicación se cierra
automáticamente por seguridad.
</div>
<p>
Credenciales por defecto en una instalación nueva:
</p>
<table class="shortcut-table">
<tr><th>Usuario</th><th>Contraseña</th><th>Nivel</th></tr>
<tr><td><code>admin</code></td><td><code>admin</code></td><td>Administrador (3)</td></tr>
</table>
<div class="danger">
<b>Importante:</b> cambie la contraseña del usuario <code>admin</code>
en el primer inicio desde <b>Herramientas → Configuración → Usuarios</b>.
</div>

<h3>3.3. Niveles de privilegio</h3>
<table>
<tr><th>Nivel</th><th>Nombre</th><th>Permisos</th></tr>
<tr><td>1</td><td>Usuario común</td><td>Ver la tabla y lanzar acciones sobre dispositivos (ping, ssh, telnet, web).</td></tr>
<tr><td>2</td><td>Operador</td><td>Todo lo anterior + gestión de alarmas.</td></tr>
<tr><td>3</td><td>Administrador</td><td>Todo + Configuración completa (usuarios, timers, equipos, BD, respaldos).</td></tr>
</table>
<div class="back"><a href="#">↑ Volver al índice</a></div>

<!-- ===================================================== -->
<h2 id="vista-principal">4. Vista principal</h2>
<p>La ventana principal se organiza en tres zonas:</p>

<h3>4.1. Barra superior</h3>
<p>Contiene los siguientes controles, de izquierda a derecha:</p>
<table class="shortcut-table">
<tr><th>Botón</th><th>Función</th></tr>
<tr><td>◀ Atrás</td><td>Vuelve a la tabla de equipos desde cualquier vista (historial, escaneo, ping, traceroute, terminal).</td></tr>
<tr><td><b>LED multi‑modo</b></td><td>Indicador animado que alterna cada <b>4 s</b> entre <i>MÁSTER/ESPERA</i>, <i>CONECTADO/SIN CONEXIÓN</i> y <i>reloj HH:MM:SS</i>. Ver <a href="#vista-principal-led">§4.3</a>.</td></tr>
<tr><td>Campo «buscar…»</td><td>Filtra la tabla por texto (IP, descripción, estado…). Ver <a href="#busqueda">§5</a>.</td></tr>
<tr><td>🔍 Buscar</td><td>Ejecuta la búsqueda.</td></tr>
<tr><td>↶ Iniciar ping</td><td>Arranca el ciclo de monitoreo (solo el líder de la instancia).</td></tr>
<tr><td>⏹ Detener ping</td><td>Detiene el monitoreo en curso.</td></tr>
<tr><td>🔈 Silenciar seleccionadas</td><td>Silencia las alarmas de las filas con checkbox marcado.</td></tr>
<tr><td>🔊 Activar seleccionadas</td><td>Reactiva las alarmas de las filas con checkbox marcado.</td></tr>
<tr><td>🔔 Silenciar todas</td><td>Silencia globalmente todas las alarmas presentes y futuras.</td></tr>
<tr><td>🔕 Reactivar todas</td><td>Reactiva las alarmas globales.</td></tr>
<tr><td>💾 Guardar</td><td>Fuerza una actualización de la lista (no siempre visible).</td></tr>
<tr><td>⚙ Configuración</td><td>Abre el panel de administración (nivel 3).</td></tr>
<tr><td>🚪 Salir</td><td>Cierra la aplicación con confirmación.</td></tr>
</table>

<h3>4.2. Tabla de equipos</h3>
<p>La tabla principal muestra una fila por dispositivo con las siguientes columnas:</p>
<table>
<tr><th>Columna</th><th>Descripción</th></tr>
<tr><td>☑ (checkbox)</td><td>Selección para acciones masivas (silenciar / activar alarmas).</td></tr>
<tr><td>Fecha/hora online</td><td>Última vez que el dispositivo respondió al ping.</td></tr>
<tr><td>Tiempo total online</td><td>Tiempo acumulado en estado activo desde el último cambio.</td></tr>
<tr><td>Fecha/hora offline</td><td>Última vez que dejó de responder.</td></tr>
<tr><td>Tiempo total offline</td><td>Tiempo acumulado caído desde el último cambio.</td></tr>
<tr><td>Dirección IP</td><td>IP del dispositivo (en fuente monoespaciada).</td></tr>
<tr><td>Descripción</td><td>Nombre o descripción libre del dispositivo.</td></tr>
<tr><td>Estado actual</td><td>Dispositivo activo (verde) / inalcanzable (rojo) / sin gestionar (gris).</td></tr>
<tr><td>Estado administrativo</td><td>Administrado / No administrado (oculto por defecto).</td></tr>
<tr><td>Estado de alarma</td><td>Alarma activa / Alarma desactivada / vacío.</td></tr>
</table>
<p>
Las columnas <code>id</code>, <code>administrado</code>,
<code>alarmsound</code>, <code>parentId</code>, <code>mapX</code>,
<code>mapY</code> y <code>mapIcon</code> están <b>ocultas</b> por
diseño. Su visibilidad y el orden de las columnas se conservan aunque
la tabla se recargue (F5, auto‑refresh, reconexión).
</p>

<h3 id="vista-principal-led">4.3. LED multi‑modo de la barra superior</h3>
<p>
Entre el botón <i>Atrás</i> y el campo de búsqueda hay un indicador
tipo LED con <b>pulso animado</b> que alterna automáticamente cada
<b>4 s</b> entre tres modos:
</p>

<table>
<tr><th>Modo</th><th>Texto</th><th>Significado</th></tr>
<tr>
    <td rowspan="2"><b>Liderazgo</b></td>
    <td><span style="color:#27ae60;">●</span> <b>MÁSTER</b></td>
    <td>Esta instancia monitorea la red y reproduce las alarmas.</td>
</tr>
<tr>
    <td><span style="color:#f39c12;">○</span> <b>ESPERA</b></td>
    <td>Otra instancia es el líder. Esta ventana es de solo lectura.</td>
</tr>
<tr>
    <td rowspan="2"><b>Conexión</b></td>
    <td><span style="color:#27ae60;">●</span> <b>CONECTADO</b></td>
    <td>La base de datos responde con normalidad.</td>
</tr>
<tr>
    <td><span style="color:#e74c3c;">⚠</span> <b>SIN CONEXIÓN</b></td>
    <td>Se ha perdido la conexión con la BD. Ver <a href="#sin-conexion">§14</a>.</td>
</tr>
<tr>
    <td><b>Reloj</b></td>
    <td><span style="color:#40c8ff;">●</span> <b>HH:MM:SS</b></td>
    <td>Hora local del equipo, actualizada cada segundo.</td>
</tr>
</table>

<div class="note">
El glifo inicial (●/○/⚠) <b>parpadea</b> con el pulso del LED; el texto
permanece a plena intensidad para que se lea bien en cualquier tema.
El tooltip del LED resume el estado actual (líder, conexión) al pasar
el ratón por encima.
</div>

<h3>4.4. Barra de estado</h3>
<p>Muestra información permanente:</p>
<ul>
<li><b>Progreso del ping</b> (barra) — avance del ciclo actual.
    <b>Durante una caída de BD el countdown se pausa automáticamente</b>.</li>
<li><b>Total de dispositivos caídos</b> — contador en vivo.</li>
<li><b>Cuenta regresiva</b> — segundos restantes hasta el siguiente ciclo.</li>
<li><b>Usuario logueado</b> — nombre completo del usuario.</li>
<li><b>Monitoreo No</b> — número del ciclo actual.</li>
</ul>
<div class="back"><a href="#">↑ Volver al índice</a></div>

<!-- ===================================================== -->
<h2 id="busqueda">5. Búsqueda y filtrado (persistente)</h2>
<p>
Escriba en el campo <i>«buscar…»</i> de la barra superior y pulse
<kbd>Enter</kbd> o el botón de la lupa. PingTool busca el término en
<b>todas las columnas visibles</b> de la tabla y resalta las filas
que coinciden.
</p>

<h3>5.1. Búsqueda multi‑término (AND)</h3>
<p>
Si escribe varios términos separados por espacios, la fila debe
contener <b>todos</b> ellos. Ejemplos:
</p>
<ul>
<li><code>192.168 activo</code> → solo dispositivos que tengan
    <i>192.168</i> en su IP y <i>activo</i> en su estado.</li>
<li><code>router caído</code> → dispositivos caídos cuya descripción
    contenga <i>router</i>.</li>
</ul>

<h3>5.2. Comportamiento persistente</h3>
<div class="ok">
<b>La búsqueda persiste entre refrescos.</b> Si la tabla se actualiza
(F5, auto‑refresh, refresco tras aplicar configuración, reconexión
tras una caída de BD), PingTool <b>re‑evalúa</b> el término contra los
datos frescos y <b>vuelve a resaltar</b> las coincidencias actuales.
Si entretanto apareció un dispositivo nuevo que cumple el criterio,
se resaltará también.
</div>

<table>
<tr><th>Elemento visual</th><th>Significado</th></tr>
<tr>
    <td>Fondo <b>amarillo translúcido</b></td>
    <td>La fila coincide con la búsqueda actual. El color del texto
        se mantiene (verde / rojo / gris según el estado del equipo).</td>
</tr>
<tr>
    <td><b>Selección azul</b> (Ctrl+C, clic)</td>
    <td>Selección normal del usuario. Independiente del resaltado
        amarillo.</td>
</tr>
<tr>
    <td><b>Mensaje en barra de estado</b></td>
    <td>“N coincidencia(s) para: <i>término</i>” o
        “Sin coincidencias para: <i>término</i>”.</td>
</tr>
</table>

<h3>5.3. Cómo terminar la búsqueda</h3>
<p>La búsqueda permanece activa hasta que:</p>
<ul>
<li>Haga <b>clic izquierdo</b> en cualquier celda de la tabla
    (excepto en el <b>checkbox</b> de la columna de selección).</li>
<li>Edite el texto del buscador de forma que difiera del término
    activo.</li>
<li>Pulse <kbd>Esc</kbd> dentro del campo de búsqueda (limpia texto
    y resaltado).</li>
<li>Pulse <b>Atrás</b> para volver a la tabla desde otra vista.</li>
</ul>
<div class="note">
Hacer clic en el <b>checkbox</b> de una fila <b>no</b> termina la
búsqueda: está pensado para marcar filas para acciones masivas sin
perder el resaltado.
</div>
<div class="back"><a href="#">↑ Volver al índice</a></div>

<!-- ===================================================== -->
<h2 id="menu-contextual">6. Menú contextual de la tabla</h2>
<p>
Haga <b>clic derecho</b> sobre cualquier fila de la tabla principal para
abrir el menú con las acciones disponibles para ese dispositivo:
</p>
<table>
<tr><th>Acción</th><th>Descripción</th></tr>
<tr><td>Realizar ping</td><td>Abre una consola con ping continuo a la IP seleccionada.</td></tr>
<tr><td>Trazar ruta</td><td>Ejecuta <code>tracert</code> (Windows) o <code>tracepath</code> (Linux) hacia la IP.</td></tr>
<tr><td>Ver historial del dispositivo</td><td>Muestra los cambios de estado registrados para esa IP.</td></tr>
<tr><td>Conectarse por telnet</td><td>Lanza el cliente Telnet (MobaXterm o HyperTerminal en Windows; terminal del sistema en Linux).</td></tr>
<tr><td>Conectarse por SSH</td><td>Abre sesión SSH en el terminal preferido (usuario opcional).</td></tr>
<tr><td>Conectarse por Web</td><td>Abre <code>http://&lt;ip&gt;</code> en el navegador del sistema.</td></tr>
<tr><td>Desactivar esta alarma</td><td>Silencia solo este dispositivo.</td></tr>
<tr><td>Activar alarma</td><td>Reactiva solo este dispositivo.</td></tr>
<tr><td>Gestionar este dispositivo</td><td>Lo incluye en el ciclo de monitoreo (nivel 3).</td></tr>
<tr><td>No gestionar este dispositivo</td><td>Lo excluye del monitoreo (nivel 3).</td></tr>
<tr><td>Submenú «Selección»</td><td>Seleccionar todos / solo alarmas activas / solo silenciados / deseleccionar.</td></tr>
</table>
<div class="note">
También puede abrir el menú de selección masiva haciendo <b>clic derecho
sobre la cabecera de la tabla</b>.
</div>
<div class="back"><a href="#">↑ Volver al índice</a></div>

<!-- ===================================================== -->
<h2 id="escaneo">7. Escaneo de red</h2>
<p>
Acceda con <b>Herramientas → Descubrir rango IP</b>.
</p>

<h3>7.1. Configurar el rango</h3>
<ul>
<li><b>IP inicial</b> y <b>IP final</b> — formato <code>A.B.C.D</code>.</li>
<li>Pulse <b>Escanear</b> (o <kbd>Enter</kbd> sobre cualquiera de los campos).</li>
<li>Máximo soportado: <b>65 536 direcciones</b> (una red <code>/16</code>).</li>
</ul>

<h3>7.2. Interpretación de resultados</h3>
<p>Cada IP aparece en una fila con tres columnas:</p>
<table>
<tr><th>Columna</th><th>Significado</th></tr>
<tr><td>Checkbox</td><td>Selecciona la IP para insertarla en la BD.</td></tr>
<tr><td>Dirección IP</td><td>IP escaneada.</td></tr>
<tr><td>Estado</td><td><code>Online</code> si respondió al ping, <code>Offline</code> si no.</td></tr>
</table>
<p>
Mientras el escaneo está en curso, la barra de estado inferior muestra el
progreso. El escaneo continúa en segundo plano aunque navegue a otra vista;
al volver, el estado se restaura.
</p>

<h3>7.3. Inserción de dispositivos</h3>
<p>
Haga <b>clic derecho</b> sobre la tabla de resultados para abrir el menú
de selección masiva:
</p>
<table>
<tr><th>Opción</th><th>Selecciona…</th></tr>
<tr><td>Seleccionar todos</td><td>Todas las IPs del escaneo.</td></tr>
<tr><td>Seleccionar todos los online</td><td>Solo las que respondieron al ping.</td></tr>
<tr><td>Seleccionar online que no están en BD</td><td>IPs nuevas y activas (recomendado para dar de alta).</td></tr>
<tr><td>Seleccionar todos los nuevos (no en BD)</td><td>Todas las IPs nuevas, estén online u offline.</td></tr>
<tr><td>Deseleccionar todos</td><td>Limpia la selección.</td></tr>
</table>
<p>
Con las IPs deseadas marcadas, pulse <b>Insertar</b> para añadirlas a la
tabla <code>equipos</code>.
</p>
<div class="warn">
La inserción masiva crea los dispositivos con descripción
«Dispositivo nuevo» y estado administrativo «Dispositivo administrado».
Edítelos desde <b>Configuración → Dispositivos</b> para ponerles un
nombre descriptivo.
</div>

<h3>7.4. Inserción manual</h3>
<p>
En el mismo panel de escaneo, el bloque «Insertar en la base de datos»
permite dar de alta un dispositivo introduciendo IP, descripción y
estado administrativo, sin necesidad de escanear.
</p>
<div class="note">
<b>Restricción:</b> la inserción de equipos (manual o desde el escaneo)
solo está permitida a usuarios con <b>nivel 3</b> (administrador).
Los usuarios de nivel 1 y 2 pueden escanear la red pero no dar de alta
dispositivos.
</div>
<div class="back"><a href="#">↑ Volver al índice</a></div>

<!-- ===================================================== -->
<h2 id="mapa">8. Mapa de dispositivos</h2>
<p>
Acceda con <b>Herramientas → Mapa de dispositivos…</b>.
</p>
<p>
El mapa representa gráficamente los dispositivos registrados y sus
dependencias (si están definidas mediante la columna <code>parentId</code>).
</p>

<h3>8.1. Símbolos</h3>
<table>
<tr><th>Elemento</th><th>Significado</th></tr>
<tr><td>Círculo verde</td><td>Dispositivo activo.</td></tr>
<tr><td>Círculo rojo</td><td>Dispositivo inalcanzable.</td></tr>
<tr><td>Círculo gris</td><td>Dispositivo sin gestionar.</td></tr>
<tr><td>Círculo gris claro</td><td>Sin estado registrado (aún no monitoreado).</td></tr>
<tr><td>Anillo rojo exterior</td><td>Alarma activa.</td></tr>
<tr><td>Borde discontinuo azul</td><td>Dispositivo no administrado.</td></tr>
<tr><td>Arista curva</td><td>Relación padre → hijo (dependencia).</td></tr>
</table>

<h3>8.2. Interacción</h3>
<ul>
<li><b>Doble clic</b> sobre un nodo → selecciona esa fila en la tabla principal.</li>
<li><b>Clic derecho</b> sobre un nodo → menú con acciones de conexión (ping, traceroute, historial, telnet, SSH, web).</li>
<li><b>Arrastrar sobre el fondo</b> → selección múltiple por rectángulo.</li>
<li><b>Ctrl+A</b> → seleccionar todos los nodos.</li>
<li><b>Esc</b> → limpiar la selección.</li>
<li><b>Space (mantener)</b> → pan temporal (mano abierta).</li>
<li><b>Rueda + Ctrl</b> o botones ➕ / ➖ → zoom.</li>
<li><b>Ajustar a la vista</b> → encuadra todos los nodos.</li>
<li><b>Hover</b> sobre un nodo → tooltip con IP, descripción, estado y alarma.</li>
</ul>

<h3>8.3. Crear dependencias</h3>
<p>
En <b>Configuración → Dispositivos</b>, rellene la columna
<code>parentId</code> con el <code>id</code> del equipo del que depende
cada dispositivo. Al abrir el mapa aparecerá la arista correspondiente.
También puede crearse la dependencia visualmente con
<b>clic derecho sobre un nodo → Conectar con otro nodo…</b> en modo edición.
</p>
<div class="back"><a href="#">↑ Volver al índice</a></div>

<!-- ===================================================== -->
<h2 id="configuracion">9. Configuración (administradores)</h2>
<p>
Acceda con <b>Herramientas → Configuración</b> (solo nivel 3).
</p>

<h3>9.1. Pestaña «Dispositivos (Equipos)»</h3>
<table>
<tr><th>Botón</th><th>Acción</th></tr>
<tr><td>➕ Agregar fila</td><td>Añade una fila vacía editable.</td></tr>
<tr><td>🗑 Eliminar fila</td><td>Marca las filas seleccionadas para borrar.</td></tr>
<tr><td>↶ Descartar</td><td>Revierte cambios no guardados.</td></tr>
<tr><td>💾 Guardar cambios</td><td>Hace commit a la base de datos.</td></tr>
</table>

<h3>9.2. Pestaña «Temporizadores»</h3>
<p>
Permite editar el intervalo entre ciclos de ping
(<code>restartTimer</code>). El valor está en segundos.
</p>

<h3>9.3. Pestaña «Usuarios»</h3>
<p>Ver sección <a href="#usuarios">Gestión de usuarios</a>.</p>

<h3>9.4. Pestaña «Historial»</h3>
<p>
Muestra el historial completo. Permite eliminar filas seleccionadas
o purgar todo el historial.
</p>

<h3>9.5. Pestaña «General»</h3>
<table>
<tr><th>Grupo</th><th>Campos</th></tr>
<tr><td>Apariencia</td><td>Modo de tema: <i>Claro</i>, <i>Oscuro</i> o <i>Sistema</i> (ver <a href="#apariencia">sección 10</a>).</td></tr>
<tr><td>Alarma sonora</td><td>Archivo de audio (wav/mp3/ogg/flac) para la alarma global.</td></tr>
<tr><td>Terminal remota<br>(solo Windows)</td><td>MobaXterm o HyperTerminal como cliente preferido.</td></tr>
<tr><td>Base de datos</td><td>SQLite local o servidor remoto (MySQL/MariaDB/PostgreSQL). Botón «Probar conexión».</td></tr>
<tr><td>Mantenimiento</td><td>Reiniciar contador de monitoreos / Renovar base de datos (destructivo, con triple confirmación).</td></tr>
</table>
<div class="warn">
Los cambios en la conexión a la base de datos se aplican al reiniciar
PingTool. El resto de ajustes se guardan en la tabla
<a href="#tabla-settings"><code>settings</code></a>.
</div>

<h3>9.6. Pestaña «Respaldo»</h3>
<p>
La pestaña <b>Respaldo</b> permite generar copias de seguridad de la
base de datos de forma <b>manual</b> o <b>automática programada</b>.
Los respaldos se guardan en formato <code>.sql</code> (SQL plano
compatible con el motor correspondiente) y, opcionalmente, se
comprimen en <code>.zip</code>.
</p>

<h4>9.6.1. Respaldo manual</h4>
<ol>
<li>Abra <b>Herramientas → Configuración → Respaldo</b>.</li>
<li>En el grupo <b>Respaldo manual</b>, pulse
    <b>💾 Hacer backup ahora</b>.</li>
<li>El sistema genera el archivo y muestra la ruta completa en un
    diálogo de confirmación.</li>
<li>El archivo se guarda en el directorio configurado (o en el
    directorio por defecto si no se ha cambiado).</li>
</ol>
<div class="note">
<b>Formato del archivo:</b>
<code>pingtool_backup_YYYYMMDD_HHMMSS.sql</code>
(o <code>.zip</code> si la compresión está activa).
El <b>timestamp</b> garantiza que nunca se sobreescriba un backup
anterior. También puede lanzar el backup manual desde código con
<code>BackupManager::backupNow(db, dir, compress, &amp;error)</code>.
</div>

<h4>9.6.2. Respaldo automático programado</h4>
<table>
<tr><th>Campo</th><th>Descripción</th></tr>
<tr><td>Habilitar backup automático</td><td>Activa o desactiva el planificador.</td></tr>
<tr><td>Frecuencia</td><td><b>Diario</b> · <b>Semanal</b> · <b>Mensual</b> · <b>Deshabilitado</b>.</td></tr>
<tr><td>Hora de ejecución</td><td>Hora del día (0-23) en la que se ejecutará. Se recomienda una hora de baja actividad.</td></tr>
<tr><td>Día de la semana</td><td>Solo para frecuencia <i>Semanal</i>. Lunes a domingo.</td></tr>
<tr><td>Día del mes</td><td>Solo para frecuencia <i>Mensual</i>. Se limita a <b>1-28</b> para evitar problemas con meses cortos (febrero).</td></tr>
<tr><td>Conservar últimas</td><td>Número máximo de copias a mantener. Las más antiguas se eliminan automáticamente tras cada backup.</td></tr>
<tr><td>Comprimir en ZIP</td><td>Recomendado. Usa el compresor nativo del sistema (zip en Linux/macOS, bsdtar o PowerShell en Windows).</td></tr>
<tr><td>Directorio</td><td>Ruta donde se guardan las copias. Vacío = carpeta por defecto (ver abajo).</td></tr>
</table>

<div class="warn">
El backup automático <b>solo se ejecuta si PingTool está abierto</b>
(o el servicio de vigilancia está activo). Si el equipo está apagado
a la hora programada, el backup se ejecutará en cuanto se abra la
aplicación ese mismo día. Este comportamiento se controla con la clave
<code>backupLastRun</code>: no se ejecuta dos veces el mismo día.
</div>

<h4>9.6.3. Directorio por defecto</h4>
<ul>
<li><b>Linux:</b> <code>~/.local/share/PingTool/backups/</code></li>
<li><b>Windows:</b> <code>%LOCALAPPDATA%\PingTool\backups\</code></li>
</ul>

<h4>9.6.4. Motor de volcado por tipo de base de datos</h4>
<table>
<tr><th>Motor</th><th>Método de volcado</th></tr>
<tr><td>SQLite local</td><td>Dumper nativo propio (tablas + datos + índices + triggers + vistas)</td></tr>
<tr><td>MySQL / MariaDB</td><td><code>mysqldump --single-transaction --routines --triggers</code></td></tr>
<tr><td>PostgreSQL</td><td><code>pg_dump --no-owner --no-privileges --format=plain</code></td></tr>
</table>
<div class="warn">
Para bases de datos <b>remotas</b>, el sistema requiere que las
herramientas <code>mysqldump</code> / <code>pg_dump</code> estén
instaladas en el equipo donde corre PingTool. Si no están disponibles,
el backup fallará con un mensaje claro.
</div>

<h4>9.6.5. Restauración de un respaldo</h4>
<p>El archivo <code>.sql</code> generado se puede restaurar con las
herramientas estándar del motor:</p>
<pre><code># SQLite
sqlite3 database.db &lt; pingtool_backup_YYYYMMDD_HHMMSS.sql

# MySQL / MariaDB
mysql -u usuario -p base_de_datos &lt; pingtool_backup_YYYYMMDD_HHMMSS.sql

# PostgreSQL
psql -U usuario -d base_de_datos -f pingtool_backup_YYYYMMDD_HHMMSS.sql</code></pre>
<div class="danger">
<b>Precaución:</b> el script de restauración incluye <code>DROP TABLE</code>
para las tablas existentes. Haga un backup del estado <b>actual</b> antes
de restaurar un backup antiguo, para poder revertir si es necesario.
</div>

<h4>9.6.6. Visualización del estado</h4>
<p>
La pestaña muestra en la parte inferior:
</p>
<ul>
<li><b>Último backup:</b> fecha/hora del último backup ejecutado
    (manual o automático).</li>
<li><b>Directorio:</b> ruta absoluta donde se guardan las copias.</li>
<li><b>Copias a conservar:</b> límite configurado.</li>
</ul>

<h3>9.7. Pestaña «Servicio del sistema»</h3>
<p>
Permite instalar, desinstalar, arrancar y detener el servicio de
vigilancia (<code>pingtool_service</code>). Ver
<a href="#instalacion">§19 Instalación y modos de despliegue</a>.
</p>
<div class="back"><a href="#">↑ Volver al índice</a></div>

<!-- ===================================================== -->
<h2 id="apariencia">10. Apariencia y temas</h2>
<p>
PingTool incluye tres modos de tema que afectan a <b>toda la interfaz</b>
(ventanas, menús, tablas, botones, cuadros de diálogo y mensajes):
</p>

<table>
<tr><th>Modo</th><th>Descripción</th></tr>
<tr><td><b>Claro</b></td><td>Colores claros clásicos. Fondo blanco, cabeceras oscuras, acentos en azul.</td></tr>
<tr><td><b>Oscuro</b></td><td>Colores oscuros estilo IDE. Reduce la fatiga visual en entornos con poca luz.</td></tr>
<tr><td><b>Sistema</b><br>(automático)</td><td>Detecta automáticamente el esquema de color del sistema operativo
    (Windows 10/11, GNOME, KDE, etc.) y reacciona si el usuario lo cambia en el panel de control.</td></tr>
</table>

<h3>10.1. Cómo cambiar el tema</h3>
<ol>
<li>Abra <b>Herramientas → Configuración</b> (solo administradores).</li>
<li>Vaya a la pestaña <b>General</b>, grupo <b>Apariencia</b>.</li>
<li>Seleccione el modo en el desplegable <b>Modo de tema</b>.</li>
<li>El cambio se <b>previsualiza inmediatamente</b> en toda la interfaz.</li>
<li>Pulse <b>💾 Guardar configuración</b> para persistirlo en la base de datos.</li>
</ol>

<div class="note">
<b>Previsualización temporal:</b> si cambia el combo pero cierra la
ventana sin guardar, el tema se revierte automáticamente al último valor
persistido en la tabla <code>settings</code>.
</div>

<h3>10.2. Detección del sistema</h3>
<p>
En el modo <b>Sistema</b>, PingTool consulta la <i>preferencia de esquema
de color</i> del SO:
</p>
<ul>
<li><b>Windows 10/11:</b> <i>Configuración → Personalización → Colores → Elegir el color predeterminado</i> (Claro / Oscuro).</li>
<li><b>GNOME:</b> <i>Configuración → Apariencia → Estilo</i>.</li>
<li><b>KDE Plasma:</b> <i>Preferencias del sistema → Apariencia → Tema global</i>.</li>
<li><b>macOS:</b> <i>Preferencias del Sistema → General → Apariencia</i>.</li>
</ul>
<p>
Si el SO cambia de esquema mientras PingTool está abierto, el tema se
<b>actualiza automáticamente</b> sin necesidad de reiniciar.
</p>
<div class="warn">
Esta detección automática requiere Qt 6.5 o superior. En versiones
anteriores, el modo <i>Sistema</i> se comporta como <i>Claro</i>.
</div>

<h3>10.3. Persistencia</h3>
<p>
El modo elegido se guarda en la clave <code>themeMode</code> de la tabla
<a href="#tabla-settings"><code>settings</code></a>, con valor
<code>light</code>, <code>dark</code> o <code>system</code>. Se aplica en
el arranque antes incluso de mostrar el diálogo de login.
</p>
<div class="back"><a href="#">↑ Volver al índice</a></div>

<!-- ===================================================== -->
<h2 id="usuarios">11. Gestión de usuarios</h2>

<h3>11.1. Crear un usuario</h3>
<ol>
<li>Pulse <b>➕ Agregar usuario</b>.</li>
<li>Introduzca nombre de usuario (único).</li>
<li>Introduzca nombre completo (se muestra en la barra de estado).</li>
<li>Introduzca contraseña.</li>
<li>Seleccione nivel de privilegio (1, 2 o 3).</li>
</ol>

<h3>11.2. Cambiar contraseña</h3>
<div class="note">
El cambio de contraseña requiere <b>verificar la contraseña del
administrador actual</b> antes de permitir el cambio (estilo
<code>sudo</code>), y confirmar la nueva contraseña dos veces.
</div>
<ol>
<li>Seleccione el usuario objetivo en la tabla.</li>
<li>Pulse <b>🔑 Cambiar contraseña</b>.</li>
<li>Introduzca <b>su propia contraseña</b> (del administrador logueado).</li>
<li>Introduzca la nueva contraseña del usuario objetivo.</li>
<li>Confirme la nueva contraseña.</li>
<li>Pulse <b>Aceptar</b>.</li>
</ol>

<h3>11.3. Eliminar un usuario</h3>
<p>
Seleccione el usuario y pulse <b>🗑 Eliminar usuario</b>. No es posible
eliminar el usuario con el que está autenticado en la sesión actual.
</p>

<h3>11.4. Edición directa</h3>
<p>
La columna «Nombre completo» es editable directamente en la tabla.
Tras modificarla, pulse <b>Guardar cambios</b>.
</p>
<div class="back"><a href="#">↑ Volver al índice</a></div>

<!-- ===================================================== -->
<h2 id="alarmas">12. Alarmas y notificaciones</h2>
<p>
Cuando un dispositivo pasa de <i>activo</i> a <i>inaccesible</i>, su
columna <code>alarm</code> se pone automáticamente en
<b>«Alarma activa»</b>. Si hay al menos una alarma activa y no están
silenciadas, PingTool reproduce el archivo de sonido configurado en
<b>Configuración → General → Alarma sonora</b>.
</p>

<h3>12.1. Estados de alarma</h3>
<table>
<tr><th>Estado</th><th>Significado</th></tr>
<tr><td><i>(vacío)</i></td><td>Dispositivo activo, sin alarma pendiente.</td></tr>
<tr><td>Alarma activa</td><td>Dispositivo caído. La alarma suena.</td></tr>
<tr><td>Alarma desactivada</td><td>Dispositivo caído pero alarma silenciada manualmente.</td></tr>
</table>

<h3>12.2. Silenciar alarmas</h3>
<table>
<tr><th>Método</th><th>Alcance</th></tr>
<tr><td>Clic derecho sobre fila → «Desactivar esta alarma»</td><td>Solo ese dispositivo.</td></tr>
<tr><td>Botón 🔈 con filas marcadas</td><td>Solo las seleccionadas.</td></tr>
<tr><td>Botón 🔔 «Silenciar todas»</td><td>Todas las alarmas presentes y futuras (global).</td></tr>
</table>
<p>
Para reactivar, use el botón opuesto (🔊 o 🔕) o el menú contextual.
</p>

<div class="note">
<b>Durante una caída de BD</b>, la alarma sonora se <b>pausa</b>
automáticamente (no podemos saber qué dispositivos están caídos).
Al restablecerse la conexión, si sigue habiendo alarmas activas,
la reproducción se reanuda. Ver <a href="#sin-conexion">§14</a>.
</div>
<div class="back"><a href="#">↑ Volver al índice</a></div>

<!-- ===================================================== -->
<h2 id="multi-instancia">13. Uso multi‑instancia</h2>
<p>
PingTool soporta varias instancias simultáneas apuntando a la misma base
de datos. Para evitar duplicar el tráfico de ping y las alarmas, se
utiliza <b>elección de líder</b>:
</p>
<ul>
<li>Solo <b>una instancia</b> ejecuta el monitoreo y hace sonar las alarmas.</li>
<li>Las demás instancias son de solo lectura y refrescan la tabla cada
10 minutos (o al abrir el menú contextual).</li>
<li>Si el líder se cierra, otra instancia toma el relevo en ≤ 30 s.</li>
<li>Si el cierre es limpio (menú Salir), el relevo es inmediato.</li>
<li>Si no hay ninguna instancia GUI abierta, el <b>servicio de vigilancia</b>
instalado en el servidor toma el relevo automáticamente y mantiene la BD
actualizada.</li>
</ul>
<div class="note">
La barra de estado indica en cada instancia si está monitoreando o en
modo lectura, y el LED de la barra superior muestra
<b>● MÁSTER</b> / <b>○ ESPERA</b> en el primer modo de su rotación
(ver <a href="#vista-principal-led">§4.3</a>).
</div>

<h3>13.1. Cambiar de usuario sin cerrar la app</h3>
<p>
Desde <b>Archivo → Cambiar de usuario…</b> puede cerrar la sesión actual
y volver a la pantalla de login sin reiniciar el proceso. El monitoreo se
detiene y, si era el líder, se libera el liderazgo.
</p>

<h3>13.2. Liderazgo durante una caída de conexión</h3>
<div class="ok">
Si la conexión con la BD se pierde, la instancia líder <b>conserva su
liderazgo</b> durante <b>todo el tiempo que dure la caída</b>.
</div>
<ul>
<li>El monitor de conexión deja de hacer heartbeat contra la BD,
    pero <b>no cede el relevo</b>.</li>
<li>El ciclo de monitoreo se <b>detiene</b> (no se gastan ciclos en balde).</li>
<li>Las demás instancias tampoco pueden reclamar el liderazgo porque
    sus propias conexiones también han caído (si la caída es del
    servidor) o no ven el <code>last_heartbeat</code> actualizado
    (si la caída es solo de esta instancia).</li>
<li>Al restablecerse la conexión, la instancia verifica si sigue
    siendo líder; si lo es, <b>reanuda el monitoreo automáticamente</b>
    (ver <a href="#sin-conexion">§14</a>).</li>
<li>Si <b>otra instancia</b> tomó el relevo durante la caída (porque
    su conexión sí funcionaba), la nuestra detectará en el siguiente
    heartbeat que <code>leader_uuid</code> cambió y se degradará a
    follower. No reanudará el monitoreo.</li>
</ul>
<div class="back"><a href="#">↑ Volver al índice</a></div>

<!-- ===================================================== -->
<h2 id="sin-conexion">14. Pérdida de conexión a la base de datos</h2>
<p>
PingTool está diseñado para <b>degradarse con elegancia</b> cuando la
base de datos (remota o local) deja de responder, y para
<b>recuperarse automáticamente</b> en cuanto vuelve a estar disponible.
</p>

<h3>14.1. Detección</h3>
<p>
Un monitor de conexión independiente ejecuta <code>SELECT 1</code>
periódicamente:
</p>
<ul>
<li><b>Cada 20 s</b> mientras la BD responde con normalidad.</li>
<li><b>Backoff exponencial</b> si falla:
    40 → 60 → 120 → <b>300 s</b> (tope).</li>
</ul>
<p>
El primer fallo se detecta en ≤ 20 s desde que la conexión se rompe.
Algunos cortes TCP (reset, timeout del servidor MySQL tras horas de
inactividad) se detectan antes, porque el propio heartbeat del líder
(cada 5 s) o el ciclo de ping provocan una query que falla.
</p>

<h3>14.2. Comportamiento durante la caída</h3>

<h4>14.2.1. Banner persistente</h4>
<p>
Aparece un banner rojo en la parte superior de la ventana principal:
</p>
<pre><code>⚠ Sin conexión a la base de datos — reintentando…
   [Reintentar ahora]  (hace 2 min)</code></pre>
<p>
El contador <i>“hace N”</i> se actualiza cada pocos segundos.
Haga clic en <b>Reintentar ahora</b> para forzar una comprobación
inmediata (reset del backoff).
</p>

<h4>14.2.2. LED en modo SIN CONEXIÓN</h4>
<p>
En la rotación del LED de la barra superior, el modo <i>Conexión</i>
muestra <b>⚠ SIN CONEXIÓN</b> con color rojo (ver
<a href="#vista-principal-led">§4.3</a>).
</p>

<h4>14.2.3. Acciones deshabilitadas</h4>
<p>
Mientras dure la caída se deshabilitan los controles que dependen de
la BD:
</p>
<table>
<tr><th>Control</th><th>Motivo</th></tr>
<tr><td>Iniciar / Detener ping</td><td>No hay BD donde persistir los resultados.</td></tr>
<tr><td>Configuración</td><td>La propia ventana necesita leer/escribir settings.</td></tr>
<tr><td>Descubrir rango IP</td><td>El escaneo en sí funciona, pero insertar en BD no.</td></tr>
<tr><td>Silenciar / activar alarmas</td><td>No se puede actualizar la columna <code>alarm</code>.</td></tr>
<tr><td>Guardar / Actualizar BD</td><td>No hay BD a la que escribir.</td></tr>
<tr><td>Mostrar / eliminar historial</td><td>No hay BD de la que leer.</td></tr>
</table>

<h4>14.2.4. Countdown pausado</h4>
<p>
El temporizador de cuenta atrás (“Iniciando ping en: N segundos”)
<b>se detiene</b> automáticamente. No tiene sentido contar ciclos que
no se van a ejecutar.
</p>

<h4>14.2.5. Alarma sonora pausada</h4>
<p>
La alarma sonora se <b>pausa</b> porque no podemos saber qué
dispositivos están caídos sin consultar la BD. Se reanuda
automáticamente si sigue habiendo alarmas activas al restablecerse
la conexión.
</p>

<h4>14.2.6. Tabla en blanco (pero columnas correctas)</h4>
<p>
Si la tabla se refresca durante la caída, aparecerá <b>vacía</b>
(lógicamente: no hay datos que leer). Las columnas ocultas, el orden
y el ancho se <b>conservan</b>: en cuanto vuelve la conexión, la
tabla se puebla de nuevo con el aspecto de siempre.
</p>

<h4>14.2.7. Búsqueda activa</h4>
<p>
Si había una búsqueda activa cuando cayó la conexión, el término
<b>se conserva</b>. Al restablecerse, la búsqueda se re‑evalúa contra
los datos frescos y se re‑resaltan las coincidencias (ver
<a href="#busqueda">§5</a>).
</p>

<h3>14.3. Reconexión automática</h3>
<p>
Cuando el monitor detecta que la BD vuelve a responder:
</p>
<ol>
<li>Se oculta el banner rojo y aparece uno <b>verde</b> durante 4 s:
    <code>✓ Conexión restablecida (caída: N s)</code>.</li>
<li>Se re‑habilitan todas las acciones que dependían de la BD.</li>
<li>Se recarga la tabla, el historial y el contador de monitoreos.</li>
<li>Se re‑evalúa la búsqueda activa (si la había).</li>
<li>Se verifica el liderazgo: si esta instancia sigue siendo líder,
    se <b>reanuda el ciclo de monitoreo automáticamente</b>.</li>
<li>Se reactiva la alarma sonora si hay alarmas activas.</li>
</ol>
<div class="ok">
<b>No es necesaria ninguna acción del usuario.</b> El sistema vuelve
al estado operativo normal por sí solo.
</div>

<h3>14.4. Reintentar manualmente</h3>
<p>
Si quiere forzar un intento inmediato (sin esperar al backoff):
</p>
<ul>
<li>Haga clic en el enlace <b>Reintentar ahora</b> del banner.</li>
<li>O espere: el monitor reintenta cada 20 / 40 / 60 / 120 / 300 s.</li>
</ul>

<h3>14.5. Caída al arrancar</h3>
<p>
Si la BD no responde al iniciar la aplicación, aparece el diálogo de
<a href="#primeros-pasos">§3.1</a> antes del login, ofreciendo:
</p>
<ul>
<li><b>Esperar</b> a que vuelva la conexión (reintentos cada 3 s).</li>
<li><b>Usar SQLite local</b> como BD alternativa (con backup de la
    configuración remota).</li>
<li><b>Cancelar</b> (salir de la aplicación).</li>
</ul>

<h3>14.6. Casos especiales</h3>
<table>
<tr><th>Escenario</th><th>Qué hace PingTool</th></tr>
<tr>
    <td><b>Caída breve (&lt; 1 min)</b></td>
    <td>Banner rojo, se detiene el ping, se conserva el liderazgo.
        Al volver, reanuda el monitoreo desde donde estaba.</td>
</tr>
<tr>
    <td><b>Caída larga (&gt; 5 min)</b></td>
    <td>Backoff máximo de 300 s entre reintentos. Sin spam en el log:
        solo el primer fallo y cada 60 intentos (~5 min).</td>
</tr>
<tr>
    <td><b>Otra instancia tomó el relevo</b></td>
    <td>Al reconectar, esta instancia detecta que
        <code>leader_uuid</code> cambió y se degrada a follower.
        No reanuda el monitoreo (lo hace la otra instancia).</td>
</tr>
<tr>
    <td><b>BD local SQLite caída (fichero borrado)</b></td>
    <td>El monitor detecta el fallo de la misma manera. Al restaurar
        el fichero, se reconecta automáticamente.</td>
</tr>
<tr>
    <td><b>DNS del servidor caído</b></td>
    <td>La reconexión puede tardar más; el backoff se alarga hasta
        300 s. El banner lo indica.</td>
</tr>
</table>
<div class="back"><a href="#">↑ Volver al índice</a></div>

<!-- ===================================================== -->
<h2 id="atajos">15. Atajos de teclado</h2>

<h3>15.1. Ventana principal</h3>
<table class="shortcut-table">
<tr><th>Atajo</th><th>Acción</th></tr>
<tr><td><kbd>F1</kbd></td><td>Abrir esta ayuda.</td></tr>
<tr><td><kbd>F5</kbd></td><td>Refrescar la vista activa (equipos, historial o historial del dispositivo).</td></tr>
<tr><td><kbd>F3</kbd></td><td>Buscar la siguiente coincidencia en la tabla.</td></tr>
<tr><td><kbd>Ctrl</kbd>+<kbd>F</kbd></td><td>Enfocar el campo de búsqueda.</td></tr>
<tr><td><kbd>Ctrl</kbd>+<kbd>R</kbd></td><td>Iniciar / reiniciar el monitoreo.</td></tr>
<tr><td><kbd>Ctrl</kbd>+<kbd>D</kbd></td><td>Detener el monitoreo.</td></tr>
<tr><td><kbd>Ctrl</kbd>+<kbd>E</kbd></td><td>Descubrir rango IP (escanear la red).</td></tr>
<tr><td><kbd>Ctrl</kbd>+<kbd>H</kbd></td><td>Mostrar el historial completo.</td></tr>
<tr><td><kbd>Ctrl</kbd>+<kbd>M</kbd></td><td>Abrir el mapa de dispositivos.</td></tr>
<tr><td><kbd>Ctrl</kbd>+<kbd>,</kbd></td><td>Abrir la configuración (solo admin).</td></tr>
<tr><td><kbd>Ctrl</kbd>+<kbd>Q</kbd></td><td>Salir de PingTool (con confirmación).</td></tr>
<tr><td><kbd>Backspace</kbd></td><td>Volver a la tabla principal desde cualquier vista.</td></tr>
<tr><td><kbd>Esc</kbd> (en buscador)</td><td>Limpiar texto y resaltado de búsqueda.</td></tr>
<tr><td><kbd>Ctrl</kbd>+<kbd>A</kbd> <small>(sobre la tabla de equipos)</small></td><td>Seleccionar todos los equipos (marca los checkboxes).</td></tr>
<tr><td><kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>A</kbd> <small>(sobre la tabla de equipos)</small></td><td>Deseleccionar todos.</td></tr>
<tr><td><kbd>Enter</kbd> (en buscador)</td><td>Ejecutar búsqueda.</td></tr>
<tr><td><kbd>Enter</kbd> (en IP inicial/final)</td><td>Iniciar escaneo.</td></tr>
</table>

<h3>15.2. Login</h3>
<table class="shortcut-table">
<tr><td><kbd>Enter</kbd></td><td>Acceder.</td></tr>
<tr><td><kbd>Esc</kbd></td><td>Salir de la aplicación.</td></tr>
</table>

<h3>15.3. Configuración</h3>
<table class="shortcut-table">
<tr><td><kbd>Ctrl</kbd>+<kbd>S</kbd></td><td>Guardar cambios de la pestaña actual.</td></tr>
<tr><td><kbd>Ctrl</kbd>+<kbd>Enter</kbd></td><td>Guardar cambios (alias).</td></tr>
<tr><td><kbd>Ctrl</kbd>+<kbd>W</kbd></td><td>Cerrar la ventana sin guardar.</td></tr>
<tr><td><kbd>F5</kbd></td><td>Recargar las tablas desde la base de datos (con confirmación si hay cambios pendientes).</td></tr>
<tr><td><kbd>Esc</kbd></td><td>Cerrar la ventana.</td></tr>
</table>

<h3>15.4. Mapa de dispositivos</h3>
<table class="shortcut-table">
<tr><td><kbd>F5</kbd></td><td>Refrescar el mapa (bloqueado en modo edición).</td></tr>
<tr><td><kbd>Ctrl</kbd>+<kbd>E</kbd></td><td>Entrar / salir del modo edición.</td></tr>
<tr><td><kbd>+</kbd> / <kbd>=</kbd></td><td>Acercar (zoom in).</td></tr>
<tr><td><kbd>−</kbd></td><td>Alejar (zoom out).</td></tr>
<tr><td><kbd>0</kbd></td><td>Ajustar todo el mapa a la vista.</td></tr>
<tr><td><kbd>Ctrl</kbd>+<kbd>A</kbd></td><td>Seleccionar todos los nodos.</td></tr>
<tr><td><kbd>Space</kbd> (mantener)</td><td>Pan temporal (mano abierta).</td></tr>
<tr><td><kbd>Esc</kbd></td><td>Limpiar la selección o cancelar la conexión pendiente.</td></tr>
<tr><td><kbd>Ctrl</kbd>+rueda del ratón</td><td>Zoom.</td></tr>
</table>

<h3>15.5. Ayuda</h3>
<table class="shortcut-table">
<tr><td><kbd>Ctrl</kbd>+<kbd>F</kbd></td><td>Enfocar el buscador del manual.</td></tr>
<tr><td><kbd>Enter</kbd></td><td>Ir a la siguiente coincidencia.</td></tr>
<tr><td><kbd>Esc</kbd></td><td>Cerrar la ayuda.</td></tr>
</table>

<div class="back"><a href="#">↑ Volver al índice</a></div>

<!-- ===================================================== -->
<h2 id="problemas">16. Solución de problemas</h2>

<h3>16.1. Todos los dispositivos aparecen caídos</h3>
<ul>
<li>Compruebe que el binario <code>ping</code> funciona desde una terminal
    (<code>ping -c 1 8.8.8.8</code> en Linux o <code>ping 8.8.8.8</code> en Windows).</li>
<li>Verifique que el firewall no bloquea ICMP.</li>
<li>En Linux, compruebe los permisos: <code>getcap $(which ping)</code>
    debe mostrar <code>cap_net_raw+ep</code>. Si no,
    <code>sudo setcap cap_net_raw+ep $(which ping)</code>.</li>
</ul>

<h3>16.2. La alarma no suena</h3>
<ul>
<li>Revise que el archivo configurado existe y es reproducible.</li>
<li>Compruebe que la opción <i>«Silenciar todas»</i> no está activa.</li>
<li>Verifique que algún dispositivo tiene <code>alarm = 'Alarma activa'</code>.</li>
<li>Compruebe que no esté en medio de una caída de BD (se pausa).</li>
<li>Compruebe el volumen del sistema.</li>
</ul>

<h3>16.3. No puedo cambiar la contraseña</h3>
<ul>
<li>Verifique que introduce la <b>contraseña del administrador actual</b>
    correctamente.</li>
<li>Asegúrese de que las dos entradas de la nueva contraseña coinciden.</li>
</ul>

<h3>16.4. El escaneo no encuentra nada</h3>
<ul>
<li>Compruebe que el rango configurado es válido
    (IP inicial ≤ IP final, diferencia ≤ 65 535).</li>
<li>Verifique que el firewall no bloquea ICMP saliente.</li>
<li>Pruebe con un rango pequeño primero (<code>/24</code>).</li>
</ul>

<h3>16.5. El tema no se aplica o vuelve al claro</h3>
<ul>
<li>Verifique que en <b>Configuración → General → Apariencia</b> el modo
    seleccionado es el deseado y que <b>pulsó Guardar configuración</b>.</li>
<li>Si está en modo <b>Sistema</b> y su SO no informa correctamente del
    esquema de color, seleccione manualmente <b>Claro</b> u <b>Oscuro</b>.</li>
<li>La detección automática del SO requiere Qt 6.5 o superior.</li>
</ul>

<h3>16.6. Problemas con la base de datos</h3>
<ul>
<li>Use <b>Configuración → General → Base de datos → Probar conexión</b>.</li>
<li>En Linux, instale los drivers:
    <code>sudo apt install libqt6sql6-mysql libqt6sql6-psql</code>.</li>
<li>Verifique el usuario/contraseña y que el servidor acepta conexiones
    desde su IP.</li>
</ul>
<div class="note">
PingTool aplica <b>migraciones automáticas de esquema</b> al arrancar. La
mayoría de los errores SQL clásicos (columnas mal tipadas, tablas
desactualizadas, ausencia de <code>AUTO_INCREMENT</code>) se corrigen
solos. Las secciones siguientes describen los errores concretos que puede
ver si la migración automática no fue posible.
</div>

<h3>16.6.1. <code>Field 'id' doesn't have a default value</code> <small>(MySQL/MariaDB)</small></h3>
<div class="danger">
Síntoma: al pulsar <b>Insertar en BD</b> (manual o desde el escaneo),
MySQL devuelve:
<pre>Field 'id' doesn't have a default value</pre>
</div>
<p><b>Causa:</b> la columna <code>id</code> de la tabla
<code>equipos</code> (o <code>historial</code>) existe pero
<b>no tiene <code>AUTO_INCREMENT</code></b>. Suele ocurrir cuando la base
de datos se creó con una versión antigua de PingTool o se importó desde
un dump SQL sin <code>AUTO_INCREMENT</code>.</p>
<p><b>Solución:</b></p>
<ol>
<li>Reinicie PingTool. Al arrancar, la función
    <code>ensureAutoIncrement()</code> detecta la columna y la corrige
    automáticamente. En el log verá:
    <pre>[migrate] Añadiendo AUTO_INCREMENT a equipos.id (tipo actual: int)
[migrate] ✅ AUTO_INCREMENT añadido a equipos.id</pre>
</li>
<li>Si el usuario de BD <b>no tiene permiso <code>ALTER</code></b>, el
    mensaje persistirá. Ejecute manualmente en el servidor con un usuario
    administrador:
<pre>USE pingtool;
ALTER TABLE equipos
    MODIFY COLUMN id INTEGER NOT NULL AUTO_INCREMENT PRIMARY KEY;
ALTER TABLE historial
    MODIFY COLUMN id INTEGER NOT NULL AUTO_INCREMENT PRIMARY KEY;</pre>
</li>
<li>Conceda al usuario de la app los permisos necesarios:
<pre>GRANT SELECT, INSERT, UPDATE, DELETE, ALTER, CREATE, DROP
    ON pingtool.* TO 'pingtool_user'@'%';
FLUSH PRIVILEGES;</pre>
</li>
</ol>

<h3>16.6.2. <code>Duplicate entry '…' for key 'PRIMARY'</code> al guardar la configuración</h3>
<div class="danger">
Síntoma: al pulsar <b>Guardar configuración</b> en la pestaña
<b>General</b>, el diálogo de error muestra:
<pre>Duplicate entry 'preferredTerminal' for key 'PRIMARY'</pre>
o cualquier otra clave (<code>themeMode</code>, <code>alarmFile</code>…).
</div>
<p><b>Causa:</b> flujo antiguo de <code>setSetting()</code> que hacía
<code>UPDATE</code> y, si <code>numRowsAffected()==0</code> (porque el
valor no había cambiado), caía a <code>INSERT</code> y chocaba con la PK.</p>
<p><b>Solución:</b> las versiones actuales usan <b>UPSERT nativo</b> de
cada motor (<code>INSERT … ON DUPLICATE KEY UPDATE</code> en MySQL,
<code>ON CONFLICT DO UPDATE</code> en SQLite/PostgreSQL). Con la versión
actual, guardar la configuración <b>sin haber cambiado ningún valor</b>
es una operación no-op silenciosa, no un error. Si ve este mensaje,
actualice <code>databasehelper.cpp</code> a la versión más reciente.</p>

<h3>16.6.3. <code>Unknown column 'value' in 'field list'</code></h3>
<div class="danger">
Síntoma: al arrancar o al guardar la configuración:
<pre>Unknown column 'value' in 'field list'</pre>
o
<pre>Table 'pingtool.settings' doesn't exist</pre>
</div>
<p><b>Causa:</b> la tabla <code>settings</code> existe pero tiene la
estructura <i>legacy</i> (columnas <code>alarmFile</code>,
<code>preferredTerminal</code>…) en vez del formato clave-valor moderno
(<code>key, value, description</code>).</p>
<p><b>Solución:</b> reinicie PingTool. La función
<code>ensureSettingsTable()</code> detecta la discrepancia y recrea la
tabla preservando los datos legacy. En el log verá:
<pre>[ensureSettingsTable] Estado detectado: existe= true hasKey= false hasValue= false
[ensureSettingsTable] Recreando tabla 'settings'...
[ensureSettingsTable] ✅ Tabla 'settings' recreada.</pre>
Si el usuario de BD no tiene permiso <code>DROP</code>/<code>CREATE</code>:
<pre>DROP TABLE IF EXISTS settings;
CREATE TABLE settings (
    `key`         VARCHAR(191) NOT NULL,
    `value`       TEXT,
    `description` VARCHAR(512) DEFAULT NULL,
    PRIMARY KEY (`key`)
);</pre>
</p>

<h3>16.7. Solo una instancia monitorea</h3>
<p>
Es el comportamiento esperado (<a href="#multi-instancia">elección de
líder</a>). La barra de estado de la instancia en modo lectura lo indica,
y el LED muestra <b>○ ESPERA</b> en el modo de liderazgo.
</p>

<h3>16.8. El icono no aparece en el dock (Linux)</h3>
<p>
En Wayland (GNOME, KDE) el icono se resuelve cruzando el nombre de la
ventana (<code>StartupWMClass</code>) con el archivo
<code>/usr/share/applications/PingTool.desktop</code>. Si el icono no
aparece, compruebe:
</p>
<ul>
<li>Que existe <code>/usr/share/applications/PingTool.desktop</code>.
    Si no, reinstale con <code>sudo /ruta/install.sh</code>.</li>
<li>Que el campo <code>StartupWMClass=PingTool</code> coincide con el
    <code>QCoreApplication::setApplicationName()</code> (debe ser
    <code>PingTool</code>).</li>
<li>Cierre sesión y vuelva a entrar (o reinicie) para que Wayland
    recargue la caché de aplicaciones.</li>
</ul>

<h3>16.9. El backup automático no se ejecuta</h3>
<ul>
<li>Verifique que <b>Configuración → Respaldo → Habilitar backup
    automático</b> está marcado.</li>
<li>Compruebe que la frecuencia no es <i>Deshabilitado</i>.</li>
<li>Revise que la hora programada ya haya pasado (el planificador
    comprueba cada 60 s).</li>
<li>Compruebe que PingTool estaba abierto a la hora programada. Si no,
    el backup se ejecutará al abrir la app ese mismo día.</li>
<li>Mire el log de la consola: los fallos de backup se registran con
    el prefijo <code>[BackupManager]</code>.</li>
</ul>

<h3>16.10. El backup falla con "mysqldump no está instalado"</h3>
<div class="danger">
Síntoma: al ejecutar un backup manual o automático contra una BD MySQL/
MariaDB o PostgreSQL, el sistema devuelve:
<pre>mysqldump no está instalado en este sistema.</pre>
o
<pre>pg_dump no está instalado en este sistema.</pre>
</div>
<p><b>Causa:</b> las herramientas nativas de volcado no están instaladas
o no están en el <code>PATH</code>.</p>
<p><b>Solución:</b></p>
<ul>
<li><b>Ubuntu / Debian:</b>
<pre>sudo apt install mysql-client postgresql-client</pre></li>
<li><b>Fedora / RHEL:</b>
<pre>sudo dnf install mariadb postgresql</pre></li>
<li><b>Windows:</b> instale el cliente de MySQL o PostgreSQL y asegúrese
    de que <code>mysqldump.exe</code> / <code>pg_dump.exe</code> están en
    el <code>PATH</code> o junto a <code>PingTool.exe</code>.</li>
</ul>

<h3>16.11. El backup falla al comprimir en ZIP</h3>
<div class="warn">
En Windows, si el sistema no tiene <code>tar.exe</code> (Windows 10+) ni
<code>PowerShell</code> disponible, la compresión fallará. En ese caso:
<ul>
<li>Desactive temporalmente la opción <b>Comprimir en ZIP</b> en
    <b>Configuración → Respaldo</b>, o</li>
<li>Actualice a Windows 10 build 17063 o superior (incluye
    <code>tar.exe</code> desde entonces).</li>
</ul>
</div>

<h3>16.12. El banner “Sin conexión a la base de datos” no desaparece</h3>
<p>
Si tras restablecer la red el banner sigue en rojo:
</p>
<ul>
<li>Haga clic en <b>Reintentar ahora</b> en el propio banner.</li>
<li>Compruebe que el servidor de BD está realmente accesible
    (<code>mysql -h servidor -u usuario -p</code> desde una terminal).</li>
<li>Revise el log de la consola: los intentos de reconexión se
    registran con el prefijo <code>[ConnectionMonitor]</code> y
    <code>[DatabaseHelper]</code>.</li>
<li>Si el servidor cambió de IP o de credenciales, abra
    <b>Configuración → General → Base de datos</b> y actualice los
    parámetros. Los cambios se aplican al reiniciar.</li>
</ul>

<h3>16.13. Tras una caída, el monitoreo no se reanuda solo</h3>
<div class="warn">
Esto puede pasar en dos escenarios legítimos:
<ol>
<li><b>Otra instancia tomó el relevo</b>: al reconectar, esta
    instancia detecta que ya no es líder (el LED muestra
    <b>○ ESPERA</b>). No reanuda el monitoreo; lo hace la otra
    instancia. Es el comportamiento correcto.</li>
<li><b>La instancia no era líder antes de la caída</b>: si estaba en
    modo espera, sigue en modo espera. Pulse <b>Iniciar</b> manualmente
    si quiere forzar la toma del liderazgo.</li>
</ol>
Si cree que debería haberse reanudado pero no lo hizo, revise el log
con prefijo <code>[Leader]</code>: muestra qué instancia reclamó el
liderazgo y cuándo.
</div>

<h3>16.14. La tabla aparece con todas las columnas tras reconectar</h3>
<div class="note">
<b>Corregido en versiones recientes.</b> Si le ocurre, actualice a la
última versión: la función <code>configureTableColumns()</code> se
re‑aplica en cada <code>selectModelos()</code> exitoso, restaurando las
columnas ocultas, el ancho y el orden tras cualquier
<code>resetModel()</code> del <code>QSqlTableModel</code>.
</div>

<h3>16.15. El diálogo “No se puede conectar a la base de datos” no me deja hacer login</h3>
<p>
Es el comportamiento de <a href="#primeros-pasos">§3.1</a>. Opciones:
</p>
<ul>
<li><b>Esperar</b> a que vuelva la conexión (reintentos cada 3 s).</li>
<li>Pulsar <b>Usar SQLite local</b> para arrancar con una BD embebida
    vacía (la config remota queda en backup).</li>
<li>Pulsar <b>Cancelar</b> y arreglar primero la conexión desde fuera
    (comprobar red, firewall, servidor de BD…).</li>
</ul>

<div class="back"><a href="#">↑ Volver al índice</a></div>

<!-- ===================================================== -->
<h2 id="migraciones">17. Migraciones automáticas de esquema</h2>
<p>
Al arrancar, <code>DatabaseHelper::ensureDatabaseSchema()</code> ejecuta
un conjunto <b>idempotente</b> de comprobaciones y correcciones sobre la
base de datos. Cada acción registra su resultado en el log con el prefijo
<code>[migrate]</code>, <code>[ensureSettingsTable]</code> o
<code>[ensureDatabaseSchema]</code>.
</p>
<p>Las migraciones que se aplican son:</p>
<table>
<tr><th>Migración</th><th>Qué comprueba</th><th>Qué corrige</th></tr>
<tr>
    <td><b>Tablas base</b></td>
    <td>Existencia de <code>users</code>, <code>equipos</code>,
        <code>historial</code>, <code>timers</code>, <code>settings</code>,
        <code>pingtool_leader</code></td>
    <td>Crea las que falten con <code>CREATE TABLE IF NOT EXISTS</code></td>
</tr>
<tr>
    <td><b>Columnas nuevas</b></td>
    <td><code>equipos.parentId/mapX/mapY/mapIcon</code>,
        <code>users.fullName</code>,
        <code>pingtool_leader.leader_kind/leader_name</code></td>
    <td><code>ALTER TABLE … ADD COLUMN</code> si faltan</td>
</tr>
<tr>
    <td><b>AUTO_INCREMENT</b></td>
    <td>¿<code>id</code> tiene <code>AUTO_INCREMENT</code>?
        (solo MySQL/MariaDB)</td>
    <td><code>ALTER TABLE … MODIFY COLUMN id … AUTO_INCREMENT</code></td>
</tr>
<tr>
    <td><b>Tabla settings</b></td>
    <td>Columnas <code>key</code>, <code>value</code> y PK correcta</td>
    <td><code>ALTER</code> o <code>DROP+CREATE</code> preservando datos
        legacy (<code>alarmFile</code>, <code>preferredTerminal</code>)</td>
</tr>
<tr>
    <td><b>Seeds</b></td>
    <td><code>admin</code>, <code>restartTimer</code>,
        <code>alarmTimer</code>, <code>mapRefreshTimer</code>,
        <code>settings</code> por defecto (incluye claves de backup)</td>
    <td>Inserta solo lo que falte (INSERT IGNORE / ON CONFLICT)</td>
</tr>
<tr>
    <td><b>Limpieza</b></td>
    <td>Duplicados de <code>admin</code>, <code>restartTimer</code>,
        <code>alarmTimer</code>, <code>id=1</code> en
        <code>pingtool_leader</code></td>
    <td><code>DELETE</code> de duplicados conservando uno</td>
</tr>
<tr>
    <td><b>Renombrados</b></td>
    <td><code>alarmInterval</code> → <code>alarmTimer</code></td>
    <td><code>UPDATE</code> de la clave</td>
</tr>
</table>

<div class="note">
<b>Reconexión y migraciones:</b> cuando el monitor de conexión
(<a href="#sin-conexion">§14</a>) detecta que la BD vuelve a responder,
<b>re‑ejecuta <code>ensureDatabaseSchema()</code></b>. Es idempotente:
si el esquema ya estaba al día, es una operación muy rápida que solo
verifica el estado. Si mientras la instancia estaba desconectada otra
instancia aplicó migraciones nuevas, esta se pondrá al día sin
intervención del usuario.
</div>

<div class="ok">
<b>Recomendación:</b> si ve errores SQL al arrancar, <b>mire la consola</b>
o ejecute desde una terminal con <code>./PingTool 2>&amp;1 | tee /tmp/pingtool.log</code>.
Las migraciones imprimen exactamente qué están haciendo y por qué fallan.
</div>

<div class="note">
Las migraciones requieren que el usuario de BD tenga permisos
<code>ALTER</code>, <code>CREATE</code> y <code>DROP</code> sobre el
esquema <code>pingtool</code>. En MySQL/MariaDB:
<pre>GRANT SELECT, INSERT, UPDATE, DELETE, ALTER, CREATE, DROP
    ON pingtool.* TO 'pingtool_user'@'%';
FLUSH PRIVILEGES;</pre>
En PostgreSQL:
<pre>GRANT ALL PRIVILEGES ON ALL TABLES IN SCHEMA public TO pingtool_user;
ALTER DEFAULT PRIVILEGES IN SCHEMA public
    GRANT ALL PRIVILEGES ON TABLES TO pingtool_user;</pre>
</div>
<div class="back"><a href="#">↑ Volver al índice</a></div>

<!-- ===================================================== -->
<h2 id="tabla-settings">18. Apéndice: tabla settings</h2>
<p>
Las preferencias persistentes de PingTool viven en la tabla
<code>settings</code> de la base de datos, en formato clave-valor con una
descripción de cada clave. Esto permite inspeccionarlas y editarlas
manualmente si fuera necesario (por ejemplo, con <code>sqlite3</code>).
</p>

<table>
<tr><th>Clave</th><th>Valor por defecto</th><th>Descripción</th></tr>
<tr>
    <td><code>alarmFile</code></td>
    <td><code>alarm.mp3</code></td>
    <td>Ruta al archivo de audio para la alarma sonora de dispositivos offline</td>
</tr>
<tr>
    <td><code>preferredTerminal</code></td>
    <td><code>MobaXterm</code></td>
    <td>Terminal preferida para conexiones remotas (solo Windows): MobaXterm | HyperTerminal</td>
</tr>
<tr>
    <td><code>themeMode</code></td>
    <td><code>system</code></td>
    <td>Modo de tema de la interfaz: light (claro), dark (oscuro), system (sistema)</td>
</tr>
<tr>
    <td><code>monitorThreads</code></td>
    <td><code>0</code></td>
    <td>Hilos dedicados para el monitoreo continuo (0 = auto según núcleos lógicos ×2)</td>
</tr>
<tr>
    <td><code>scanThreads</code></td>
    <td><code>0</code></td>
    <td>Hilos dedicados para el escaneo de red (0 = auto según núcleos lógicos ×4)</td>
</tr>
<tr>
    <td><code>monitorCount</code></td>
    <td><code>0</code></td>
    <td>Contador global de ciclos de monitoreo completados (persistente en BD)</td>
</tr>
<tr>
    <td><code>backupEnabled</code></td>
    <td><code>0</code></td>
    <td>Habilitar backup automático de la BD: 0|1</td>
</tr>
<tr>
    <td><code>backupFrequency</code></td>
    <td><code>disabled</code></td>
    <td>Frecuencia del backup automático: daily|weekly|monthly|disabled</td>
</tr>
<tr>
    <td><code>backupHour</code></td>
    <td><code>2</code></td>
    <td>Hora (0-23) de ejecución del backup automático</td>
</tr>
<tr>
    <td><code>backupDayOfWeek</code></td>
    <td><code>0</code></td>
    <td>Día de la semana (0=Lunes..6=Domingo) para backups semanales</td>
</tr>
<tr>
    <td><code>backupDayOfMonth</code></td>
    <td><code>1</code></td>
    <td>Día del mes (1-28) para backups mensuales</td>
</tr>
<tr>
    <td><code>backupDir</code></td>
    <td><i>(vacío)</i></td>
    <td>Directorio de respaldos (vacío = carpeta por defecto)</td>
</tr>
<tr>
    <td><code>backupMaxKeep</code></td>
    <td><code>10</code></td>
    <td>Número máximo de copias de respaldo a conservar</td>
</tr>
<tr>
    <td><code>backupCompressZip</code></td>
    <td><code>1</code></td>
    <td>Comprimir los respaldos en ZIP: 0|1</td>
</tr>
<tr>
    <td><code>backupLastRun</code></td>
    <td><i>(vacío)</i></td>
    <td>Fecha/hora del último backup ejecutado (ISO 8601)</td>
</tr>
</table>

<div class="note">
<b>Semántica de escritura (UPSERT):</b> cuando guarda la configuración,
PingTool <b>no hace <code>UPDATE</code> seguido de <code>INSERT</code></b>.
Usa el <b>UPSERT nativo</b> de cada motor:
<ul>
<li><b>MySQL / MariaDB:</b> <code>INSERT … ON DUPLICATE KEY UPDATE</code></li>
<li><b>SQLite:</b> <code>INSERT … ON CONFLICT(key) DO UPDATE</code></li>
<li><b>PostgreSQL:</b> <code>INSERT … ON CONFLICT (key) DO UPDATE</code></li>
</ul>
Esto significa que:
<ul>
<li>Si la clave <b>no existe</b>: se crea con el valor indicado.</li>
<li>Si la clave <b>existe y el valor cambia</b>: se actualiza.</li>
<li>Si la clave <b>existe y el valor es idéntico</b>: no-op silenciosa (sin error).</li>
<li>La columna <code>description</code> <b>nunca</b> se sobrescribe.</li>
</ul>
</div>

<div class="ok">
<b>Cifrado del password de BD</b><br>
A partir de la versión actual, el valor de la clave <code>db/password</code>
del archivo de configuración (<code>PingTool.conf</code> /
<code>PingTool.ini</code>) se almacena <b>cifrado</b> con una clave
derivada del identificador único de la máquina
(<code>QSysInfo::machineUniqueId()</code>). El formato en disco es
<code>enc:&lt;base64&gt;</code>.<br><br>
Si el archivo contiene un password antiguo en texto plano (sin prefijo
<code>enc:</code>), PingTool lo acepta al leerlo y lo re-cifra la próxima
vez que se guarde la configuración desde
<b>Herramientas → Configuración → General</b>.<br><br>
Además, el archivo se escribe con permisos <code>0600</code>
(solo el propietario puede leerlo / escribirlo).<br><br>
<b>Nivel de seguridad:</b> es una <b>ofuscación</b> razonable — impide
que el password aparezca en texto plano al hacer <code>cat PingTool.conf</code>,
en logs, backups o al abrir el archivo con un editor. Un atacante con
acceso <code>root</code> a la máquina <i>y</i> al binario puede
recuperarlo. Para seguridad de grado real, use el keyring del SO
(<code>libsecret</code> en Linux, Credential Manager en Windows) mediante
QtKeychain u otra librería equivalente.<br><br>
<b>Nota operativa:</b> el cifrado es <b>dependiente de la máquina</b>.
Si copia el <code>PingTool.conf</code> a otro equipo, el password no se
podrá descifrar y PingTool pedirá credenciales nuevas (verá un
<code>qWarning</code> en consola). Vuelva a introducirlas y guarde.
</div>

<div class="note">
La conexión a la base de datos (modo, driver, host, puerto, nombre,
usuario, contraseña) <b>no</b> se guarda en la tabla
<code>settings</code>, sino en <code>QSettings</code> del sistema
(registro de Windows o <code>~/.config/PingTool/PingTool.conf</code> en
Linux), porque debe resolverse antes de poder abrir la base de datos.
</div>
<div class="back"><a href="#">↑ Volver al índice</a></div>

<!-- ===================================================== -->
<h2 id="instalacion">19. Instalación y modos de despliegue</h2>

<p>
PingTool incluye un instalador que configura automáticamente la
aplicación según el papel que vaya a desempeñar el equipo en la red:
</p>

<table>
<tr><th>Modo</th><th>Descripción</th><th>Servicio</th></tr>
<tr>
  <td><b>Cliente aislado</b></td>
  <td>Uso individual en un PC. La base de datos es
      <b>SQLite local</b> (<code>database.db</code> dentro de la
      carpeta de instalación).</td>
  <td>No</td>
</tr>
<tr>
  <td><b>Cliente en red</b></td>
  <td>Conecta a un <b>servidor MySQL / MariaDB / PostgreSQL</b> ya
      existente. Varios puestos pueden compartir la misma base de
      datos. No se instala servicio.</td>
  <td>No</td>
</tr>
<tr>
  <td><b>Servidor de monitorización</b></td>
  <td>Además de la GUI, instala y arranca el servicio
      <code>pingtool_service</code> con arranque automático. Su
      misión es <b>monitorizar la red 24/7</b> aunque ningún cliente
      tenga PingTool abierto. Debe instalarse en una máquina con
      acceso al servidor de BD (localhost o remoto).</td>
  <td>Sí (auto-arranque)</td>
</tr>
</table>

<div class="note">
El servicio de vigilancia es <b>exclusivo del servidor</b>. Instalarlo
en un cliente no aporta nada: solo duplica el tráfico de ping y las
consultas a la BD. Los clientes leen el estado y muestran la UI; el
servidor es quien mantiene la BD actualizada.
</div>

<h3>19.1. Instalación en Linux</h3>

<p>Descomprima el archivo <code>PingTool-Linux-x64.tar.gz</code> en
cualquier carpeta y ejecute:</p>

<pre><code>cd PingTool-Linux-x64
sudo ./install.sh</code></pre>

<p>
El instalador guiado realiza las siguientes acciones:
</p>
<ol>
<li>Copia los binarios a <code>/opt/PingTool/</code>.</li>
<li>Crea <code>/etc/PingTool/PingTool.conf</code> con la configuración
    de BD elegida.</li>
<li>Instala el icono en
    <code>/usr/share/icons/hicolor/scalable/apps/PingTool.svg</code>
    y el acceso directo en
    <code>/usr/share/applications/PingTool.desktop</code>.</li>
<li>Crea los enlaces <code>/usr/local/bin/PingTool</code> y
    <code>/usr/local/bin/pingtool_service</code>.</li>
<li><b>Solo en modo «Servidor»</b>: instala y arranca
    <code>pingtool.service</code> (systemd) con
    <code>WantedBy=multi-user.target</code> y
    <code>Restart=always</code>.</li>
</ol>

<p>Instalación desatendida (CI / despliegue masivo):</p>

<pre><code>sudo ./install.sh --unattended --mode=isolated

sudo ./install.sh --unattended --mode=client \
    --db-driver=QMYSQL --db-host=192.168.1.50 --db-port=3306 \
    --db-name=pingtool --db-user=pingtool_user --db-password=secret

sudo ./install.sh --unattended --mode=server \
    --db-driver=QMYSQL --db-host=127.0.0.1 --db-port=3306 \
    --db-name=pingtool --db-user=pingtool_user --db-password=secret</code></pre>

<h3>19.2. Instalación en Windows</h3>

<p>
Ejecuta <code>PingTool-Setup.exe</code> y sigue el asistente. La
instalación se realiza en <code>C:\Program Files\PingTool\</code> y el
archivo de configuración se escribe en
<code>C:\ProgramData\PingTool\PingTool.ini</code>.
</p>

<p>
En el modo <b>Servidor</b>, el instalador registra el servicio Win32
<b>«PingTool Monitoring Service»</b> con:
</p>
<ul>
<li>Tipo de inicio: <i>Automático (inicio retrasado)</i>.</li>
<li>Cuenta: <code>LocalSystem</code>.</li>
<li>Descripción visible en <code>services.msc</code>.</li>
</ul>

<div class="warn">
El ejecutable <code>pingtool_service.exe</code> y sus DLLs de Qt
deben estar en una ruta accesible por <code>SYSTEM</code>
(<code>C:\Program Files\PingTool\</code> o
<code>C:\ProgramData\PingTool\</code>). El instalador lo gestiona
automáticamente, pero tenlo en cuenta si mueves los archivos a mano.
</div>

<h3>19.3. Desinstalación</h3>

<ul>
<li><b>Linux:</b> <code>sudo /opt/PingTool/uninstall.sh</code>.
    Añada <code>--purge</code> para eliminar también el icono del
    sistema, o <code>--keep-config</code> para conservar
    <code>/etc/PingTool/</code>.</li>
<li><b>Windows:</b> <i>Configuración → Aplicaciones → PingTool →
    Desinstalar</i>. El desinstalador detiene y elimina el servicio
    antes de borrar los archivos.</li>
</ul>

<h3>19.4. Cambiar de modo tras la instalación</h3>

<p>
La configuración de BD vive en <code>PingTool.conf</code> /
<code>PingTool.ini</code> y se puede modificar sin reinstalar:
</p>
<ol>
<li>Si estás en modo <b>Servidor</b>, detén el servicio:
    <code>sudo systemctl stop pingtool</code> (Linux) o
    <code>sc stop PingToolService</code> (Windows).</li>
<li>Abre PingTool → <b>Herramientas → Configuración → General →
    Base de datos</b>.</li>
<li>Ajusta el modo y los parámetros. Guarda.</li>
<li>Si procede, vuelve a instalar el servicio con
    <b>Herramientas → Servicio del sistema…</b>.</li>
</ol>

<h3>19.5. Requisitos de Qt en Linux</h3>

<p>
Los binarios de Linux enlazan dinámicamente contra Qt6. La máquina
destino debe tener instalados los siguientes paquetes (nombres de
Debian/Ubuntu; adapta a tu distro):
</p>

<pre><code>sudo apt install \
    libqt6core6 libqt6gui6 libqt6widgets6 \
    libqt6sql6 libqt6sql6-sqlite libqt6sql6-mysql libqt6sql6-psql \
    libqt6network6 libqt6concurrent6 \
    libqt6svg6 libqt6multimedia6 libqt6multimediawidgets6</code></pre>

<h3>19.6. Empaquetado de binarios</h3>
<p>
El proyecto incluye un target de CMake que produce un árbol listo para
distribuir. Desde el directorio de compilación:
</p>
<pre><code>cmake --build build --target dist</code></pre>
<ul>
  <li><b>Windows:</b> produce <code>build/dist/bin/</code> con
      <code>PingTool.exe</code>, <code>pingtool_service.exe</code>,
      las DLLs de Qt (vía <code>windeployqt</code>), el runtime de
      VC++ y una copia de <code>packaging/</code>. Basta con
      comprimir esa carpeta en un ZIP, o alimentarla al script de Inno
      Setup:<br>
      <code>iscc packaging\installer.iss</code></li>
  <li><b>Linux:</b> produce <code>build/dist/bin/</code> +
      <code>build/dist/share/</code> con los binarios, iconos,
      <code>.desktop</code> y la carpeta <code>packaging/</code>. Para
      la instalación final:<br>
      <code>sudo ./packaging/install.sh</code>
      <br>Para desinstalar:<br>
      <code>sudo ./packaging/uninstall.sh</code></li>
</ul>

<div class="note">
<b>Nota sobre windeployqt:</b> el target <code>dist</code> en Windows
copia el contenido de <code>$&lt;TARGET_FILE_DIR:PingTool&gt;</code>
a <code>dist/bin/</code>. Ese directorio ya contiene las DLLs y
plugins de Qt porque el <code>POST_BUILD</code> de <code>PingTool</code>
y de <code>pingtool_service</code> ejecuta <code>windeployqt</code>
automáticamente. Si compilaste con <code>-DSTATIC_CRT=ON</code>, no
se incluyen las <code>vcruntime140*.dll</code>.
</div>

<div class="back"><a href="#">↑ Volver al índice</a></div>

<!-- ===================================================== -->
<h2 id="autor">20. Acerca del autor</h2>
<p>
<b>PingTool</b> fue diseñado y desarrollado por
<b>Yoennis Rodriguez Cabrera</b> usando el framework
<b>Qt</b> (versión 6.9.3 o superior).
</p>
<p>
<b>Contacto:</b> <a href="mailto:yoennisr46@gmail.com">yoennisr46@gmail.com</a>
</p>
<p>
Sígueme como <b>@Yoennisr46</b>:
</p>
<ul>
<li>Facebook: <a href="https://facebook.com/yoennisr46">facebook.com/yoennisr46</a></li>
<li>X (Twitter): <a href="https://x.com/yoennisr46">x.com/yoennisr46</a></li>
<li>Telegram: <a href="https://t.me/yoennisr46">t.me/yoennisr46</a></li>
</ul>
<div class="note">
Para ver la versión exacta y la información técnica de la compilación,
abra <b>Ayuda → Acerca de PingTool</b>.
</div>
<div class="back"><a href="#">↑ Volver al índice</a></div>

<p style="text-align:center; color:#95a5a6; font-size:9pt; margin-top:32px;">
— Fin del manual —
</p>

</body>
</html>
)HTML");
}