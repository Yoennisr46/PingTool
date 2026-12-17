// thememanager.h
#ifndef THEMEMANAGER_H
#define THEMEMANAGER_H

#include <QString>

class QApplication;
class QSqlDatabase;

namespace Theme {

enum Mode {
    Light,
    Dark,
    System
};

QString modeToString(Mode mode);
Mode    modeFromString(const QString &s);

// Aplica el tema al QApplication. Si mode == System, detecta el
// esquema del SO (Qt 6.5+ usa QStyleHints::colorScheme()).
// Se reaplica automáticamente si el SO cambia de esquema.
void apply(QApplication &app, Mode mode);

// Equivalente a apply(app, modeFromString(getSetting(db,"themeMode","system"))).
void applyFromSettings(QApplication &app, QSqlDatabase &db);

// Devuelve Light o Dark resolviendo System según el SO.
Mode effectiveMode(Mode requested);

// -----------------------------------------------------------------
// [NEW] Indica si el último tema aplicado con apply() fue el oscuro.
// -----------------------------------------------------------------
// Necesario para widgets que se pintan a mano con QPainter y que,
// por tanto, no pueden leer los colores desde el QSS:
//   - QGraphicsItem::paint()    (nodos del mapa, aristas)
//   - QGraphicsView::setBackgroundBrush()
//   - QGraphicsScene::addText()  (placeholder del mapa)
//   - cualquier QPixmap generado en tiempo de ejecución
//
// Ejemplo:
//   painter->setPen(Theme::isDarkActive() ? QColor("#d4d4d4")
//                                          : QColor("#2c3e50"));
bool isDarkActive();

} // namespace Theme

#endif // THEMEMANAGER_H