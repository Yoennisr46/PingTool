// iconprovider.cpp
#include "iconprovider.h"

#include <QApplication>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QPalette>
#include <QFileInfo>
#include <QDebug>
#include <QSvgRenderer>

namespace {

QString resourceFor(Icons::Id id)
{
    switch (id) {
    case Icons::Back:          return QStringLiteral(":/icons/back.svg");
    case Icons::Search:        return QStringLiteral(":/icons/search.svg");
    case Icons::PingStart:     return QStringLiteral(":/icons/ping-start.svg");
    case Icons::PingStop:      return QStringLiteral(":/icons/ping-stop.svg");
    case Icons::MuteOne:       return QStringLiteral(":/icons/alarm-mute-one.svg");
    case Icons::UnmuteOne:     return QStringLiteral(":/icons/alarm-unmute-one.svg");
    case Icons::MuteAll:       return QStringLiteral(":/icons/alarm-mute-all.svg");
    case Icons::UnmuteAll:     return QStringLiteral(":/icons/alarm-unmute-all.svg");
    case Icons::Save:          return QStringLiteral(":/icons/save.svg");
    case Icons::Exit:          return QStringLiteral(":/icons/exit.svg");
    case Icons::Login:         return QStringLiteral(":/icons/login.svg");
    case Icons::Settings:      return QStringLiteral(":/icons/settings.svg");
    case Icons::Map:           return QStringLiteral(":/icons/map.svg");
    case Icons::Ping:          return QStringLiteral(":/icons/ping.svg");
    case Icons::Discover:      return QStringLiteral(":/icons/discover.svg");
    case Icons::History:       return QStringLiteral(":/icons/history.svg");
    case Icons::DeleteHistory: return QStringLiteral(":/icons/delete-history.svg");
    case Icons::Delete:        return QStringLiteral(":/icons/delete.svg");
    case Icons::Trace:         return QStringLiteral(":/icons/trace.svg");
    case Icons::Telnet:        return QStringLiteral(":/icons/telnet.svg");
    case Icons::Ssh:           return QStringLiteral(":/icons/ssh.svg");
    case Icons::Web:           return QStringLiteral(":/icons/web.svg");
    case Icons::Managed:       return QStringLiteral(":/icons/managed.svg");
    case Icons::Unmanaged:     return QStringLiteral(":/icons/unmanaged.svg");
    case Icons::Help:          return QStringLiteral(":/icons/help.svg");
    case Icons::About:         return QStringLiteral(":/icons/about.svg");
    case Icons::SelectAll:     return QStringLiteral(":/icons/select-all.svg");
    case Icons::Select:        return QStringLiteral(":/icons/select.svg");
    case Icons::DeselectAll:   return QStringLiteral(":/icons/deselect-all.svg");
    case Icons::Refresh:       return QStringLiteral(":/icons/refresh.svg");
    case Icons::Fit:           return QStringLiteral(":/icons/fit.svg");
    case Icons::ZoomIn:        return QStringLiteral(":/icons/zoom-in.svg");
    case Icons::ZoomOut:       return QStringLiteral(":/icons/zoom-out.svg");
    case Icons::Reset:         return QStringLiteral(":/icons/reset.svg");
    case Icons::SaveLayout:    return QStringLiteral(":/icons/save-layout.svg");
    case Icons::Add:           return QStringLiteral(":/icons/add.svg");
    case Icons::Password:      return QStringLiteral(":/icons/password.svg");
    case Icons::Revert:        return QStringLiteral(":/icons/revert.svg");
    case Icons::Plug:          return QStringLiteral(":/icons/plug.svg");
    case Icons::Network:       return QStringLiteral(":/icons/network.svg");
    }
    return QString();
}

QList<Icons::Id> allIds()
{
    return {
        Icons::Back, Icons::Search, Icons::PingStart, Icons::PingStop,
        Icons::MuteOne, Icons::UnmuteOne, Icons::MuteAll, Icons::UnmuteAll,
        Icons::Save, Icons::Exit, Icons::Login,
        Icons::Settings, Icons::Map, Icons::Ping, Icons::Discover,
        Icons::History, Icons::DeleteHistory, Icons::Delete,
        Icons::Trace, Icons::Telnet, Icons::Ssh, Icons::Web,
        Icons::Managed, Icons::Unmanaged,
        Icons::Help, Icons::About,
        Icons::SelectAll, Icons::DeselectAll,
        Icons::Refresh, Icons::Fit, Icons::ZoomIn, Icons::ZoomOut,
        Icons::Reset, Icons::SaveLayout,
        Icons::Add, Icons::Password, Icons::Revert, Icons::Plug,
        Icons::Network
    };
}

const QList<int> kIconSizes = { 16, 20, 24, 32, 40, 48, 64, 96, 128, 256 };

QIcon loadSvgTinted(const QString &path, const QColor &color, bool forMenu)
{
    if (path.isEmpty()) return QIcon();
    if (!QFileInfo::exists(path)) {
        qWarning() << "[Icons] Recurso no encontrado:" << path;
        return QIcon();
    }

    QSvgRenderer renderer(path);
    if (!renderer.isValid()) {
        qWarning() << "[Icons] SVG inválido (¿falta QtSvg?):" << path;
        return QIcon();
    }

    QIcon icon;

    auto renderTinted = [&](int s, const QColor &tintColor) -> QPixmap {
        QPixmap pm(s, s);
        pm.fill(Qt::transparent);
        QPainter p(&pm);
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setRenderHint(QPainter::SmoothPixmapTransform, true);
        renderer.render(&p);
        p.setCompositionMode(QPainter::CompositionMode_SourceIn);
        p.fillRect(pm.rect(), tintColor);
        p.end();
        return pm;
    };

    for (int s : kIconSizes)
        icon.addPixmap(renderTinted(s, color), QIcon::Normal);

    if (forMenu) {
        for (int s : kIconSizes)
            icon.addPixmap(renderTinted(s, Qt::white), QIcon::Active);
    }

    for (int s : kIconSizes)
        icon.addPixmap(renderTinted(s, Qt::white), QIcon::Selected);

    return icon;
}

QPixmap renderBadgePixmap(QSvgRenderer &renderer, int size, const QColor &bg)
{
    QPixmap pm(size, size);
    pm.fill(Qt::transparent);

    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);

