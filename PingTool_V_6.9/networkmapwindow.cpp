// networkmapwindow.cpp
#include "networkmapwindow.h"
#include "centeredmessagebox.h"
#include "iconprovider.h"
#include "thememanager.h"
#include "databasehelper.h"

#include <QGraphicsSceneMouseEvent>
#include <QGraphicsSceneHoverEvent>
#include <QGraphicsSceneWheelEvent>
#include <QGraphicsSceneContextMenuEvent>
#include <QGraphicsTextItem>
#include <QGraphicsDropShadowEffect>
#include <QPainterPathStroker>
#include <QPushButton>
#include <QLabel>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QSqlQuery>
#include <QSqlError>
#include <QPainter>
#include <QPainterPath>
#include <QFontMetricsF>
#include <QToolTip>
#include <QScreen>
#include <QGuiApplication>
#include <QHostAddress>
#include <QWheelEvent>
#include <QKeyEvent>
#include <QKeySequence>
#include <QEvent>
#include <QShowEvent>
#include <QMessageBox>
#include <QMap>
#include <QVector>
#include <QDebug>
#include <QFileDialog>
#include <QFileInfo>
#include <QMenu>
#include <QAction>
#include <QCoreApplication>
#include <QSvgRenderer>
#include <QScrollBar>
#include <QShortcut>

// ============================================================
// Constantes
// ============================================================
static const QString kDefaultMapIcon = QStringLiteral(":/icons/switch.svg");

// ============================================================
// Helpers de paleta (responden al tema activo)
// ============================================================
namespace {

inline QColor mapBackgroundColor()
{
    return Theme::isDarkActive() ? QColor("#1e1e1e") : QColor("#f4f6f9");
}

inline QColor mapTextColor()
{
    return Theme::isDarkActive() ? QColor("#d4d4d4") : QColor("#2c3e50");
}

inline QColor mapSubtleTextColor()
{
    return Theme::isDarkActive() ? QColor("#95a5a6") : QColor("#7f8c8d");
}

inline QColor mapEdgeColor()
{
    return Theme::isDarkActive() ? QColor("#5a5a5e") : QColor("#95a5a6");
}

inline QColor mapBorderColor()
{
    return Theme::isDarkActive() ? QColor("#a0a0a0") : QColor("#2c3e50");
}

} // namespace

// ============================================================
// MapNodeItem
// ============================================================
MapNodeItem::MapNodeItem(int deviceId,
                         const QString &ip,
                         const QString &desc,
                         const QString &state,
                         const QString &adminState,
                         bool alarmActive,
                         const QString &iconPath,
                         QGraphicsItem *parent)
    : QGraphicsItem(parent)
    , m_id(deviceId)
    , m_ip(ip)
    , m_desc(desc)
    , m_state(state)
    , m_adminState(adminState)
    , m_alarmActive(alarmActive)
    , m_iconPath(iconPath)
{
    setAcceptHoverEvents(true);
    setFlag(QGraphicsItem::ItemIsSelectable, true);
    setFlag(QGraphicsItem::ItemSendsGeometryChanges, true);

    setToolTip(QString("ID: %1\nIP: %2\nDescripci\u00f3n: %3\nEstado: %4\nAdministrativo: %5%6")
                   .arg(m_id)
                   .arg(m_ip, m_desc.isEmpty() ? QStringLiteral("-") : m_desc)
                   .arg(m_state.isEmpty() ? QStringLiteral("-") : m_state)
                   .arg(m_adminState.isEmpty() ? QStringLiteral("-") : m_adminState)
                   .arg(m_alarmActive ? QStringLiteral("\n\u26a0 ALARMA ACTIVA")
                                      : QString()));
}

QRectF MapNodeItem::boundingRect() const
{
    const qreal r = m_radius + 10;
    return QRectF(-r - 16, -r, 2 * (r + 16), 2 * r + 44);
}

QPainterPath MapNodeItem::shape() const
{
    QPainterPath p;
    p.addEllipse(QPointF(0, 0), m_radius, m_radius);
    return p;
}

QColor MapNodeItem::stateColor() const
{
    if (m_state == QLatin1String("Dispositivo activo"))             return QColor("#27ae60");
    if (m_state == QLatin1String("\u00a1Dispositivo inalcanzable!")) return QColor("#e74c3c");
    if (m_state == QLatin1String("Dispositivo sin gestionar"))      return QColor("#7f8c8d");
    return QColor("#bdc3c7");
}

void MapNodeItem::setIconPath(const QString &path)
{
    if (m_iconPath == path) return;
    prepareGeometryChange();
    m_iconPath = path;
    m_iconCache = QPixmap();
    m_iconCacheRadius = -1;
    update();
}

QPixmap MapNodeItem::renderIconPixmap() const
{
    const QString path = m_iconPath.isEmpty() ? kDefaultMapIcon : m_iconPath;
    const int target = qMax(16, qRound(m_radius * 1.4));

    if (m_iconCacheRadius >= 0 && qFuzzyCompare(m_iconCacheRadius, m_radius))
        return m_iconCache;

    QPixmap pixmap;

    QSvgRenderer renderer(path);
    if (renderer.isValid()) {
        pixmap = QPixmap(target, target);
        pixmap.fill(Qt::transparent);
        QPainter p(&pixmap);
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setRenderHint(QPainter::SmoothPixmapTransform, true);
        renderer.render(&p);
        p.end();
    }

    if (pixmap.isNull()) {
        QPixmap raw(path);
        if (!raw.isNull()) {
            pixmap = raw.scaled(target, target,
                                Qt::KeepAspectRatio,
                                Qt::SmoothTransformation);
        }
    }

    if (pixmap.isNull())
        qWarning() << "[MapNode] No se pudo cargar el icono:" << path;

    m_iconCache = pixmap;
    m_iconCacheRadius = m_radius;
    return pixmap;
}

