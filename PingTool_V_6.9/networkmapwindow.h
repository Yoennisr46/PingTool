// networkmapwindow.h
#ifndef NETWORKMAPWINDOW_H
#define NETWORKMAPWINDOW_H

#include <QDialog>
#include <QSqlDatabase>
#include <QGraphicsView>
#include <QGraphicsScene>
#include <QGraphicsItem>
#include <QGraphicsPathItem>
#include <QHash>
#include <QList>
#include <QColor>
#include <QPointF>
#include <QTimer>
#include <QPixmap>

class QGraphicsSceneMouseEvent;
class QGraphicsSceneHoverEvent;
class QGraphicsSceneContextMenuEvent;
class QShowEvent;
class QLabel;
class QPushButton;
class MapEdgeItem;

// ============================================================
// Nodo circular que representa un dispositivo (ARRASTRABLE)
// ============================================================
class MapNodeItem : public QGraphicsItem {
public:
    enum { Type = UserType + 1 };
    int type() const override { return Type; }

    explicit MapNodeItem(int deviceId,
                         const QString &ip,
                         const QString &desc,
                         const QString &state,
                         const QString &adminState,
                         bool alarmActive,
                         const QString &iconPath,
                         QGraphicsItem *parent = nullptr);

    QRectF boundingRect() const override;
    QPainterPath shape() const override;
    void paint(QPainter *painter,
               const QStyleOptionGraphicsItem *option,
               QWidget *widget) override;

    int     deviceId()    const { return m_id; }
    QString ip()          const { return m_ip; }
    QString description() const { return m_desc; }
    QString iconPath()    const { return m_iconPath; }

    void setIconPath(const QString &path);

    void  setRadius(qreal r) { prepareGeometryChange(); m_radius = r; }
    qreal radius()  const    { return m_radius; }

    void attachEdge(MapEdgeItem *edge);
    void detachEdge(MapEdgeItem *edge);

protected:
    void hoverEnterEvent(QGraphicsSceneHoverEvent *event) override;
    void hoverLeaveEvent(QGraphicsSceneHoverEvent *event) override;
    QVariant itemChange(GraphicsItemChange change, const QVariant &value) override;

private:
    int     m_id;
    QString m_ip;
    QString m_desc;
    QString m_state;
    QString m_adminState;
    bool    m_alarmActive;
    qreal   m_radius  = 30;
    bool    m_hovered = false;

    QString m_iconPath;
    mutable QPixmap m_iconCache;
    mutable qreal   m_iconCacheRadius = -1;

    QList<MapEdgeItem*> m_edges;

    QColor stateColor() const;
    QPixmap renderIconPixmap() const;
};

// ============================================================
// Arista padre → hijo
//
// Se amplía `shape()` con un QPainterPathStroker para que la arista
// sea fácilmente clickeable (clic derecho para eliminarla en modo
// edición).
// ============================================================
class MapEdgeItem : public QGraphicsPathItem {
public:
    MapEdgeItem(MapNodeItem *from, MapNodeItem *to, QGraphicsItem *parent = nullptr);
    ~MapEdgeItem() override;

    void detachFromNodes();
    void updateGeometry();

    MapNodeItem *from() const { return m_from; }
    MapNodeItem *to()   const { return m_to; }

    int parentId() const;
    int childId()  const;

    QPainterPath shape() const override;

private:
    MapNodeItem *m_from = nullptr;
    MapNodeItem *m_to   = nullptr;
};

// ============================================================
// Escena que emite doble-clic, movimiento, menú contextual y
// eventos de conexión (dibujo de aristas).
// ============================================================
class NetworkMapScene : public QGraphicsScene {
    Q_OBJECT
public:
    using QGraphicsScene::QGraphicsScene;

    void notifyNodeMoved(int deviceId, const QPointF &pos);

    // Modo "conectar arista": el siguiente clic izquierdo sobre un nodo
    // emite connectionTargetClicked(); si el clic cae fuera de un nodo,
    // emite connectionCancelled().
    void setConnectingMode(bool on, int fromDeviceId = -1);
    bool isConnectingMode() const { return m_connectingMode; }

signals:
    void nodeDoubleClicked(int deviceId);
    void nodeMoved(int deviceId, const QPointF &pos);
    void nodeContextMenuRequested(int deviceId, const QPoint &screenPos);