    const qreal radius = qMax(2.0, size * 0.22);
    const QRectF bgRect(0.5, 0.5, size - 1.0, size - 1.0);
    p.setPen(Qt::NoPen);
    p.setBrush(bg);
    p.drawRoundedRect(bgRect, radius, radius);

    const qreal padding   = size * 0.10;
    const int   innerSize = qRound(size - 2.0 * padding);
    if (innerSize <= 0) {
        p.end();
        return pm;
    }

    QPixmap inner(innerSize, innerSize);
    inner.fill(Qt::transparent);
    {
        QPainter ip(&inner);
        ip.setRenderHint(QPainter::Antialiasing, true);
        ip.setRenderHint(QPainter::SmoothPixmapTransform, true);
        renderer.render(&ip);
        ip.setCompositionMode(QPainter::CompositionMode_SourceIn);
        ip.fillRect(inner.rect(), Qt::white);
    }
    p.drawPixmap(int(padding), int(padding), inner);
    p.end();

    return pm;
}

QIcon loadSvgBadge(const QString &path, const QColor &bgColor)
{
    if (path.isEmpty()) return QIcon();
    if (!QFileInfo::exists(path)) {
        qWarning() << "[Icons] Recurso no encontrado:" << path;
        return QIcon();
    }

    QSvgRenderer renderer(path);
    if (!renderer.isValid()) {
        qWarning() << "[Icons] SVG inválido (¿falta QtSvg?):" << path;
        return QIcon();
    }

    QIcon icon;
    for (int s : kIconSizes) {
        const QPixmap pm = renderBadgePixmap(renderer, s, bgColor);
        icon.addPixmap(pm, QIcon::Normal);
        icon.addPixmap(pm, QIcon::Active);
        icon.addPixmap(pm, QIcon::Selected);
    }

    const QColor disabledBg(QStringLiteral("#7f8c8d"));
    for (int s : kIconSizes)
        icon.addPixmap(renderBadgePixmap(renderer, s, disabledBg),
                       QIcon::Disabled);

    return icon;
}