void MapNodeItem::paint(QPainter *painter,
                        const QStyleOptionGraphicsItem *option,
                        QWidget *widget)
{
    Q_UNUSED(option);
    Q_UNUSED(widget);

    painter->setRenderHint(QPainter::Antialiasing, true);

    const QColor textColor   = mapTextColor();
    const QColor borderColor = mapBorderColor();

    painter->setPen(Qt::NoPen);
    painter->setBrush(QColor(0, 0, 0, 35));
    painter->drawEllipse(QPointF(2, 3), m_radius, m_radius);

    if (m_alarmActive) {
        QPen alarmPen(QColor("#e74c3c"));
        alarmPen.setWidthF(3.0);
        painter->setPen(alarmPen);
        painter->setBrush(Qt::NoBrush);
        painter->drawEllipse(QPointF(0, 0), m_radius + 5, m_radius + 5);
    }

    if (isSelected()) {
        QPen selPen(QColor("#f39c12"));
        selPen.setWidthF(3.0);
        selPen.setStyle(Qt::DashLine);
        painter->setPen(selPen);
        painter->setBrush(Qt::NoBrush);
        painter->drawEllipse(QPointF(0, 0), m_radius + 8, m_radius + 8);
    }

    QPen borderPen(borderColor);
    borderPen.setWidthF(m_hovered ? 3.0 : 1.5);
    if (m_adminState != QLatin1String("Dispositivo administrado")) {
        borderPen.setColor(QColor("#2980b9"));
        borderPen.setStyle(Qt::DashLine);
    }
    painter->setPen(borderPen);
    painter->setBrush(stateColor());
    painter->drawEllipse(QPointF(0, 0), m_radius, m_radius);

    QPixmap iconPm = renderIconPixmap();
    const bool drawIcon = !iconPm.isNull();

    if (drawIcon) {
        painter->drawPixmap(QPointF(-iconPm.width() / 2.0,
                                    -iconPm.height() / 2.0),
                            iconPm);
    } else {
        QFont f;
        f.setFamily(QStringLiteral("Consolas"));
        f.setStyleHint(QFont::Monospace);
        f.setPointSizeF(8.5);
        f.setBold(true);
        painter->setFont(f);
        painter->setPen(Qt::white);

        QFontMetricsF fm(f);
        QString label = m_ip;
        while (fm.horizontalAdvance(label) > 2 * m_radius - 8 && label.count('.') > 1)
            label = label.section('.', -2);

        painter->drawText(QRectF(-m_radius, -m_radius, 2 * m_radius, 2 * m_radius),
                          Qt::AlignCenter, label);
    }

    qreal textY = m_radius + 4;

    QFont ipFont;
    ipFont.setFamily(QStringLiteral("Consolas"));
    ipFont.setStyleHint(QFont::Monospace);
    ipFont.setPointSizeF(8.0);
    ipFont.setBold(true);
    painter->setFont(ipFont);
    painter->setPen(textColor);
    painter->drawText(QRectF(-70, textY, 140, 14),
                      Qt::AlignHCenter | Qt::AlignTop, m_ip);
    textY += 14;

    if (!m_desc.isEmpty()) {
        QFont df;
        df.setPointSizeF(7.5);
        painter->setFont(df);
        painter->setPen(textColor);
        QFontMetricsF dfm(df);
        QString desc = m_desc;
        if (dfm.horizontalAdvance(desc) > 100)
            desc = dfm.elidedText(desc, Qt::ElideRight, 100);
        painter->drawText(QRectF(-60, textY, 120, 16),
                          Qt::AlignHCenter | Qt::AlignTop, desc);
    }
}

void MapNodeItem::attachEdge(MapEdgeItem *edge)
{
    if (edge && !m_edges.contains(edge))
        m_edges.append(edge);
}

void MapNodeItem::detachEdge(MapEdgeItem *edge)
{
    m_edges.removeAll(edge);
}

QVariant MapNodeItem::itemChange(GraphicsItemChange change, const QVariant &value)
{
    if (change == ItemPositionHasChanged) {
        for (MapEdgeItem *e : m_edges) {
            if (e) e->updateGeometry();
        }
        if (auto *sc = qobject_cast<NetworkMapScene *>(scene()))
            sc->notifyNodeMoved(m_id, value.toPointF());
    }
    return QGraphicsItem::itemChange(change, value);
}

void MapNodeItem::hoverEnterEvent(QGraphicsSceneHoverEvent *event)
{
    m_hovered = true;
    if (flags() & QGraphicsItem::ItemIsMovable)
        setCursor(Qt::SizeAllCursor);
    update();
    QGraphicsItem::hoverEnterEvent(event);
}

void MapNodeItem::hoverLeaveEvent(QGraphicsSceneHoverEvent *event)
{
    m_hovered = false;
    unsetCursor();
    update();
    QGraphicsItem::hoverLeaveEvent(event);
}

// ============================================================
// MapEdgeItem
// ============================================================
MapEdgeItem::MapEdgeItem(MapNodeItem *from, MapNodeItem *to, QGraphicsItem *parent)
    : QGraphicsPathItem(parent), m_from(from), m_to(to)
{
    QPen p(mapEdgeColor(), 1.6, Qt::SolidLine, Qt::RoundCap);
    setPen(p);
    setZValue(-1);

    if (m_from) m_from->attachEdge(this);
    if (m_to)   m_to->attachEdge(this);

    updateGeometry();
}

MapEdgeItem::~MapEdgeItem()
{
    detachFromNodes();
}

void MapEdgeItem::detachFromNodes()
{
    if (m_from) {
        m_from->detachEdge(this);
        m_from = nullptr;
    }
    if (m_to) {
        m_to->detachEdge(this);
        m_to = nullptr;
    }
}

int MapEdgeItem::parentId() const
{
    return m_from ? m_from->deviceId() : -1;
}

int MapEdgeItem::childId() const
{
    return m_to ? m_to->deviceId() : -1;
}

QPainterPath MapEdgeItem::shape() const
{
    QPainterPathStroker stroker;
    stroker.setWidth(10);
    stroker.setCapStyle(Qt::RoundCap);
    stroker.setJoinStyle(Qt::RoundJoin);
    return stroker.createStroke(path());
}

void MapEdgeItem::updateGeometry()
{
    if (!m_from || !m_to) return;
    const QPointF a = m_from->pos();
    const QPointF b = m_to->pos();
    const QLineF line(a, b);
    if (line.length() < 1) return;

    const qreal ra = m_from->radius();
    const qreal rb = m_to->radius();
    const QPointF start = a + (b - a) * (ra / line.length());
    const QPointF end   = a + (b - a) * ((line.length() - rb) / line.length());

    QPainterPath p;
    p.moveTo(start);
    const qreal mx = (start.x() + end.x()) / 2.0;
    const qreal my = (start.y() + end.y()) / 2.0 - 15.0;
    p.quadTo(mx, my, end.x(), end.y());
    setPath(p);
}

