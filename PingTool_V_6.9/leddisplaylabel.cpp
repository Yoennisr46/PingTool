// leddisplaylabel.cpp
#include "leddisplaylabel.h"

#include <QVariantAnimation>
#include <QPainter>
#include <QPaintEvent>
#include <QShowEvent>
#include <QHideEvent>
#include <QFont>
#include <QFontMetricsF>
#include <QTime>
#include <QTimer>
#include <QtMath>

namespace {

QColor mixColor(const QColor &a, const QColor &b, qreal t)
{
    t = qBound(0.0, t, 1.0);
    return QColor(
        qRound(a.red()   + (b.red()   - a.red())   * t),
        qRound(a.green() + (b.green() - a.green()) * t),
        qRound(a.blue()  + (b.blue()  - a.blue())  * t));
}

bool isLedGlyph(QChar c)
{
    const ushort u = c.unicode();
    return u == 0x25CF || u == 0x25CB   // ● ○
           || u == 0x2B24                   // ⬤
           || u == 0x26AB || u == 0x26AA   // ⚫ ⚪
           || u == 0x25C6 || u == 0x25C7   // ◆ ◇
           || u == 0x2726 || u == 0x2727   // ✦ ✧
           || u == 0x26A0                   // ⚠
           || u == 0x2715 || u == 0x2716;  // ✕ ✖
}

} // namespace

LedDisplayLabel::LedDisplayLabel(QWidget *parent)
    : QWidget(parent)
{
    setFixedSize(150, 24);
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    setAttribute(Qt::WA_StyledBackground, false);

    m_anim = new QVariantAnimation(this);
    m_anim->setDuration(2000);
    m_anim->setKeyValueAt(0.0, 0.15);
    m_anim->setKeyValueAt(0.5, 1.00);
    m_anim->setKeyValueAt(1.0, 0.15);
    m_anim->setLoopCount(-1);
    m_anim->setEasingCurve(QEasingCurve::InOutSine);

    connect(m_anim, &QVariantAnimation::valueChanged,
            this, [this](const QVariant &v) {
                m_glowLevel = v.toReal();
                if (isVisible()) update();
            });

    m_anim->start();

    m_cycleTimer = new QTimer(this);
    m_cycleTimer->setInterval(4000);
    connect(m_cycleTimer, &QTimer::timeout,
            this, &LedDisplayLabel::advanceMode);

    m_clockTimer = new QTimer(this);
    m_clockTimer->setInterval(1000);
    connect(m_clockTimer, &QTimer::timeout, this, [this]() {
        if (m_enabledModes.isEmpty()) return;
        if (m_currentModeIndex < 0 ||
            m_currentModeIndex >= m_enabledModes.size()) return;
        if (m_enabledModes[m_currentModeIndex] == Clock)
            update();
    });
    m_clockTimer->start();

    // Por defecto: los 3 modos rotando cada 4 s.
    m_enabledModes = { MasterFollower, Connection, Clock };
    m_cycleTimer->start();

    updateTooltip();
}

void LedDisplayLabel::setLeaderState(bool isLeader)
{
    if (m_isLeader == isLeader) return;
    m_isLeader = isLeader;
    updateTooltip();
    update();
}

void LedDisplayLabel::setConnectionState(bool connected)
{
    if (m_connected == connected) return;
    m_connected = connected;
    updateTooltip();
    update();
}

void LedDisplayLabel::setEnabledModes(const QList<Mode> &modes, int cycleMs)
{
    m_enabledModes = modes;
    m_currentModeIndex = 0;
    if (m_cycleTimer) {
        m_cycleTimer->setInterval(qMax(1000, cycleMs));
        if (modes.size() > 1) m_cycleTimer->start();
        else                  m_cycleTimer->stop();
    }
    updateTooltip();
    update();
}

void LedDisplayLabel::setPulseEnabled(bool enabled)
{
    if (!m_anim) return;
    if (enabled && m_anim->state() != QAbstractAnimation::Running)
        m_anim->start();
    else if (!enabled && m_anim->state() == QAbstractAnimation::Running) {
        m_anim->stop();
        m_glowLevel = 1.0;
        update();
    }
}

void LedDisplayLabel::showEvent(QShowEvent *e)
{
    QWidget::showEvent(e);
    if (m_anim && m_anim->state() != QAbstractAnimation::Running)
        m_anim->start();
    if (m_cycleTimer && m_enabledModes.size() > 1 && !m_cycleTimer->isActive())
        m_cycleTimer->start();
    if (m_clockTimer && !m_clockTimer->isActive())
        m_clockTimer->start();
}

void LedDisplayLabel::hideEvent(QHideEvent *e)
{
    QWidget::hideEvent(e);
    if (m_anim)       m_anim->stop();
    if (m_cycleTimer) m_cycleTimer->stop();
    if (m_clockTimer) m_clockTimer->stop();
}

