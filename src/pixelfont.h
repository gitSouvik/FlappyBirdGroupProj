#pragma once

#include <QColor>
#include <QPainter>
#include <QString>
#include <QStringList>

namespace PixelFont {

static constexpr int ADV = 6;
static constexpr int LEFT = 0;
static constexpr int CENTER = 1;
static constexpr int RIGHT = 2;
static constexpr quint32 SHADOW = 0xFF050818u;

inline QColor colorFromArgb(quint32 c) {
    return QColor((c >> 16) & 0xFF, (c >> 8) & 0xFF, c & 0xFF, (c >> 24) & 0xFF);
}

int width(const QString& s, int scale);
int height(int scale);

void draw(QPainter& p, const QString& text, float x, float y, int scale, quint32 color,
          int align = CENTER, bool shadow = true);

void drawOutlined(QPainter& p, const QString& text, float x, float y, int scale,
                  quint32 fill, quint32 outline, int align = CENTER);

void drawGradient(QPainter& p, const QString& text, float x, float y, int scale,
                  quint32 top, quint32 bottom, quint32 outline, int align = CENTER);

int fit(const QString& text, float maxW, int maxScale);
QStringList wrap(const QString& text, int scale, float maxW);

}  // namespace PixelFont