// ============================================================
// NetworkMapScene
// ============================================================
void NetworkMapScene::setConnectingMode(bool on, int fromDeviceId)
{
    m_connectingMode   = on;
    m_connectingFromId = on ? fromDeviceId : -1;
}

void NetworkMapScene::mouseDoubleClickEvent(QGraphicsSceneMouseEvent *event)
{
    if (m_connectingMode) {
        event->accept();
        return;
    }
    if (event->button() == Qt::LeftButton) {
        const auto hits = items(event->scenePos());
        for (QGraphicsItem *it : hits) {
            if (it->type() == MapNodeItem::Type) {
                emit nodeDoubleClicked(static_cast<MapNodeItem *>(it)->deviceId());
                event->accept();
                return;
            }
        }
    }
    QGraphicsScene::mouseDoubleClickEvent(event);
}

void NetworkMapScene::mousePressEvent(QGraphicsSceneMouseEvent *event)
{
    if (m_connectingMode && event->button() == Qt::LeftButton) {
        const auto hits = items(event->scenePos());
        for (QGraphicsItem *it : hits) {
            if (it->type() == MapNodeItem::Type) {
                auto *node = static_cast<MapNodeItem *>(it);
                if (node->deviceId() != m_connectingFromId) {
                    emit connectionTargetClicked(node->deviceId());
                    event->accept();
                    return;
                }
                event->accept();
                return;
            }
        }
        emit connectionCancelled();
        event->accept();
        return;
    }
    QGraphicsScene::mousePressEvent(event);
}

void NetworkMapScene::contextMenuEvent(QGraphicsSceneContextMenuEvent *event)
{
    if (m_connectingMode) {
        emit connectionCancelled();
        event->accept();
        return;
    }

    const auto hits = items(event->scenePos());

    for (QGraphicsItem *it : hits) {
        if (it->type() == MapNodeItem::Type) {
            emit nodeContextMenuRequested(
                static_cast<MapNodeItem *>(it)->deviceId(),
                event->screenPos());
            event->accept();
            return;
        }
    }

    for (QGraphicsItem *it : hits) {
        if (auto *edge = dynamic_cast<MapEdgeItem *>(it)) {
            const int p = edge->parentId();
            const int c = edge->childId();
            if (p > 0 && c > 0) {
                emit edgeContextMenuRequested(p, c, event->screenPos());
                event->accept();
                return;
            }
        }
    }

    QGraphicsScene::contextMenuEvent(event);
}

void NetworkMapScene::notifyNodeMoved(int deviceId, const QPointF &pos)
{
    QRectF sr = sceneRect();
    QRectF nodeRect(pos.x() - 150, pos.y() - 150, 300, 300);
    const QRectF newSr = sr.united(nodeRect);
    if (newSr != sr) setSceneRect(newSr);

    emit nodeMoved(deviceId, pos);
}