void LedDisplayLabel::advanceMode()
{
    if (m_enabledModes.size() <= 1) return;
    m_currentModeIndex = (m_currentModeIndex + 1) % m_enabledModes.size();
    update();
}

LedDisplayLabel::Display LedDisplayLabel::currentDisplay() const
{
    if (m_enabledModes.isEmpty())
        return { QStringLiteral("● PINGTOOL"),
                QColor("#0d2818"), QColor("#3dff7f") };

    switch (m_enabledModes[m_currentModeIndex]) {
    case MasterFollower:
        if (m_isLeader)
            return { QStringLiteral("● MÁSTER"),
                    QColor("#0d2818"), QColor("#3dff7f") };
        return { QStringLiteral("○ ESPERA"),
                QColor("#2b2000"), QColor("#ffc040") };

    case Connection:
        if (m_connected)
            return { QStringLiteral("● CONECTADO"),
                    QColor("#0d2818"), QColor("#3dff7f") };
        return { QStringLiteral("⚠ SIN CONEXIÓN"),
                QColor("#2b0000"), QColor("#ff5555") };

    case Clock: {
        const QString ts = QTime::currentTime().toString("HH:mm:ss");
        return { QStringLiteral("● ") + ts,
                QColor("#0d1828"), QColor("#40c8ff") };
    }
    }
    return { QString(), QColor(), QColor() };
}

void LedDisplayLabel::updateTooltip()
{
    QStringList parts;
    if (m_enabledModes.contains(MasterFollower))
        parts << QObject::tr("Líder: <b>%1</b>")
                     .arg(m_isLeader ? QObject::tr("MÁSTER")
                                     : QObject::tr("ESPERA"));
    if (m_enabledModes.contains(Connection))
        parts << QObject::tr("Conexión: <b>%1</b>")
                     .arg(m_connected ? QObject::tr("CONECTADO")
                                      : QObject::tr("SIN CONEXIÓN"));
    if (m_enabledModes.size() > 1)
        parts << QObject::tr("<i>Cicla cada %1 s entre %2 modos</i>")
                     .arg(m_cycleTimer->interval() / 1000)
                     .arg(m_enabledModes.size());
    setToolTip(parts.join("<br>"));
}

void LedDisplayLabel::paintEvent(QPaintEvent *)
{
    const Display d = currentDisplay();

    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::TextAntialiasing, true);

    const QRectF r = QRectF(rect()).adjusted(2.0, 2.0, -2.0, -2.0);
    const qreal radius = 4.0;

    const QColor bg = mixColor(d.bg.darker(350), d.bg, m_glowLevel);
    p.setPen(Qt::NoPen);
    p.setBrush(bg);
    p.drawRoundedRect(r, radius, radius);

    if (m_glowLevel > 0.3) {
        const qreal glowAlpha = ((m_glowLevel - 0.3) / 0.7) * 0.35;
        QColor glow = d.fg;
        glow.setAlphaF(glowAlpha);
        QPen glowPen(glow);
        glowPen.setWidthF(1.5);
        p.setPen(glowPen);
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(r.adjusted(1.5, 1.5, -1.5, -1.5),
                          radius - 1.0, radius - 1.0);
    }

    QColor borderColor = d.fg;
    borderColor.setAlphaF(0.55 + 0.45 * m_glowLevel);
    QPen borderPen(borderColor);
    borderPen.setWidthF(2.0);
    p.setPen(borderPen);
    p.setBrush(Qt::NoBrush);
    p.drawRoundedRect(r, radius, radius);

    QFont f = font();
    f.setFamily(QStringLiteral("Consolas"));
    f.setStyleHint(QFont::Monospace);
    f.setPointSizeF(9.0);
    f.setBold(true);
    f.setLetterSpacing(QFont::AbsoluteSpacing, 2.0);
    p.setFont(f);

    QString ledChar, rest;
    if (!d.text.isEmpty() && isLedGlyph(d.text.at(0))) {
        ledChar = d.text.left(1);
        rest    = d.text.mid(1);
    } else {
        rest    = d.text;
    }

    if (ledChar.isEmpty()) {
        p.setPen(d.fg);
        p.drawText(rect(), Qt::AlignCenter, rest);
        return;
    }

    const QFontMetricsF fm(f);
    const qreal wLed   = fm.horizontalAdvance(ledChar);
    const qreal wRest  = fm.horizontalAdvance(rest);
    const qreal totalW = wLed + wRest;
    const qreal startX = rect().center().x() - totalW / 2.0;

    QColor ledColor = d.fg;
    ledColor.setAlphaF(0.25 + 0.75 * m_glowLevel);
    p.setPen(ledColor);
    p.drawText(QRectF(startX, rect().top(), wLed, rect().height()),
               Qt::AlignVCenter | Qt::AlignLeft, ledChar);

    p.setPen(d.fg);
    p.drawText(QRectF(startX + wLed, rect().top(), wRest, rect().height()),
               Qt::AlignVCenter | Qt::AlignLeft, rest);
}