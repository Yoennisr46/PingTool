// estadodelegate.h
#ifndef ESTADODELEGATE_H
#define ESTADODELEGATE_H
#include "equiposcolumns.h"
#include <QStyledItemDelegate>
#include <QPainter>
#include <QFontMetrics>
#include <QSet>

class EstadoDelegate : public QStyledItemDelegate {
    Q_OBJECT
public:
    explicit EstadoDelegate(QObject *parent = nullptr)
        : QStyledItemDelegate(parent) {}

    // [NEW] Puntero al QSet de IDs que coinciden con la búsqueda activa.
    // MainWindow mantiene el QSet y se lo pasa al delegate. El delegate
    // solo LEE el set (nunca lo modifica), por eso es const.
    void setSearchMatches(const QSet<int> *matchIds) {
        m_searchMatches = matchIds;
    }

    // sizeHint igual que antes: aplica la fuente monoespaciada para que
    // ResizeToContents calcule el ancho de la columna IP correctamente.
    QSize sizeHint(const QStyleOptionViewItem &option,
                   const QModelIndex &index) const override
    {
        QStyleOptionViewItem opt = option;
        applyIpFont(opt, index);
        return QStyledItemDelegate::sizeHint(opt, index);
    }

    void paint(QPainter *painter, const QStyleOptionViewItem &option,
               const QModelIndex &index) const override
    {
        QStyleOptionViewItem opt = option;
        applyIpFont(opt, index);
        applyStateColors(opt, index);
        applySearchHighlight(opt, index);   // [NEW]
        QStyledItemDelegate::paint(painter, opt, index);
    }

private:
    // ---- Fuente monoespaciada para la columna IP ----
    static void applyIpFont(QStyleOptionViewItem &opt,
                            const QModelIndex &index)
    {
        if (index.column() != EquiposColumn::Ip)
            return;
        QFont f = opt.font;
        f.setFamily(QStringLiteral("Consolas"));
        f.setStyleHint(QFont::Monospace);
        const qreal ps = f.pointSizeF();
        if (ps > 0)
            f.setPointSizeF(ps + 0.5);
        opt.font = f;
        opt.fontMetrics = QFontMetrics(f);
    }

    // ---- Colores del semáforo de estado y administrados ----
    static void applyStateColors(QStyleOptionViewItem &opt,
                                 const QModelIndex &index)
    {
        QModelIndex estadoIndex =
            index.sibling(index.row(), EquiposColumn::Estado);
        const QString estado = estadoIndex.data(Qt::DisplayRole).toString();

        if (estado.compare(QStringLiteral("¡Dispositivo inalcanzable!"),
                           Qt::CaseInsensitive) == 0) {
            opt.palette.setColor(QPalette::Text, QColor("#e74c3c"));
        } else if (estado.compare(QStringLiteral("Dispositivo activo"),
                                  Qt::CaseInsensitive) == 0) {
            opt.palette.setColor(QPalette::Text, QColor("#27ae60"));
        } else if (estado.compare(QStringLiteral("Dispositivo sin gestionar"),
                                  Qt::CaseInsensitive) == 0) {
            opt.palette.setColor(QPalette::Text, QColor("#7f8c8d"));
        }

        QModelIndex estadoIndexUnmanaged =
            index.sibling(index.row(), EquiposColumn::Administrado);
        const QString estadoUnmanaged =
            estadoIndexUnmanaged.data(Qt::DisplayRole).toString();
        if (estadoUnmanaged.compare(QStringLiteral("Dispositivo administrado"),
                                    Qt::CaseInsensitive) != 0) {
            opt.palette.setColor(QPalette::Text, QColor("#2980b9"));
        }
    }

    // [NEW] Pinta el fondo de la fila en amarillo suave si el ID
    // del dispositivo coincide con la búsqueda activa.
    //
    // Usamos `backgroundBrush`, que QStyledItemDelegate::paint()
    // respeta vía QStyle::CE_ItemViewItem. Funciona tanto en modo
    // claro como oscuro (el amarillo translúcido se ve bien sobre
    // cualquier base).
    void applySearchHighlight(QStyleOptionViewItem &opt,
                              const QModelIndex &index) const
    {
        if (!m_searchMatches || m_searchMatches->isEmpty())
            return;
        const QModelIndex idIdx =
            index.sibling(index.row(), EquiposColumn::Id);
        if (!idIdx.isValid())
            return;
        if (m_searchMatches->contains(idIdx.data().toInt())) {
            // Amarillo translúcido: se ve bien sobre blanco y sobre gris oscuro.
            opt.backgroundBrush = QColor(255, 235, 59, 110);
        }
    }

    const QSet<int> *m_searchMatches = nullptr;
};

#endif // ESTADODELEGATE_H