// ============================================================
// NetworkMapWindow — constructor
// ============================================================
NetworkMapWindow::NetworkMapWindow(QSqlDatabase db,
                                   int privilegeLevel,
                                   QWidget *parent)
    : QDialog(parent), db(db), m_privilegeLevel(privilegeLevel)
{
    setWindowTitle(tr("Mapa de Dispositivos"));
    setWindowFlags(windowFlags()
                       & ~Qt::WindowContextHelpButtonHint
                   | Qt::WindowMinMaxButtonsHint);

    constexpr int kPrefW = 1100;
    constexpr int kPrefH = 720;
    constexpr int kMinW  = 600;
    constexpr int kMinH  = 400;

    int w = kPrefW, h = kPrefH;
    if (auto *screen = QGuiApplication::primaryScreen()) {
        const QRect avail = screen->availableGeometry();
        w = qMin(kPrefW, int(avail.width()  * 0.9));
        h = qMin(kPrefH, int(avail.height() * 0.9));
    }
    resize(qMax(w, kMinW), qMax(h, kMinH));
    setMinimumSize(kMinW, kMinH);

    auto *mainLay = new QVBoxLayout(this);
    mainLay->setContentsMargins(6, 6, 6, 6);

    m_hintLabel = new QLabel(this);
    m_hintLabel->setWordWrap(true);
    m_hintLabel->setStyleSheet(
        Theme::isDarkActive()
            ? QStringLiteral("color: #95a5a6; padding: 4px 6px;")
            : QStringLiteral("color: #7f8c8d; padding: 4px 6px;"));
    mainLay->addWidget(m_hintLabel);

    m_view = new QGraphicsView(this);
    m_view->setRenderHint(QPainter::Antialiasing, true);

    // [NEW] Selección por rectángulo (click & drag sobre el fondo).
    // La barra espaciadora cambia temporalmente a ScrollHandDrag (pan).
    m_view->setDragMode(QGraphicsView::RubberBandDrag);
    m_view->setRubberBandSelectionMode(Qt::IntersectsItemShape);

    m_view->setTransformationAnchor(QGraphicsView::AnchorUnderMouse);
    m_view->setResizeAnchor(QGraphicsView::AnchorViewCenter);
    m_view->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    m_view->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    m_view->setBackgroundBrush(mapBackgroundColor());
    m_view->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    m_view->setFocusPolicy(Qt::StrongFocus);
    m_view->viewport()->installEventFilter(this);
    m_view->installEventFilter(this);
    mainLay->addWidget(m_view, 1);

    auto *btnLay = new QHBoxLayout();

    m_btnReload   = new QPushButton(this);
    m_btnFit      = new QPushButton(this);
    m_btnEditMode = new QPushButton(this);
    m_btnReset    = new QPushButton(this);
    auto *btnZoomIn  = new QPushButton(this);
    auto *btnZoomOut = new QPushButton(this);
    auto *btnClose   = new QPushButton(tr("Cerrar"), this);

    m_btnReload->setIcon(Icons::get(Icons::Refresh,   QColor("#ffffff")));
    m_btnFit->setIcon   (Icons::get(Icons::Fit,       QColor("#ffffff")));
    m_btnReset->setIcon (Icons::get(Icons::Reset,     QColor("#ffffff")));
    btnZoomIn->setIcon (Icons::get(Icons::ZoomOut,    QColor("#ffffff")));
    btnZoomOut->setIcon(Icons::get(Icons::ZoomIn,     QColor("#ffffff")));

    for (auto *b : { m_btnReload, m_btnFit, m_btnEditMode, m_btnReset,
                    btnZoomIn, btnZoomOut }) {
        b->setIconSize(QSize(16, 16));
    }

    m_btnReset->setVisible(false);
    m_btnEditMode->setVisible(canEdit());

    btnLay->addWidget(m_btnReload);
    btnLay->addWidget(m_btnFit);
    btnLay->addWidget(m_btnEditMode);
    btnLay->addWidget(m_btnReset);
    btnLay->addWidget(btnZoomOut);
    btnLay->addWidget(btnZoomIn);
    btnLay->addStretch();
    btnLay->addWidget(btnClose);
    mainLay->addLayout(btnLay);

    m_scene = new NetworkMapScene(this);
    connect(m_scene, &NetworkMapScene::nodeDoubleClicked,
            this, [this](int id) { emit deviceActivated(id); });
    connect(m_scene, &NetworkMapScene::nodeMoved,
            this, [this](int id, const QPointF &pos) {
                if (!m_editMode) return;
                m_pendingPositions[id] = pos;
            });
    connect(m_scene, &NetworkMapScene::nodeContextMenuRequested,
            this, &NetworkMapWindow::onNodeContextMenu);
    connect(m_scene, &NetworkMapScene::edgeContextMenuRequested,
            this, &NetworkMapWindow::onEdgeContextMenu);
    connect(m_scene, &NetworkMapScene::connectionTargetClicked,
            this, &NetworkMapWindow::onConnectionTargetClicked);
    connect(m_scene, &NetworkMapScene::connectionCancelled,
            this, &NetworkMapWindow::onConnectionCancelled);
    m_view->setScene(m_scene);

    m_refreshTimer = new QTimer(this);
    m_refreshTimer->setSingleShot(false);
    m_refreshTimer->setInterval(loadRefreshInterval() * 1000);
    connect(m_refreshTimer, &QTimer::timeout,
            this, &NetworkMapWindow::onMapRefreshTimer);

    connect(m_btnReload,   &QPushButton::clicked, this, &NetworkMapWindow::reload);
    connect(m_btnFit,      &QPushButton::clicked, this, &NetworkMapWindow::fitToView);
    connect(m_btnEditMode, &QPushButton::clicked, this, &NetworkMapWindow::onEditModeClicked);
    connect(m_btnReset,    &QPushButton::clicked, this, &NetworkMapWindow::resetLayout);
    connect(btnZoomIn,     &QPushButton::clicked, this, &NetworkMapWindow::zoomIn);
    connect(btnZoomOut,    &QPushButton::clicked, this, &NetworkMapWindow::zoomOut);
    connect(btnClose,      &QPushButton::clicked, this, &QDialog::accept);

    buildScene();
    setButtonsForEditMode(false);
    updateHintLabel();

    // ============================================================
    // [NEW] Atajos de teclado del mapa
    // ============================================================
    // F5 → refrescar (bloqueado en modo edición)
    auto *scRefresh = new QShortcut(QKeySequence(Qt::Key_F5), this);
    connect(scRefresh, &QShortcut::activated, this, [this]() {
        if (m_editMode) {
            CenteredMessageBox::information(
                this, tr("Mapa"),
                tr("No se puede refrescar mientras esté en modo edición.\n\n"
                   "Guarde o descarte los cambios antes de refrescar."));
            return;
        }
        reload();
    });

    // Ctrl+E → entrar / salir del modo edición
    auto *scEdit = new QShortcut(QKeySequence(Qt::CTRL | Qt::Key_E), this);
    connect(scEdit, &QShortcut::activated,
            this, &NetworkMapWindow::onEditModeClicked);

    // +, =, − , 0 → zoom y ajustar
    auto *scZoomIn1 = new QShortcut(QKeySequence(Qt::Key_Plus),  this);
    auto *scZoomIn2 = new QShortcut(QKeySequence(Qt::Key_Equal), this);
    auto *scZoomOut = new QShortcut(QKeySequence(Qt::Key_Minus), this);
    auto *scFit     = new QShortcut(QKeySequence(Qt::Key_0),     this);

    connect(scZoomIn1, &QShortcut::activated, this, &NetworkMapWindow::zoomIn);
    connect(scZoomIn2, &QShortcut::activated, this, &NetworkMapWindow::zoomIn);
    connect(scZoomOut, &QShortcut::activated, this, &NetworkMapWindow::zoomOut);
    connect(scFit,     &QShortcut::activated, this, &NetworkMapWindow::fitToView);

    showMaximized();
}

// [FIX] El resto del archivo es IDÉNTICO al original
NetworkMapWindow::~NetworkMapWindow()
{
    if (m_refreshTimer) m_refreshTimer->stop();
    clearScene();
}

void NetworkMapWindow::done(int r)
{
    if (m_refreshTimer) m_refreshTimer->stop();

    if (m_editMode) {
        if (hasPendingChanges()) {
            const auto btn = QMessageBox::question(
                this,
                tr("Cerrar mapa"),
                tr("Está en modo edición con cambios sin guardar.\n\n"
                   "¿Desea guardarlos antes de cerrar?\n"
                   "• Guardar: aplica los cambios a la base de datos y cierra.\n"
                   "• Descartar: cierra sin guardar.\n"
                   "• Cancelar: sigue editando."),
                QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel,
                QMessageBox::Save);

            if (btn == QMessageBox::Cancel) {
                if (m_refreshTimer) m_refreshTimer->start();
                return;
            }
            if (btn == QMessageBox::Save) {
                if (!applyPendingChanges()) {
                    if (m_refreshTimer) m_refreshTimer->start();
                    return;
                }
            }
        }
    }

    QDialog::done(r);
}

void NetworkMapWindow::showEvent(QShowEvent *event)
{
    QDialog::showEvent(event);

    if (!m_firstShowDone) {
        m_firstShowDone = true;
        QTimer::singleShot(0, this, [this]() { fitToView(); });
        if (m_refreshTimer && !m_editMode) m_refreshTimer->start();
    }
    // [NEW] Asegurar que el view recibe el teclado (Ctrl+A, Space, Esc).
    if (m_view) m_view->setFocus();
}

