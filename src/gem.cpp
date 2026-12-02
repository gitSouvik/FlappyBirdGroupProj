#include "gem.h"
#include <QPainterPath>
#include <QPen>
#include <algorithm>
#include <cmath>

namespace Gem {

static constexpr quint32 kLight = 0xFFC8FAFFu;
static constexpr quint32 kMid   = 0xFF48D0F8u;
static constexpr quint32 kMain  = 0xFF2A9CE8u;
static constexpr quint32 kDark  = 0xFF1A62C0u;
static constexpr quint32 kDeep  = 0xFF123C90u;
static constexpr quint32 kLine  = 0xFF08224Eu;

static QColor al(quint32 col, float a) {
    const int baseA = static_cast<int>((col >> 24) & 0xFFu);
    const int v = static_cast<int>(baseA * std::clamp(a, 0.0f, 1.0f));
    return QColor((col >> 16) & 0xFF, (col >> 8) & 0xFF, col & 0xFF, v);
}

static void tri(QPainter& p, float cx, float cy, float r, const QColor& col,
                float x1, float y1, float x2, float y2, float x3, float y3) {
    QPainterPath path;
    path.moveTo(cx + x1 * r, cy + y1 * r);
    path.lineTo(cx + x2 * r, cy + y2 * r);
    path.lineTo(cx + x3 * r, cy + y3 * r);
    path.closeSubpath();
    p.fillPath(path, col);
}

static void quad(QPainter& p, float cx, float cy, float r, const QColor& col,
                 float x1, float y1, float x2, float y2, float x3, float y3, float x4, float y4) {
    QPainterPath path;
    path.moveTo(cx + x1 * r, cy + y1 * r);
    path.lineTo(cx + x2 * r, cy + y2 * r);
    path.lineTo(cx + x3 * r, cy + y3 * r);
    path.lineTo(cx + x4 * r, cy + y4 * r);
    path.closeSubpath();
    p.fillPath(path, col);
}

void draw(QPainter& p, float cx0, float cy0, float r, float t, float alpha) {
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    const float cx = cx0;
    const float cy = cy0 - r * 0.15f;

    // crown
    tri(p, cx, cy, r, al(kMid, alpha), -0.55f, -0.7f, -1.0f, -0.2f, -0.3f, -0.2f);
    quad(p, cx, cy, r, al(kLight, alpha), -0.55f, -0.7f, 0.55f, -0.7f, 0.3f, -0.2f, -0.3f, -0.2f);
    tri(p, cx, cy, r, al(kMain, alpha), 0.55f, -0.7f, 1.0f, -0.2f, 0.3f, -0.2f);

    // pavilion
    tri(p, cx, cy, r, al(kMain, alpha), -1.0f, -0.2f, -0.3f, -0.2f, 0.0f, 1.0f);
    tri(p, cx, cy, r, al(kMid, alpha), -0.3f, -0.2f, 0.3f, -0.2f, 0.0f, 1.0f);
    tri(p, cx, cy, r, al(kDark, alpha), 0.3f, -0.2f, 1.0f, -0.2f, 0.0f, 1.0f);

    // facet lines
    QPen pen(al(kDeep, alpha), std::max(1.0f, r * 0.06f), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    p.setPen(pen);
    p.setBrush(Qt::NoBrush);
    p.drawLine(QPointF(cx - r, cy - 0.2f * r), QPointF(cx + r, cy - 0.2f * r));
    p.drawLine(QPointF(cx - 0.3f * r, cy - 0.2f * r), QPointF(cx, cy + r));
    p.drawLine(QPointF(cx + 0.3f * r, cy - 0.2f * r), QPointF(cx, cy + r));
    p.drawLine(QPointF(cx - 0.55f * r, cy - 0.7f * r), QPointF(cx - 0.3f * r, cy - 0.2f * r));
    p.drawLine(QPointF(cx + 0.55f * r, cy - 0.7f * r), QPointF(cx + 0.3f * r, cy - 0.2f * r));

    // outline
    QPainterPath outline;
    outline.moveTo(cx - 0.55f * r, cy - 0.7f * r);
    outline.lineTo(cx + 0.55f * r, cy - 0.7f * r);
    outline.lineTo(cx + r, cy - 0.2f * r);
    outline.lineTo(cx, cy + r);
    outline.lineTo(cx - r, cy - 0.2f * r);
    outline.closeSubpath();
    pen.setWidthF(std::max(1.0f, r * 0.12f));
    pen.setColor(al(kLine, alpha));
    p.setPen(pen);
    p.drawPath(outline);

    // twinkle
    const float s = 0.5f + 0.5f * std::sin(t * 5.0f);
    const float sx = cx - 0.38f * r;
    const float sy = cy - 0.46f * r;
    const float L = r * (0.16f + 0.2f * s);
    pen.setWidthF(std::max(1.0f, r * 0.09f));
    pen.setColor(al(0xFFFFFFFFu, alpha * (0.4f + 0.6f * s)));
    p.setPen(pen);
    p.drawLine(QPointF(sx - L, sy), QPointF(sx + L, sy));
    p.drawLine(QPointF(sx, sy - L), QPointF(sx, sy + L));
    p.restore();
}

}  // namespace Gem
