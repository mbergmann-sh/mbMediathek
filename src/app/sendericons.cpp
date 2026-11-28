// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Michael Bergmann
#include "sendericons.h"

#include <QColor>
#include <QFont>
#include <QFontMetricsF>
#include <QHash>
#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>

namespace {

struct Style {
    const char *label;
    QRgb color;
};

// Colours are this program's own choice, one per broadcaster family.
Style styleFor(const QString &sender)
{
    const QString s = sender.toUpper();
    static const QHash<QString, Style> known = {
        {QStringLiteral("ARD"), {"ARD", 0x1f4e9c}},
        {QStringLiteral("ARD-ALPHA"), {"alpha", 0x2f6fb8}},
        {QStringLiteral("TAGESSCHAU24"), {"ts24", 0x23407a}},
        {QStringLiteral("ONE"), {"ONE", 0xb0306a}},
        {QStringLiteral("ZDF"), {"ZDF", 0xe8701a}},
        {QStringLiteral("ZDF-TIVI"), {"tivi", 0xf29a2e}},
        {QStringLiteral("ZDFNEO"), {"neo", 0xd2551a}},
        {QStringLiteral("ZDFINFO"), {"info", 0xb85a1c}},
        {QStringLiteral("3SAT"), {"3sat", 0xc4262e}},
        {QStringLiteral("PHOENIX"), {"phoe", 0x2a8bc9}},
        {QStringLiteral("KIKA"), {"KiKA", 0x6abf2a}},
        {QStringLiteral("FUNK.NET"), {"funk", 0x6b6b6b}},
        {QStringLiteral("BR"), {"BR", 0x0f6fc6}},
        {QStringLiteral("HR"), {"HR", 0x0b72b5}},
        {QStringLiteral("MDR"), {"MDR", 0x1b5aa6}},
        {QStringLiteral("NDR"), {"NDR", 0x174a8c}},
        {QStringLiteral("RBB"), {"RBB", 0xd4202a}},
        {QStringLiteral("RADIO BREMEN TV"), {"RB", 0x2aa36b}},
        {QStringLiteral("RBTV"), {"RB", 0x2aa36b}},
        {QStringLiteral("SR"), {"SR", 0x1d7ccf}},
        {QStringLiteral("SWR"), {"SWR", 0x0b3c7c}},
        {QStringLiteral("WDR"), {"WDR", 0x00468c}},
        {QStringLiteral("DW"), {"DW", 0x0b5fa5}},
        {QStringLiteral("ORF"), {"ORF", 0xb3121b}},
        {QStringLiteral("SRF"), {"SRF", 0x9c1a22}},
        {QStringLiteral("SRF.PODCAST"), {"SRF", 0x7a2a6e}},
    };
    const auto it = known.constFind(s);
    if (it != known.constEnd())
        return it.value();
    if (s.startsWith(QLatin1String("ARTE")))
        return {"arte", 0xe2401f};
    return {nullptr, 0};
}

QColor fallbackColor(const QString &sender)
{
    // Stable colour from the name so that unknown channels still look distinct.
    const int hue = int(qHash(sender.toUpper(), 0x6d62) % 360);
    return QColor::fromHsl(hue, 120, 95);
}

QPixmap paintBadge(const QString &text, const QColor &color, qreal dpr)
{
    const QSize logical = SenderIcons::badgeSize();
    QPixmap pm(logical * dpr);
    pm.setDevicePixelRatio(dpr);
    pm.fill(Qt::transparent);

    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::TextAntialiasing);
    const QRectF r = QRectF(QPointF(0, 0), QSizeF(logical)).adjusted(0.5, 0.5, -0.5, -0.5);
    QLinearGradient g(r.topLeft(), r.bottomLeft());
    g.setColorAt(0, color.lighter(118));
    g.setColorAt(1, color.darker(112));
    QPainterPath path;
    path.addRoundedRect(r, 4, 4);
    p.fillPath(path, g);
    p.setPen(QPen(color.darker(140), 1));
    p.drawPath(path);

    QFont f;
    f.setBold(true);
    f.setPixelSize(int(logical.height() * 0.68));
    // shrink long labels until they fit
    while (f.pixelSize() > 6 && QFontMetricsF(f).horizontalAdvance(text) > r.width() - 4)
        f.setPixelSize(f.pixelSize() - 1);
    p.setFont(f);
    p.setPen(Qt::white);
    p.drawText(r, Qt::AlignCenter, text);
    return pm;
}

} // namespace

QIcon SenderIcons::playIcon()
{
    // Blue play button that stays visible on light and dark themes.
    QIcon icon;
    for (int size : {16, 24, 32, 48, 64}) {
        QPixmap pm(size, size);
        pm.fill(Qt::transparent);
        QPainter p(&pm);
        p.setRenderHint(QPainter::Antialiasing);
        const qreal m = size * 0.08;
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0x37, 0x94, 0xff));
        p.drawEllipse(QRectF(m, m, size - 2 * m, size - 2 * m));
        QPainterPath tri;
        tri.moveTo(size * 0.40, size * 0.29);
        tri.lineTo(size * 0.40, size * 0.71);
        tri.lineTo(size * 0.73, size * 0.50);
        tri.closeSubpath();
        p.setBrush(Qt::white);
        p.drawPath(tri);
        p.end();
        icon.addPixmap(pm);
    }
    return icon;
}

QSize SenderIcons::badgeSize()
{
    return QSize(34, 16);
}

QString SenderIcons::shortLabel(const QString &sender)
{
    const Style st = styleFor(sender);
    if (st.label)
        return QString::fromLatin1(st.label);
    QString t = sender.trimmed();
    if (t.size() > 4)
        t = t.left(4);
    return t;
}

QIcon SenderIcons::icon(const QString &sender)
{
    static QHash<QString, QIcon> cache;
    if (sender.isEmpty())
        return QIcon();
    const auto it = cache.constFind(sender);
    if (it != cache.constEnd())
        return it.value();

    const Style st = styleFor(sender);
    const QColor color = st.label ? QColor(st.color) : fallbackColor(sender);
    const QString label = shortLabel(sender);
    QIcon icon;
    icon.addPixmap(paintBadge(label, color, 1.0));
    icon.addPixmap(paintBadge(label, color, 2.0));
    cache.insert(sender, icon);
    return icon;
}