bool NetworkMapWindow::eventFilter(QObject *obj, QEvent *ev)
{
    // Cancelar conexión con Escape (tiene prioridad).
    if (m_connectingFromId >= 0 && ev->type() == QEvent::KeyPress) {
        auto *ke = static_cast<QKeyEvent *>(ev);
        if (ke->key() == Qt::Key_Escape) {
            cancelConnecting();
            return true;
        }
    }

    // Rueda + Ctrl → zoom (sobre el viewport).
    if (obj == m_view->viewport() && ev->type() == QEvent::Wheel) {
        auto *we = static_cast<QWheelEvent *>(ev);
        if (we->modifiers() & Qt::ControlModifier) {
            if (we->angleDelta().y() > 0) zoomIn();
            else                          zoomOut();
            return true;
        }
    }

    // [NEW] Atajos de teclado (view + diálogo).
    if (obj == m_view || obj == this) {
        if (ev->type() == QEvent::KeyPress) {
            auto *ke = static_cast<QKeyEvent *>(ev);

            // Space (mantener) → pan temporal.
            if (ke->key() == Qt::Key_Space && !ke->isAutoRepeat() && !m_spaceHeld) {
                m_spaceHeld = true;
                m_view->setDragMode(QGraphicsView::ScrollHandDrag);
                m_view->viewport()->setCursor(Qt::OpenHandCursor);
                return true;
            }

            // Ctrl+A → seleccionar todos los nodos.
            if (ke->matches(QKeySequence::SelectAll)) {
                for (auto *n : m_nodes) if (n) n->setSelected(true);
                return true;
            }

            // Escape → limpiar selección (si no estamos conectando).
            if (ke->key() == Qt::Key_Escape && m_connectingFromId < 0) {
                if (m_scene && !m_scene->selectedItems().isEmpty()) {
                    m_scene->clearSelection();
                    return true;
                }
            }
        }
        if (ev->type() == QEvent::KeyRelease) {
            auto *ke = static_cast<QKeyEvent *>(ev);

            // Space liberado → volver a selección por rectángulo.
            if (ke->key() == Qt::Key_Space && !ke->isAutoRepeat() && m_spaceHeld) {
                m_spaceHeld = false;
                m_view->setDragMode(QGraphicsView::RubberBandDrag);
                m_view->viewport()->unsetCursor();
                return true;
            }
        }
    }

    return QDialog::eventFilter(obj, ev);
}

// ============================================================
// Modo edición
// ============================================================
bool NetworkMapWindow::hasPendingChanges() const
{
    return !m_pendingPositions.isEmpty()
    || !m_pendingIcons.isEmpty()
        || !m_pendingParentIds.isEmpty();
}

void NetworkMapWindow::enterEditMode()
{
    if (m_editMode || !canEdit()) return;

    if (m_refreshTimer) m_refreshTimer->stop();

    m_editMode = true;
    m_connectingFromId = -1;

    for (auto *n : m_nodes)
        if (n) n->setFlag(QGraphicsItem::ItemIsMovable, true);

    setButtonsForEditMode(true);
    updateHintLabel();
}

void NetworkMapWindow::exitEditMode()
{
    if (!m_editMode) return;

    cancelConnecting();
    discardPendingChanges();

    m_editMode = false;

    for (auto *n : m_nodes)
        if (n) n->setFlag(QGraphicsItem::ItemIsMovable, false);

    reloadPreservingView();

    if (m_refreshTimer && isVisible()) {
        m_refreshTimer->setInterval(loadRefreshInterval() * 1000);
        m_refreshTimer->start();
    }

    setButtonsForEditMode(false);
    updateHintLabel();
}

bool NetworkMapWindow::applyPendingChanges()
{
    if (!hasPendingChanges()) return true;

    if (!db.isOpen() && !db.open()) {
        CenteredMessageBox::critical(this, tr("Mapa"),
                                     tr("No se pudo abrir la base de datos."));
        return false;
    }

    if (!db.transaction()) {
        CenteredMessageBox::critical(this, tr("Mapa"),
                                     tr("No se pudo iniciar la transacción:\n%1")
                                         .arg(db.lastError().text()));
        return false;
    }

    QSqlQuery q(db);

    if (!m_pendingPositions.isEmpty()) {
        q.prepare("UPDATE equipos SET mapX = :x, mapY = :y WHERE id = :id");
        for (auto it = m_pendingPositions.constBegin();
             it != m_pendingPositions.constEnd(); ++it) {
            q.bindValue(":x",  qRound(it.value().x()));
            q.bindValue(":y",  qRound(it.value().y()));
            q.bindValue(":id", it.key());
            if (!q.exec()) {
                db.rollback();
                CenteredMessageBox::critical(
                    this, tr("Mapa"),
                    tr("No se pudo guardar la posición del nodo %1:\n%2")
                        .arg(it.key()).arg(q.lastError().text()));
                return false;
            }
        }
    }

    if (!m_pendingIcons.isEmpty()) {
        q.prepare("UPDATE equipos SET mapIcon = :icon WHERE id = :id");
        for (auto it = m_pendingIcons.constBegin();
             it != m_pendingIcons.constEnd(); ++it) {
            q.bindValue(":icon", it.value());
            q.bindValue(":id",   it.key());
            if (!q.exec()) {
                db.rollback();
                CenteredMessageBox::critical(
                    this, tr("Mapa"),
                    tr("No se pudo guardar el icono del nodo %1:\n%2")
                        .arg(it.key()).arg(q.lastError().text()));
                return false;
            }
        }
    }

    if (!m_pendingParentIds.isEmpty()) {
        q.prepare("UPDATE equipos SET parentId = :pid WHERE id = :id");
        for (auto it = m_pendingParentIds.constBegin();
             it != m_pendingParentIds.constEnd(); ++it) {
            const int pid = it.value();
            if (pid <= 0) {
                q.bindValue(":pid", QVariant(QMetaType(QMetaType::Int)));
            } else {
                q.bindValue(":pid", pid);
            }
            q.bindValue(":id", it.key());
            if (!q.exec()) {
                db.rollback();
                CenteredMessageBox::critical(
                    this, tr("Mapa"),
                    tr("No se pudo guardar la conexión del nodo %1:\n%2")
                        .arg(it.key()).arg(q.lastError().text()));
                return false;
            }
        }
    }

    if (!db.commit()) {
        CenteredMessageBox::critical(this, tr("Mapa"),
                                     tr("No se pudo confirmar la transacción:\n%1")
                                         .arg(db.lastError().text()));
        return false;
    }

    m_pendingPositions.clear();
    m_pendingIcons.clear();
    m_pendingParentIds.clear();
    return true;
}

void NetworkMapWindow::discardPendingChanges()
{
    m_pendingPositions.clear();
    m_pendingIcons.clear();
    m_pendingParentIds.clear();
}

