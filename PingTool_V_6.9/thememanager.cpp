// thememanager.cpp
#include "thememanager.h"
#include "databasehelper.h"

#include <QApplication>
#include <QGuiApplication>
#include <QStyleHints>
#include <QSqlDatabase>

namespace {

QString lightQss()
{
    return QStringLiteral(R"QSS(
/* ============= Base ============= */
QMainWindow, QDialog { background-color: #f4f6f9; }
QWidget {
    font-family: "Segoe UI", "Roboto", "Noto Sans", sans-serif;
    font-size: 10pt;
    color: #2c3e50;
}

/* ============= Menu bar ============= */
QMenuBar { background-color: #1f2d3d; color: #ecf0f1; padding: 2px; }
QMenuBar::item { background: transparent; padding: 6px 12px; border-radius: 4px; }
QMenuBar::item:selected { background-color: #2c3e50; }
QMenuBar::item:pressed  { background-color: #34495e; }

QMenu { background-color: #ffffff; border: 1px solid #d0d9e2; border-radius: 6px; padding: 4px; }
QMenu::item { padding: 6px 24px 6px 20px; border-radius: 4px; }
QMenu::item:selected { background-color: #3498db; color: #ffffff; }
QMenu::separator { height: 1px; background: #ecf0f1; margin: 4px 8px; }

/* ============= Tool buttons ============= */
QToolButton { background-color: transparent; border: 1px solid transparent; border-radius: 6px; padding: 4px; }
QToolButton:hover { background-color: #e6eef5; border-color: #b8cfe3; }
QToolButton:pressed  { background-color: #d4e2ef; }
QToolButton:checked  { background-color: #cce5ff; border-color: #4aa3df; }
QToolButton:disabled { opacity: 0.4; }

/* ============= Push buttons ============= */
QPushButton {
    background-color: #3498db; color: #ffffff; border: none;
    border-radius: 6px; padding: 6px 16px; font-weight: 600;
}
QPushButton:hover   { background-color: #2980b9; }
QPushButton:pressed { background-color: #21618c; }
QPushButton:disabled { background-color: #bdc3c7; color: #7f8c8d; }

/* ============= Line edits / combo ============= */
QLineEdit, QComboBox, QSpinBox {
    background-color: #ffffff; border: 1px solid #c5d1dc;
    border-radius: 6px; padding: 4px 8px;
    selection-background-color: #3498db; selection-color: #ffffff;
}
QLineEdit:focus, QComboBox:focus, QSpinBox:focus { border-color: #3498db; }

/* ============= Tables ============= */
QTableView {
    background-color: #ffffff; alternate-background-color: #f2f6fa;
    gridline-color: #e6ecf2; border: 1px solid #d0d9e2;
    border-radius: 8px;
    selection-background-color: #cce5ff; selection-color: #0b3d62;
    outline: none;
}
QTableView::item { padding: 6px 4px; border: none; }
QHeaderView::section {
    background-color: #1f2d3d; color: #ecf0f1;
    padding: 8px 6px; border: none;
    border-right: 1px solid #2c3e50;
    font-weight: 700; font-size: 9.5pt;
}
QHeaderView::section:last { border-right: none; }
QHeaderView::section:hover { background-color: #2c3e50; }
QTableCornerButton::section { background-color: #1f2d3d; border: none; }

/* ============= Status bar ============= */
QStatusBar { background-color: #1f2d3d; color: #ecf0f1; border-top: 1px solid #14202d; }
QStatusBar::item { border: none; }
QStatusBar QLabel { color: #ecf0f1; padding: 2px 10px; border-left: 1px solid #2c3e50; }
QStatusBar QLabel:first-child { border-left: none; }

/* ============= Progress bar (moderna) =============
 * - Píldora de 20 px con esquinas totalmente redondeadas.
 * - Gradiente horizontal de 3 paradas (azul → azul → verde azulado)
 *   coherente con la paleta de la app.
 * - Texto oscuro en negrita: legible tanto sobre el track claro como
 *   sobre el degradado.
 */
QProgressBar {
    background-color: #e6ecf2;
    border: none;
    border-radius: 10px;
    text-align: center;
    color: #1f2d3d;
    font-weight: 700;
    font-size: 8.5pt;
    min-height: 20px;
    max-height: 20px;
}
QProgressBar::chunk {
    background: qlineargradient(x1:0, y1:0, x2:1, y2:0,
        stop:0   #2980b9,
        stop:0.5 #3498db,
        stop:1   #1abc9c);
    border-radius: 10px;
}

/* ============= Group boxes ============= */
QGroupBox {
    background-color: #ffffff; border: 1px solid #d0d9e2;
    border-radius: 8px; margin-top: 12px;
    padding: 10px 8px 8px 8px; font-weight: 600;
}
QGroupBox::title {
    subcontrol-origin: margin; subcontrol-position: top left;
    left: 12px; padding: 0 6px; color: #2c3e50; background-color: #f4f6f9;
}

/* ============= Tabs ============= */
QTabWidget::pane {
    border: 1px solid #d0d9e2; border-radius: 8px;
    background-color: #ffffff; top: -1px;
}
QTabBar::tab {
    background-color: #e6ecf2; color: #2c3e50;
    padding: 8px 18px; border: 1px solid #d0d9e2; border-bottom: none;
    border-top-left-radius: 8px; border-top-right-radius: 8px;
    margin-right: 2px;
}
QTabBar::tab:selected { background-color: #ffffff; font-weight: 700; border-bottom-color: #ffffff; }
QTabBar::tab:hover:!selected { background-color: #d4e2ef; }

/* ============= Message boxes ============= */
QMessageBox { background-color: #ffffff; }
QMessageBox QLabel { color: #2c3e50; }

/* ============= Scroll bars ============= */
QScrollBar:vertical { background: transparent; width: 12px; margin: 0; }
QScrollBar::handle:vertical { background: #b8cfe3; border-radius: 6px; min-height: 24px; }
QScrollBar::handle:vertical:hover { background: #8fb4d1; }
QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0; }

QScrollBar:horizontal { background: transparent; height: 12px; margin: 0; }
QScrollBar::handle:horizontal { background: #b8cfe3; border-radius: 6px; min-width: 24px; }
QScrollBar::handle:horizontal:hover { background: #8fb4d1; }
QScrollBar::add-line:horizontal, QScrollBar::sub-line:horizontal { width: 0; }

QToolTip {
    background-color: #ffffff; color: #2c3e50;
    border: 1px solid #d0d9e2; padding: 4px;
}

QTextEdit, QTextBrowser, QPlainTextEdit {
    background-color: #ffffff; color: #2c3e50;
    border: 1px solid #d0d9e2; border-radius: 6px;
}
)QSS");
}

QString darkQss()
{
    return QStringLiteral(R"QSS(
/* ============= Base ============= */
QMainWindow, QDialog { background-color: #1e1e1e; }
QWidget {
    font-family: "Segoe UI", "Roboto", "Noto Sans", sans-serif;
    font-size: 10pt;
    color: #d4d4d4;
}

/* ============= Menu bar ============= */
QMenuBar { background-color: #252526; color: #d4d4d4; padding: 2px; }
QMenuBar::item { background: transparent; padding: 6px 12px; border-radius: 4px; }
QMenuBar::item:selected { background-color: #094771; }
QMenuBar::item:pressed  { background-color: #1177bb; }

QMenu { background-color: #2d2d30; color: #d4d4d4; border: 1px solid #3e3e42; border-radius: 6px; padding: 4px; }
QMenu::item { padding: 6px 24px 6px 20px; border-radius: 4px; }
QMenu::item:selected { background-color: #094771; color: #ffffff; }
QMenu::separator { height: 1px; background: #3e3e42; margin: 4px 8px; }

/* ============= Tool buttons ============= */
QToolButton { background-color: transparent; border: 1px solid transparent; border-radius: 6px; padding: 4px; }
QToolButton:hover { background-color: #2a2d2e; border-color: #3e3e42; }
QToolButton:pressed  { background-color: #37373d; }
QToolButton:checked  { background-color: #094771; border-color: #1177bb; }
QToolButton:disabled { opacity: 0.4; }

/* ============= Push buttons ============= */
QPushButton {
    background-color: #0e639c; color: #ffffff; border: none;
    border-radius: 6px; padding: 6px 16px; font-weight: 600;
}
QPushButton:hover   { background-color: #1177bb; }
QPushButton:pressed { background-color: #094771; }
QPushButton:disabled { background-color: #3e3e42; color: #7f8c8d; }

/* ============= Line edits / combo ============= */
QLineEdit, QComboBox, QSpinBox {
    background-color: #2d2d30; color: #d4d4d4;
    border: 1px solid #3e3e42;
    border-radius: 6px; padding: 4px 8px;
    selection-background-color: #094771; selection-color: #ffffff;
}
QLineEdit:focus, QComboBox:focus, QSpinBox:focus { border-color: #1177bb; }
QComboBox::drop-down { border: none; width: 20px; }
QComboBox QAbstractItemView {
    background-color: #2d2d30; color: #d4d4d4;
    border: 1px solid #3e3e42;
    selection-background-color: #094771; selection-color: #ffffff;
}

/* ============= Tables ============= */
QTableView {
    background-color: #1e1e1e; alternate-background-color: #252526;
    gridline-color: #2d2d30; border: 1px solid #3e3e42;
    border-radius: 8px;
    selection-background-color: #094771; selection-color: #ffffff;
    outline: none;
}
QTableView::item { padding: 6px 4px; border: none; }
QHeaderView::section {
    background-color: #252526; color: #d4d4d4;
    padding: 8px 6px; border: none;
    border-right: 1px solid #3e3e42;
    font-weight: 700; font-size: 9.5pt;
}
QHeaderView::section:last { border-right: none; }
QHeaderView::section:hover { background-color: #2d2d30; }
QTableCornerButton::section { background-color: #252526; border: none; }

/* ============= Status bar ============= */
QStatusBar { background-color: #252526; color: #d4d4d4; border-top: 1px solid #1e1e1e; }
QStatusBar::item { border: none; }
QStatusBar QLabel { color: #d4d4d4; padding: 2px 10px; border-left: 1px solid #3e3e42; }
QStatusBar QLabel:first-child { border-left: none; }

/* ============= Progress bar (moderna, modo oscuro) =============
 * - Píldora de 20 px con esquinas redondeadas.
 * - Gradiente horizontal azul → cian → verde menta (neón sutil).
 * - Texto blanco en negrita: legible sobre track oscuro y chunk claro.
 */
QProgressBar {
    background-color: #1a1a1a;
    border: none;
    border-radius: 10px;
    text-align: center;
    color: #ffffff;
    font-weight: 700;
    font-size: 8.5pt;
    min-height: 20px;
    max-height: 20px;
}
QProgressBar::chunk {
    background: qlineargradient(x1:0, y1:0, x2:1, y2:0,
        stop:0   #0078d4,
        stop:0.5 #00b7c3,
        stop:1   #00d4aa);
    border-radius: 10px;
}

/* ============= Group boxes ============= */
QGroupBox {
    background-color: #252526; border: 1px solid #3e3e42;
    border-radius: 8px; margin-top: 12px;
    padding: 10px 8px 8px 8px; font-weight: 600;
}
QGroupBox::title {
    subcontrol-origin: margin; subcontrol-position: top left;
    left: 12px; padding: 0 6px; color: #d4d4d4; background-color: #1e1e1e;
}

/* ============= Tabs ============= */
QTabWidget::pane {
    border: 1px solid #3e3e42; border-radius: 8px;
    background-color: #252526; top: -1px;
}
QTabBar::tab {
    background-color: #2d2d30; color: #d4d4d4;
    padding: 8px 18px; border: 1px solid #3e3e42; border-bottom: none;
    border-top-left-radius: 8px; border-top-right-radius: 8px;
    margin-right: 2px;
}
QTabBar::tab:selected { background-color: #252526; font-weight: 700; border-bottom-color: #252526; }
QTabBar::tab:hover:!selected { background-color: #37373d; }

/* ============= Message boxes ============= */
QMessageBox { background-color: #252526; }
QMessageBox QLabel { color: #d4d4d4; }

/* ============= Scroll bars ============= */
QScrollBar:vertical { background: transparent; width: 12px; margin: 0; }
QScrollBar::handle:vertical { background: #3e3e42; border-radius: 6px; min-height: 24px; }
QScrollBar::handle:vertical:hover { background: #5a5a5e; }
QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0; }

QScrollBar:horizontal { background: transparent; height: 12px; margin: 0; }
QScrollBar::handle:horizontal { background: #3e3e42; border-radius: 6px; min-width: 24px; }
QScrollBar::handle:horizontal:hover { background: #5a5a5e; }
QScrollBar::add-line:horizontal, QScrollBar::sub-line:horizontal { width: 0; }

QToolTip {
    background-color: #252526; color: #d4d4d4;
    border: 1px solid #3e3e42; padding: 4px;
}

QTextEdit, QTextBrowser, QPlainTextEdit {
    background-color: #1e1e1e; color: #d4d4d4;
    border: 1px solid #3e3e42; border-radius: 6px;
}
)QSS");
}

} // namespace

namespace Theme {

static Mode s_currentEffective = Light;

QString modeToString(Mode mode)
{
    switch (mode) {
    case Light:  return QStringLiteral("light");
    case Dark:   return QStringLiteral("dark");
    case System: return QStringLiteral("system");
    }
    return QStringLiteral("system");
}

Mode modeFromString(const QString &s)
{
    const QString v = s.trimmed().toLower();
    if (v == QLatin1String("light")) return Light;
    if (v == QLatin1String("dark"))  return Dark;
    return System;
}

Mode effectiveMode(Mode requested)
{
    if (requested != System) return requested;
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
    const auto scheme = QGuiApplication::styleHints()->colorScheme();
    if (scheme == Qt::ColorScheme::Dark)  return Dark;
    if (scheme == Qt::ColorScheme::Light) return Light;
#endif
    return Light;
}

bool isDarkActive()
{
    return s_currentEffective == Dark;
}

void apply(QApplication &app, Mode mode)
{
    const Mode effective = effectiveMode(mode);
    s_currentEffective = effective;
    app.setStyleSheet(effective == Dark ? darkQss() : lightQss());

#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
    static QMetaObject::Connection s_conn;
    static Mode s_lastMode = static_cast<Mode>(-1);
    if (mode != s_lastMode) {
        if (s_conn) QObject::disconnect(s_conn);
        s_conn = {};
        s_lastMode = mode;
        if (mode == System) {
            s_conn = QObject::connect(
                QGuiApplication::styleHints(),
                &QStyleHints::colorSchemeChanged,
                &app,
                [&app]() { Theme::apply(app, Theme::System); });
        }
    }
#else
    Q_UNUSED(app);
#endif
}

void applyFromSettings(QApplication &app, QSqlDatabase &db)
{
    const QString s = DatabaseHelper::getSetting(
        db, QStringLiteral("themeMode"), QStringLiteral("system"));
    apply(app, modeFromString(s));
}

} // namespace Theme