    // Menú contextual sobre una arista (clic derecho en la línea).
    void edgeContextMenuRequested(int parentId, int childId,
                                  const QPoint &screenPos);

    // Resultado del modo "conectar arista".
    void connectionTargetClicked(int targetDeviceId);
    void connectionCancelled();

protected:
    void mouseDoubleClickEvent(QGraphicsSceneMouseEvent *event) override;
    void contextMenuEvent(QGraphicsSceneContextMenuEvent *event) override;
    void mousePressEvent(QGraphicsSceneMouseEvent *event) override;

private:
    bool m_connectingMode   = false;
    int  m_connectingFromId = -1;
};

// ============================================================
// Diálogo principal del mapa
// ============================================================
class NetworkMapWindow : public QDialog {
    Q_OBJECT
public:
    explicit NetworkMapWindow(QSqlDatabase db,
                              int privilegeLevel,
                              QWidget *parent = nullptr);
    ~NetworkMapWindow() override;

signals:
    void deviceActivated(int deviceId);

    // [NEW] Acción solicitada desde el menú contextual de un nodo.
    // Valores de `action`:
    //   "ping"     → Realizar ping continuo
    //   "trace"    → Trazar ruta
    //   "history"  → Ver historial del dispositivo
    //   "telnet"   → Conectarse por Telnet
    //   "ssh"      → Conectarse por SSH
    //   "web"      → Conectarse por Web
    //   "mute_alarm"   → Desactivar la alarma del dispositivo
    //   "unmute_alarm" → Activar la alarma del dispositivo
    //   "manage"       → Marcar como dispositivo administrado
    //   "unmanage"     → Marcar como dispositivo NO administrado
    void deviceActionRequested(int deviceId, const QString &action);

protected:
    bool eventFilter(QObject *obj, QEvent *ev) override;
    void done(int r) override;
    void showEvent(QShowEvent *event) override;

private slots:
    void reload();
    void fitToView();
    void zoomIn();
    void zoomOut();
    void resetLayout();
    void onNodeContextMenu(int deviceId, const QPoint &screenPos);
    void onEdgeContextMenu(int parentId, int childId, const QPoint &screenPos);
    void onEditModeClicked();
    void onConnectionTargetClicked(int targetDeviceId);
    void onConnectionCancelled();
    void onMapRefreshTimer();

private:
    QSqlDatabase       db;
    int                m_privilegeLevel = 1;
    QGraphicsView     *m_view  = nullptr;
    NetworkMapScene   *m_scene = nullptr;
    QHash<int, MapNodeItem *> m_nodes;
    QList<MapEdgeItem *>      m_edges;

    QLabel      *m_hintLabel   = nullptr;
    QPushButton *m_btnReload   = nullptr;
    QPushButton *m_btnFit      = nullptr;
    QPushButton *m_btnEditMode = nullptr;
    QPushButton *m_btnReset    = nullptr;

    QTimer *m_refreshTimer = nullptr;

    bool m_firstShowDone    = false;
    bool m_editMode         = false;
    int  m_connectingFromId = -1;

    // [NEW] Estado de la tecla Space (pan temporal).
    bool m_spaceHeld = false;

    // Cambios pendientes (solo existen en modo edición)
    QHash<int, QPointF> m_pendingPositions;
    QHash<int, QString> m_pendingIcons;
    QHash<int, int>     m_pendingParentIds;

    bool canEdit() const { return m_privilegeLevel >= 3; }
    bool hasPendingChanges() const;

    void buildScene();
    void clearScene();
    void reloadPreservingView();

    // --- Ciclo de edición ---
    void enterEditMode();
    void exitEditMode();
    bool applyPendingChanges();     // devuelve true si todo fue OK
    void discardPendingChanges();
    void setButtonsForEditMode(bool editing);
    void updateHintLabel();

    // --- Conexiones ---
    void startConnectingFrom(int deviceId);
    void finishConnectingTo(int targetDeviceId);
    void cancelConnecting();

    // --- Iconos ---
    void chooseIconForNodes(const QList<MapNodeItem *> &nodes);
    void clearIconForNodes(const QList<MapNodeItem *> &nodes);

    // Lee el valor de `timers.mapRefreshTimer` (segundos).
    int loadRefreshInterval();
};

#endif // NETWORKMAPWINDOW_H