void NetworkMapWindow::onEditModeClicked()
{
    if (!canEdit()) return;

    if (!m_editMode) {
        enterEditMode();
        return;
    }

    if (hasPendingChanges()) {
        const auto btn = QMessageBox::question(
            this,
            tr("Terminar edición"),
            tr("¿Desea guardar los cambios realizados en el mapa?\n\n"
               "• Guardar: aplica los cambios a la base de datos.\n"
               "• Descartar: vuelve al estado anterior sin guardar.\n"
               "• Cancelar: sigue en modo edición."),
            QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel,
            QMessageBox::Save);

        if (btn == QMessageBox::Cancel) return;

        if (btn == QMessageBox::Save) {
            if (!applyPendingChanges()) return;
        }
    }

    exitEditMode();
}

void NetworkMapWindow::setButtonsForEditMode(bool editing)
{
    if (m_btnEditMode) {
        m_btnEditMode->setText(editing ? tr("✓ Terminar edición")
                                       : tr("✏ Editar mapa"));
        m_btnEditMode->setIcon(editing
                                   ? Icons::get(Icons::Save,     QColor("#ffffff"))
                                   : Icons::get(Icons::Settings, QColor("#ffffff")));
    }
    if (m_btnReset) m_btnReset->setVisible(editing);
    if (m_btnReload) m_btnReload->setEnabled(!editing);
}

void NetworkMapWindow::updateHintLabel()
{
    if (!m_hintLabel) return;

    QString text;
    if (m_connectingFromId >= 0) {
        text = tr("🖱 Haga clic en el nodo <b>destino</b> para crear la conexión "
                  "(padre → hijo). Pulse <b>Esc</b> para cancelar.");
    } else if (m_editMode) {
        text = tr("✏ <b>Modo edición</b> — Arrastre nodos para recolocarlos · "
                  "Rectángulo: selección múltiple · Clic derecho: conexiones + "
                  "icono + conectar nodo · Ctrl+A: todos · Esc: limpiar · "
                  "Space: pan temporal · Pulse <b>Terminar edición</b> para guardar.");
    } else {
        const int secs = loadRefreshInterval();
        text = tr("👁 <b>Vista de solo lectura</b> — Clic derecho sobre un nodo: "
                  "ping, trazar ruta, telnet, SSH, web, historial. · "
                  "Arrastre sobre el fondo para seleccionar varios · "
                  "Ctrl+A: todos · Esc: limpiar · Space: pan temporal · "
                  "Refresco automático cada %1 s. · F5 para refrescar ahora.")
                   .arg(secs);
    }

    m_hintLabel->setText(text);
    m_hintLabel->setStyleSheet(
        Theme::isDarkActive()
            ? QStringLiteral("color: %1; padding: 4px 6px;")
                  .arg(m_connectingFromId >= 0 ? "#f39c12" : "#95a5a6")
            : QStringLiteral("color: %1; padding: 4px 6px;")
                  .arg(m_connectingFromId >= 0 ? "#e67e22" : "#7f8c8d"));
}

// ============================================================
// Conexiones
// ============================================================
void NetworkMapWindow::startConnectingFrom(int deviceId)
{
    if (!m_editMode) return;

    m_connectingFromId = deviceId;
    m_scene->setConnectingMode(true, deviceId);
    m_view->viewport()->setCursor(Qt::CrossCursor);
    updateHintLabel();
}

void NetworkMapWindow::finishConnectingTo(int targetDeviceId)
{
    if (m_connectingFromId < 0) return;

    const int parentId = m_connectingFromId;
    const int childId  = targetDeviceId;

    int existingParent = -1;
    if (m_pendingParentIds.contains(childId)) {
        existingParent = m_pendingParentIds.value(childId);
    } else {
        for (auto *e : m_edges) {
            if (e && e->to() && e->to()->deviceId() == childId) {
                existingParent = e->parentId();
                break;
            }
        }
    }

    if (existingParent > 0 && existingParent != parentId) {
        if (CenteredMessageBox::question(
                this, tr("Reemplazar conexión"),
                tr("El nodo destino ya depende de otro equipo.\n\n"
                   "¿Desea reemplazar la conexión anterior?"),
                QMessageBox::Yes | QMessageBox::No, QMessageBox::No)
            != QMessageBox::Yes) {
            cancelConnecting();
            return;
        }
    }

    m_pendingParentIds[childId] = parentId;

    for (int i = m_edges.size() - 1; i >= 0; --i) {
        auto *e = m_edges.at(i);
        if (e && e->to() && e->to()->deviceId() == childId) {
            e->detachFromNodes();
            m_scene->removeItem(e);
            delete e;
            m_edges.removeAt(i);
        }
    }

    auto *fromNode = m_nodes.value(parentId, nullptr);
    auto *toNode   = m_nodes.value(childId,  nullptr);
    if (fromNode && toNode) {
        auto *edge = new MapEdgeItem(fromNode, toNode);
        m_scene->addItem(edge);
        m_edges.append(edge);
    }

    cancelConnecting();
}

void NetworkMapWindow::cancelConnecting()
{
    m_connectingFromId = -1;
    m_scene->setConnectingMode(false, -1);
    m_view->viewport()->unsetCursor();
    updateHintLabel();
}

void NetworkMapWindow::onConnectionTargetClicked(int targetDeviceId)
{
    finishConnectingTo(targetDeviceId);
}

void NetworkMapWindow::onConnectionCancelled()
{
    cancelConnecting();
}

void NetworkMapWindow::onEdgeContextMenu(int parentId, int childId,
                                         const QPoint &screenPos)
{
    if (!canEdit() || !m_editMode) return;

    QMenu menu(this);
    menu.addAction(Icons::getMenu(Icons::Delete),
                   tr("Eliminar conexión"),
                   this, [this, parentId, childId]() {
                       m_pendingParentIds[childId] = -1;

                       for (int i = m_edges.size() - 1; i >= 0; --i) {
                           auto *e = m_edges.at(i);
                           if (e && e->to() && e->to()->deviceId() == childId) {
                               e->detachFromNodes();
                               m_scene->removeItem(e);
                               delete e;
                               m_edges.removeAt(i);
                           }
                       }
                   });
    menu.exec(screenPos);
}

