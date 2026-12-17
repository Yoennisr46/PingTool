// leddisplaylabel.h
#ifndef LEDDISPLAYLABEL_H
#define LEDDISPLAYLABEL_H

#include <QWidget>
#include <QColor>
#include <QString>
#include <QList>

class QVariantAnimation;
class QTimer;

// Indicador tipo "LED" con pulso suave y MÚLTIPLES MODOS.
//
// Modos disponibles:
//   - MasterFollower : ● MÁSTER  /  ○ ESPERA
//   - Connection     : ● CONECTADO  /  ⚠ SIN CONEXIÓN
//   - Clock          : ● HH:MM:SS
//
// El widget rota automáticamente entre los modos habilitados con
// `setEnabledModes(modes, cycleMs)`. Cada modo se dibuja con su propia
// paleta (bg/fg). El glifo LED inicial (●/○/⚠) parpadea con el pulso;
// el resto del texto se mantiene a plena intensidad.
class LedDisplayLabel : public QWidget
{
    Q_OBJECT
public:
    enum Mode {
        MasterFollower,
        Connection,
        Clock
    };

    explicit LedDisplayLabel(QWidget *parent = nullptr);

    void setLeaderState(bool isLeader);
    void setConnectionState(bool connected);

    // Configura qué modos rotan y cada cuántos ms.
    void setEnabledModes(const QList<Mode> &modes, int cycleMs = 4000);

    void setPulseEnabled(bool enabled);

    QSize sizeHint()        const override { return QSize(150, 24); }
    QSize minimumSizeHint() const override { return QSize(120, 22); }

protected:
    void paintEvent(QPaintEvent *event) override;
    void showEvent(QShowEvent *event) override;
    void hideEvent(QHideEvent *event) override;

private:
    struct Display {
        QString text;
        QColor  bg;
        QColor  fg;
    };
    Display currentDisplay() const;
    void    updateTooltip();
    void    advanceMode();

    bool m_isLeader  = false;
    bool m_connected = true;

    QList<Mode> m_enabledModes;
    int         m_currentModeIndex = 0;

    QTimer *m_cycleTimer = nullptr;
    QTimer *m_clockTimer = nullptr;

    qreal m_glowLevel = 1.0;
    QVariantAnimation *m_anim = nullptr;
};

#endif // LEDDISPLAYLABEL_H