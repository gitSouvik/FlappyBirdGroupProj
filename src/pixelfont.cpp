#include "pixelfont.h"
#include <QCache>
#include <QImage>
#include <QPixmap>
#include <algorithm>
#include <array>
#include <cmath>

namespace PixelFont {

namespace {

using Glyph = std::array<quint8, 7>;

struct FontTable {
    Glyph lut[128]{};
    bool has[128]{};

    FontTable() {
        auto g = [&](char ch, quint8 a, quint8 b, quint8 c, quint8 d, quint8 e, quint8 f, quint8 h) {
            const auto u = static_cast<unsigned char>(ch);
            if (u < 128) {
                lut[u] = {a, b, c, d, e, f, h};
                has[u] = true;
            }
        };
        g(' ', 0, 0, 0, 0, 0, 0, 0);
        g('A', 0x0E, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11);
        g('B', 0x1E, 0x11, 0x11, 0x1E, 0x11, 0x11, 0x1E);
        g('C', 0x0E, 0x11, 0x10, 0x10, 0x10, 0x11, 0x0E);
        g('D', 0x1E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x1E);
        g('E', 0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x1F);
        g('F', 0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x10);
        g('G', 0x0E, 0x11, 0x10, 0x17, 0x11, 0x11, 0x0F);
        g('H', 0x11, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11);
        g('I', 0x0E, 0x04, 0x04, 0x04, 0x04, 0x04, 0x0E);
        g('J', 0x07, 0x02, 0x02, 0x02, 0x02, 0x12, 0x0C);
        g('K', 0x11, 0x12, 0x14, 0x18, 0x14, 0x12, 0x11);
        g('L', 0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x1F);
        g('M', 0x11, 0x1B, 0x15, 0x15, 0x11, 0x11, 0x11);
        g('N', 0x11, 0x11, 0x19, 0x15, 0x13, 0x11, 0x11);
        g('O', 0x0E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E);
        g('P', 0x1E, 0x11, 0x11, 0x1E, 0x10, 0x10, 0x10);
        g('Q', 0x0E, 0x11, 0x11, 0x11, 0x15, 0x12, 0x0D);
        g('R', 0x1E, 0x11, 0x11, 0x1E, 0x14, 0x12, 0x11);
        g('S', 0x0F, 0x10, 0x10, 0x0E, 0x01, 0x01, 0x1E);
        g('T', 0x1F, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04);
        g('U', 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E);
        g('V', 0x11, 0x11, 0x11, 0x11, 0x11, 0x0A, 0x04);
        g('W', 0x11, 0x11, 0x11, 0x15, 0x15, 0x1B, 0x11);
        g('X', 0x11, 0x11, 0x0A, 0x04, 0x0A, 0x11, 0x11);
        g('Y', 0x11, 0x11, 0x0A, 0x04, 0x04, 0x04, 0x04);
        g('Z', 0x1F, 0x01, 0x02, 0x04, 0x08, 0x10, 0x1F);
        g('0', 0x0E, 0x11, 0x13, 0x15, 0x19, 0x11, 0x0E);
        g('1', 0x04, 0x0C, 0x04, 0x04, 0x04, 0x04, 0x0E);
        g('2', 0x0E, 0x11, 0x01, 0x02, 0x04, 0x08, 0x1F);
        g('3', 0x1F, 0x02, 0x04, 0x02, 0x01, 0x11, 0x0E);
        g('4', 0x02, 0x06, 0x0A, 0x12, 0x1F, 0x02, 0x02);
        g('5', 0x1F, 0x10, 0x1E, 0x01, 0x01, 0x11, 0x0E);
        g('6', 0x06, 0x08, 0x10, 0x1E, 0x11, 0x11, 0x0E);
        g('7', 0x1F, 0x01, 0x02, 0x04, 0x08, 0x08, 0x08);
        g('8', 0x0E, 0x11, 0x11, 0x0E, 0x11, 0x11, 0x0E);
        g('9', 0x0E, 0x11, 0x11, 0x0F, 0x01, 0x02, 0x0C);
        g(':', 0x00, 0x04, 0x04, 0x00, 0x04, 0x04, 0x00);
        g('.', 0x00, 0x00, 0x00, 0x00, 0x00, 0x0C, 0x0C);
        g(',', 0x00, 0x00, 0x00, 0x00, 0x0C, 0x04, 0x08);
        g('!', 0x04, 0x04, 0x04, 0x04, 0x04, 0x00, 0x04);
        g('?', 0x0E, 0x11, 0x01, 0x02, 0x04, 0x00, 0x04);
        g('-', 0x00, 0x00, 0x00, 0x1F, 0x00, 0x00, 0x00);
        g('+', 0x00, 0x04, 0x04, 0x1F, 0x04, 0x04, 0x00);
        g('=', 0x00, 0x00, 0x1F, 0x00, 0x1F, 0x00, 0x00);
        g('_', 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x1F);
        g('/', 0x01, 0x01, 0x02, 0x04, 0x08, 0x10, 0x10);
        g('[', 0x0E, 0x08, 0x08, 0x08, 0x08, 0x08, 0x0E);
        g(']', 0x0E, 0x02, 0x02, 0x02, 0x02, 0x02, 0x0E);
        g('(', 0x02, 0x04, 0x08, 0x08, 0x08, 0x04, 0x02);
        g(')', 0x08, 0x04, 0x02, 0x02, 0x02, 0x04, 0x08);
        g('&', 0x0C, 0x12, 0x14, 0x08, 0x15, 0x12, 0x0D);
        g('*', 0x00, 0x15, 0x0E, 0x1F, 0x0E, 0x15, 0x00);
        g('%', 0x18, 0x19, 0x02, 0x04, 0x08, 0x13, 0x03);
        g('\'', 0x04, 0x04, 0x08, 0x00, 0x00, 0x00, 0x00);
        g('"', 0x0A, 0x0A, 0x14, 0x00, 0x00, 0x00, 0x00);
        g('#', 0x0A, 0x1F, 0x0A, 0x0A, 0x1F, 0x0A, 0x00);
        g('x', 0x00, 0x11, 0x0A, 0x04, 0x0A, 0x11, 0x00);
    }
};

const FontTable kTable;
constexpr Glyph kArrowLeft  = {0x04, 0x0C, 0x1C, 0x1F, 0x1C, 0x0C, 0x04};
constexpr Glyph kArrowRight = {0x04, 0x06, 0x07, 0x1F, 0x07, 0x06, 0x04};
constexpr Glyph kArrowUp    = {0x04, 0x0E, 0x1F, 0x04, 0x04, 0x04, 0x04};
constexpr Glyph kArrowDown  = {0x04, 0x04, 0x04, 0x04, 0x1F, 0x0E, 0x04};

const Glyph& glyphFor(QChar ch) {
    const ushort u16 = ch.unicode();
    if (u16 == '<' || u16 == 0x25C0) return kArrowLeft;
    if (u16 == '>' || u16 == 0x25B6) return kArrowRight;
    if (u16 == '^' || u16 == 0x25B2) return kArrowUp;
    if (u16 == 0x25BC) return kArrowDown;
    if (u16 == 'x') return kTable.lut[static_cast<unsigned char>('x')];
    const ushort up = ch.toUpper().unicode();
    if (up < 128 && kTable.has[up]) return kTable.lut[up];
    return kTable.lut[static_cast<unsigned char>('?')];
}

QCache<QString, QPixmap>& pixCache() {
    static QCache<QString, QPixmap> cache(600);
    return cache;
}

const QPixmap* cachedPixmap(const QString& text, int sc, quint32 argb) {
    if (text.isEmpty() || ((argb >> 24) & 0xFF) == 0) return nullptr;
    const QString key = QString::number(sc) + QLatin1Char('|') + QString::number(argb, 16) + QLatin1Char('|') + text;
    if (QPixmap* hit = pixCache().object(key)) return hit;

    const int w = std::max(1, width(text, sc));
    const int h = 7 * sc;
    QImage img(w, h, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);

    const QColor col = colorFromArgb(argb);
    const quint32 premul = qPremultiply(col.rgba());

    int cx = 0;
    for (QChar ch : text) {
        const Glyph& g = glyphFor(ch);
        for (int row = 0; row < 7; ++row) {
            const quint8 bits = g[static_cast<size_t>(row)];
            for (int colIdx = 0; colIdx < 5; ++colIdx) {
                if (bits & (0x10 >> colIdx)) {
                    for (int yy = 0; yy < sc; ++yy) {
                        auto* dst = reinterpret_cast<QRgb*>(img.scanLine(row * sc + yy));
                        const int x0 = cx + colIdx * sc;
                        for (int xx = 0; xx < sc; ++xx) {
                            dst[x0 + xx] = premul;
                        }
                    }
                }
            }
        }
        cx += ADV * sc;
    }

    auto* pm = new QPixmap(QPixmap::fromImage(img));
    pixCache().insert(key, pm);
    return pm;
}

void blit(QPainter& p, const QString& text, float x, float y, int sc, quint32 color) {
    const QPixmap* pm = cachedPixmap(text, sc, color);
    if (!pm) return;
    p.drawPixmap(static_cast<int>(std::lround(x)), static_cast<int>(std::lround(y)), *pm);
}

float alignX(const QString& text, float x, int sc, int align) {
    const int w = width(text, sc);
    if (align == CENTER) return x - w * 0.5f;
    if (align == RIGHT) return x - static_cast<float>(w);
    return x;
}

}  // namespace

int width(const QString& s, int scale) {
    if (s.isEmpty()) return 0;
    return (s.size() * ADV - 1) * scale;
}

int height(int scale) {
    return 7 * scale;
}

void draw(QPainter& p, const QString& text, float x, float y, int scale, quint32 color,
          int align, bool shadow) {
    const int sc = std::clamp(scale, 1, 16);
    const float ax = alignX(text, x, sc, align);
    if (shadow) {
        const float o = static_cast<float>(std::max(1, sc / 2));
        const int a = static_cast<int>((color >> 24) & 0xFFu);
        const quint32 sh = (SHADOW & 0x00FFFFFFu) | (static_cast<quint32>(a * 0.85f) << 24);
        blit(p, text, ax + o, y + o, sc, sh);
    }
    blit(p, text, ax, y, sc, color);
}

void drawOutlined(QPainter& p, const QString& text, float x, float y, int scale,
                  quint32 fill, quint32 outline, int align) {
    const int sc = std::clamp(scale, 1, 16);
    const float ax = alignX(text, x, sc, align);
    const float o = static_cast<float>(std::max(1, sc / 2));
    for (int dy = -1; dy <= 1; ++dy) {
        for (int dx = -1; dx <= 1; ++dx) {
            if (dx != 0 || dy != 0) blit(p, text, ax + dx * o, y + dy * o, sc, outline);
        }
    }
    blit(p, text, ax, y, sc, fill);
}

void drawGradient(QPainter& p, const QString& text, float x, float y, int scale,
                  quint32 top, quint32 bottom, quint32 outline, int align) {
    const int sc = std::clamp(scale, 1, 16);
    const float ax = alignX(text, x, sc, align);
    const float o = static_cast<float>(std::max(1, sc / 2));
    blit(p, text, ax, y + o * 2.0f, sc, outline);
    for (int dy = -1; dy <= 1; ++dy) {
        for (int dx = -1; dx <= 1; ++dx) {
            if (dx != 0 || dy != 0) blit(p, text, ax + dx * o, y + dy * o, sc, outline);
        }
    }
    const float w = static_cast<float>(width(text, sc));
    const float mid = y + 4.0f * sc;

    p.save();
    p.setClipRect(QRectF(ax - o - 1.0f, y - o - 1.0f, w + 2.0f * o + 2.0f, mid - (y - o - 1.0f)));
    blit(p, text, ax, y, sc, top);
    p.restore();

    p.save();
    p.setClipRect(QRectF(ax - o - 1.0f, mid, w + 2.0f * o + 2.0f, (y + 7.0f * sc + o + 1.0f) - mid));
    blit(p, text, ax, y, sc, bottom);
    p.restore();
}

int fit(const QString& text, float maxW, int maxScale) {
    int s = std::clamp(maxScale, 1, 16);
    while (s > 1 && static_cast<float>(width(text, s)) > maxW) --s;
    return s;
}

QStringList wrap(const QString& text, int scale, float maxW) {
    QStringList out;
    const QStringList paras = text.split(QLatin1Char('\n'));
    for (const QString& para : paras) {
        QString line;
        const QStringList words = para.split(QLatin1Char(' '));
        for (const QString& word : words) {
            const QString cand = line.isEmpty() ? word : (line + QLatin1Char(' ') + word);
            if (static_cast<float>(width(cand, scale)) <= maxW || line.isEmpty()) {
                line = cand;
            } else {
                out.append(line);
                line = word;
            }
        }
        out.append(line);
    }
    return out;
}

}  // namespace PixelFont