// ============================================================
// Refresco automático
// ============================================================
int NetworkMapWindow::loadRefreshInterval()
{
    if (!db.isOpen() && !db.open()) return 30;

    QSqlQuery q(db);
    q.prepare("SELECT value FROM timers WHERE timerName = 'mapRefreshTimer'");
    if (q.exec() && q.next()) {
        const int v = q.value(0).toInt();
        if (v >= 5) return v;
    }
    return 30;
}

void NetworkMapWindow::onMapRefreshTimer()
{
    if (m_editMode) return;
    reloadPreservingView();
}

void NetworkMapWindow::reloadPreservingView()
{
    if (!m_view || !m_scene) return;

    const QTransform savedTransform = m_view->transform();
    const int hScroll = m_view->horizontalScrollBar()->value();
    const int vScroll = m_view->verticalScrollBar()->value();

    buildScene();

    m_view->setTransform(savedTransform);
    m_view->horizontalScrollBar()->setValue(hScroll);
    m_view->verticalScrollBar()->setValue(vScroll);
}

// ============================================================
// Escena
// ============================================================
void NetworkMapWindow::clearScene()
{
    for (auto *e : m_edges) if (e) e->detachFromNodes();

    for (auto *e : m_edges) {
        if (!e) continue;
        if (m_scene && e->scene() == m_scene) m_scene->removeItem(e);
        delete e;
    }
    m_edges.clear();

    for (auto *n : m_nodes) {
        if (!n) continue;
        if (m_scene && n->scene() == m_scene) m_scene->removeItem(n);
        delete n;
    }
    m_nodes.clear();

    if (m_scene) {
        const auto items = m_scene->items();
        for (QGraphicsItem *it : items) {
            m_scene->removeItem(it);
            delete it;
        }
    }
}

void NetworkMapWindow::reload()
{
    if (m_editMode) return;
    buildScene();
    fitToView();
}

void NetworkMapWindow::buildScene()
{
    clearScene();
    if (!db.isOpen() && !db.open()) {
        CenteredMessageBox::warning(this, tr("Mapa"),
                                    tr("No se pudo abrir la base de datos."));
        return;
    }

    struct Dev {
        int     id         = -1;
        QString ip;
        QString desc;
        QString state;
        QString adminState;
        bool    alarmActive = false;
        int     parentId    = -1;
        bool    hasPos      = false;
        int     mapX        = 0;
        int     mapY        = 0;
        QString mapIcon;
    };
    QVector<Dev> devices;

    {
        QSqlQuery q(db);
        const QString sql =
            "SELECT id, ip, descripcion, estado, administrado, alarm, parentId, mapX, mapY, mapIcon "
            "FROM equipos ORDER BY ip";

        if (!q.exec(sql)) {
            qWarning() << "[NetworkMap] No se pudo leer equipos:" << q.lastError().text();
        } else {
            while (q.next()) {
                Dev d;
                d.id          = q.value(0).toInt();
                d.ip          = q.value(1).toString();
                d.desc        = q.value(2).toString();
                d.state       = q.value(3).toString();
                d.adminState  = q.value(4).toString();
                d.alarmActive = (q.value(5).toString() == QLatin1String("Alarma activa"));
                d.parentId    = q.value(6).isNull() ? -1 : q.value(6).toInt();

                const QVariant mx = q.value(7);
                const QVariant my = q.value(8);
                d.hasPos = !mx.isNull() && !my.isNull();
                d.mapX   = mx.toInt();
                d.mapY   = my.toInt();

                d.mapIcon = q.value(9).toString();
                devices.append(d);
            }
        }
    }

    if (devices.isEmpty()) {
        auto *txt = m_scene->addText(tr("No hay dispositivos registrados."));
        QFont lf; lf.setPointSizeF(11);
        txt->setFont(lf);
        txt->setDefaultTextColor(mapSubtleTextColor());
        txt->setPos(0, 0);
        return;
    }

    QMap<QString, QVector<int>> groups;
    for (int i = 0; i < devices.size(); ++i) {
        const QStringList parts = devices[i].ip.split('.');
        const QString key = parts.size() >= 3
                                ? parts.mid(0, 3).join('.') + QStringLiteral(".x")
                                : devices[i].ip;
        groups[key].append(i);
    }

    constexpr qreal kColWidth      = 230;
    constexpr qreal kRowHeight     = 100;
    constexpr qreal kColumnPadding = 40;
    constexpr qreal kTopPadding    = 65;

    int col = 0;
    for (auto it = groups.constBegin(); it != groups.constEnd(); ++it) {
        const QVector<int> &idxs = it.value();
        for (int row = 0; row < idxs.size(); ++row) {
            const Dev &d = devices[idxs[row]];
            const QPointF autoPos(col * kColWidth + kColumnPadding + 90,
                                  kTopPadding + row * kRowHeight);

            auto *node = new MapNodeItem(d.id, d.ip, d.desc, d.state,
                                         d.adminState, d.alarmActive,
                                         d.mapIcon);
            node->setFlag(QGraphicsItem::ItemIsMovable, m_editMode);

            m_scene->addItem(node);
            m_nodes.insert(d.id, node);

            node->setFlag(QGraphicsItem::ItemSendsGeometryChanges, false);
            if (d.hasPos) node->setPos(d.mapX, d.mapY);
            else          node->setPos(autoPos);
            node->setFlag(QGraphicsItem::ItemSendsGeometryChanges, true);
        }
        ++col;
    }

    for (const Dev &d : devices) {
        if (d.parentId > 0
            && m_nodes.contains(d.id)
            && m_nodes.contains(d.parentId)) {
            auto *edge = new MapEdgeItem(m_nodes.value(d.parentId),
                                         m_nodes.value(d.id));
            m_scene->addItem(edge);
            m_edges.append(edge);
        }
    }

    QRectF bounds;
    for (auto *n : m_nodes) bounds = bounds.united(n->sceneBoundingRect());
    if (!bounds.isNull())
        m_scene->setSceneRect(bounds.adjusted(-300, -300, 300, 300));
}