QIcon loadSvgRaw(const QString &path)
{
    if (path.isEmpty()) return QIcon();
    if (!QFileInfo::exists(path)) return QIcon();

    QSvgRenderer renderer(path);
    if (!renderer.isValid()) return QIcon();

    QIcon icon;
    const QList<int> sizes = { 16, 24, 32, 48, 64, 96, 128 };
    for (int s : sizes) {
        QPixmap pm(s, s);
        pm.fill(Qt::transparent);
        QPainter p(&pm);
        p.setRenderHint(QPainter::Antialiasing, true);
        renderer.render(&p);
        p.end();
        icon.addPixmap(pm);
    }
    return icon;
}

QColor defaultIconColor()
{
    const QColor window = QApplication::palette().color(QPalette::Window);
    if (window.lightness() < 128)
        return QColor("#e0e0e0");
    return QColor("#3498db");
}

QColor toolbarBadgeColor()
{
    const QColor window = QApplication::palette().color(QPalette::Window);
    if (window.lightness() < 128)
        return QColor("#0e639c");
    return QColor("#2980b9");
}

} // namespace

namespace Icons {

QIcon getRaw(Id id) { return loadSvgRaw(resourceFor(id)); }

QIcon get(Id id, const QColor &tint)
{
    return loadSvgTinted(resourceFor(id), tint, /*forMenu=*/false);
}

QIcon get(Id id) { return get(id, defaultIconColor()); }

QIcon getMenu(Id id, const QColor &tint)
{
    return loadSvgTinted(resourceFor(id), tint, /*forMenu=*/true);
}

QIcon getMenu(Id id) { return getMenu(id, defaultIconColor()); }

QIcon getToolbarBadge(Id id, const QColor &tint)
{
    const QColor bg = tint.isValid() ? tint : toolbarBadgeColor();
    return loadSvgBadge(resourceFor(id), bg);
}

QIcon getToolbarBadge(Id id)
{
    return loadSvgBadge(resourceFor(id), toolbarBadgeColor());
}

// ---------- Icono de la aplicación ----------
QIcon appIcon()
{
    const QString path = resourceFor(Icons::Network);
    if (path.isEmpty() || !QFileInfo::exists(path))
        return QIcon();

    QSvgRenderer renderer(path);
    if (!renderer.isValid())
        return get(Icons::Network);

    const QColor tint = defaultIconColor();
    QIcon icon;

    auto render = [&](int s) -> QPixmap {
        QPixmap pm(s, s);
        pm.fill(Qt::transparent);
        QPainter p(&pm);
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setRenderHint(QPainter::SmoothPixmapTransform, true);
        renderer.render(&p);
        p.setCompositionMode(QPainter::CompositionMode_SourceIn);
        p.fillRect(pm.rect(), tint);
        p.end();
        return pm;
    };

    for (int s : { 16, 24, 32, 48, 64, 96, 128, 256, 512 })
        icon.addPixmap(render(s));

    return icon;
}

void printMissingResources()
{
    QStringList missing;
    for (Id id : allIds()) {
        const QString path = resourceFor(id);
        if (!QFileInfo::exists(path) || !QSvgRenderer(path).isValid())
            missing << path;
    }
    if (missing.isEmpty()) {
        qInfo() << "[Icons] Todos los SVG cargados correctamente ("
                << allIds().size() << "iconos).";
    } else {
        qWarning().noquote()
        << QString("[Icons] FALTAN %1 SVG. Los widgets afectados "
                   "quedarán sin icono visible.").arg(missing.size());
        for (const QString &m : missing)
            qWarning().noquote() << "   -" << m;
    }
}

} // namespace Icons