void NetworkMapWindow::resetLayout()
{
    if (!canEdit() || !m_editMode) return;
    if (!db.isOpen() && !db.open()) return;

    if (CenteredMessageBox::question(this, tr("Reset layout"),
                                     tr("¿Restaurar la disposición automática de todos los nodos?\n\n"
                                        "Las posiciones personalizadas se perderán."),
                                     QMessageBox::Yes | QMessageBox::No,
                                     QMessageBox::No) != QMessageBox::Yes)
        return;

    for (auto it = m_nodes.constBegin(); it != m_nodes.constEnd(); ++it) {
        auto *n = it.value();
        if (!n) continue;
        const QStringList parts = n->ip().split('.');
        int col = 0, row = 0;
        if (parts.size() >= 3) {
            bool okC = false, okR = false;
            col = parts[2].toInt(&okC);
            row = parts.size() >= 4 ? parts[3].toInt(&okR) : 0;
            if (!okC) col = 0;
            if (!okR) row = 0;
        }
        const QPointF newPos(col * 230 + 40 + 90, 65 + row * 100);
        n->setPos(newPos);
        m_pendingPositions[n->deviceId()] = newPos;
    }
    m_scene->update();

    CenteredMessageBox::information(this, tr("Reset layout"),
                                    tr("Posiciones restablecidas. Pulse Terminar edición "
                                       "y guarde para confirmar."));
}

// ============================================================
// Vista
// ============================================================
void NetworkMapWindow::fitToView()
{
    if (!m_view || !m_scene) return;
    if (m_view->viewport()->width()  <= 0 ||
        m_view->viewport()->height() <= 0) {
        return;
    }
    const QRectF r = m_scene->itemsBoundingRect();
    if (r.isEmpty()) return;
    m_view->fitInView(r.adjusted(-60, -60, 60, 60),
                      Qt::KeepAspectRatio);
}

void NetworkMapWindow::zoomIn()  { if (m_view) m_view->scale(1.2, 1.2); }
void NetworkMapWindow::zoomOut() { if (m_view) m_view->scale(1.0 / 1.2, 1.0 / 1.2); }

// ============================================================
// Menú contextual del nodo
// ============================================================
void NetworkMapWindow::onNodeContextMenu(int deviceId, const QPoint &screenPos)
{
    auto *clickedNode = m_nodes.value(deviceId, nullptr);
    if (!clickedNode) return;

    QMenu menu(this);

    menu.addAction(Icons::getMenu(Icons::Ping),
                   tr("Realizar ping"),
                   this, [this, deviceId]() {
                       emit deviceActionRequested(deviceId, QStringLiteral("ping"));
                   });

    menu.addAction(Icons::getMenu(Icons::Trace),
                   tr("Trazar ruta"),
                   this, [this, deviceId]() {
                       emit deviceActionRequested(deviceId, QStringLiteral("trace"));
                   });

    menu.addAction(Icons::getMenu(Icons::History),
                   tr("Ver historial del dispositivo"),
                   this, [this, deviceId]() {
                       emit deviceActionRequested(deviceId, QStringLiteral("history"));
                   });

    menu.addSeparator();

    menu.addAction(Icons::getMenu(Icons::Telnet),
                   tr("Conectarse por Telnet"),
                   this, [this, deviceId]() {
                       emit deviceActionRequested(deviceId, QStringLiteral("telnet"));
                   });

    menu.addAction(Icons::getMenu(Icons::Ssh),
                   tr("Conectarse por SSH"),
                   this, [this, deviceId]() {
                       emit deviceActionRequested(deviceId, QStringLiteral("ssh"));
                   });

    menu.addAction(Icons::getMenu(Icons::Web),
                   tr("Conectarse por Web"),
                   this, [this, deviceId]() {
                       emit deviceActionRequested(deviceId, QStringLiteral("web"));
                   });

    if (canEdit() && m_editMode) {
        menu.addSeparator();

        QList<MapNodeItem *> targets;
        QList<MapNodeItem *> selectedNodes;
        bool clickedIsSelected = false;

        for (QGraphicsItem *it : m_scene->selectedItems()) {
            if (it->type() != MapNodeItem::Type) continue;
            auto *n = static_cast<MapNodeItem *>(it);
            selectedNodes.append(n);
            if (n == clickedNode) clickedIsSelected = true;
        }

        if (clickedIsSelected && selectedNodes.size() > 1) targets = selectedNodes;
        else                                                targets.append(clickedNode);

        const bool multi = (targets.size() > 1);

        const QString changeText = multi
                                       ? tr("Cambiar icono de %1 dispositivos…").arg(targets.size())
                                       : tr("Cambiar icono…");
        menu.addAction(Icons::getMenu(Icons::Save), changeText,
                       this, [this, targets]() { chooseIconForNodes(targets); });

        bool anyCustom = false;
        for (auto *n : targets)
            if (n && !n->iconPath().isEmpty()) { anyCustom = true; break; }

        if (anyCustom) {
            const QString clearText = multi
                                          ? tr("Restaurar icono por defecto en %1 dispositivos").arg(targets.size())
                                          : tr("Restaurar icono por defecto");
            menu.addAction(Icons::getMenu(Icons::Delete), clearText,
                           this, [this, targets]() { clearIconForNodes(targets); });
        }

        menu.addSeparator();

        if (!multi) {
            menu.addAction(Icons::getMenu(Icons::Plug),
                           tr("Conectar con otro nodo…"),
                           this, [this, deviceId]() { startConnectingFrom(deviceId); });
        }
    }

    menu.exec(screenPos);
}

// ============================================================
// Iconos
// ============================================================
void NetworkMapWindow::chooseIconForNodes(const QList<MapNodeItem *> &nodes)
{
    if (!canEdit() || !m_editMode || nodes.isEmpty()) return;

    QString startDir = QCoreApplication::applicationDirPath();
    if (nodes.size() == 1) {
        const QString current = nodes.first()->iconPath();
        if (!current.isEmpty()) {
            QFileInfo fi(current);
            if (fi.exists()) startDir = fi.absolutePath();
        }
    }

    const QString path = QFileDialog::getOpenFileName(
        this,
        nodes.size() > 1
            ? tr("Seleccionar icono para %1 dispositivos").arg(nodes.size())
            : tr("Seleccionar icono del dispositivo"),
        startDir,
        tr("Iconos (*.svg *.png *.jpg *.jpeg *.bmp *.gif *.ico);;Todos los archivos (*.*)"));
    if (path.isEmpty()) return;

    for (auto *n : nodes) {
        if (!n) continue;
        n->setIconPath(path);
        m_pendingIcons[n->deviceId()] = path;
    }
}

void NetworkMapWindow::clearIconForNodes(const QList<MapNodeItem *> &nodes)
{
    if (!canEdit() || !m_editMode || nodes.isEmpty()) return;

    for (auto *n : nodes) {
        if (!n) continue;
        n->setIconPath(QString());
        m_pendingIcons[n->deviceId()] = QString();
    }
}