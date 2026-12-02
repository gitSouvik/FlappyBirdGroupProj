#include "stages.h"
#include "sprites.h"
#include <QImage>
#include <QMutex>
#include <QTransform>
#include <algorithm>
#include <cmath>
#include <vector>

namespace Stages {

namespace {

static constexpr int SW = 720;
static constexpr int GH = 230;
static constexpr float OFF = -50.0f;
static constexpr float BODY_INSET = 3.0f;
static constexpr double kPi = 3.14159265358979323846;

inline quint32 rgb(int r, int g, int b) {
    return 0xFF000000u | (static_cast<quint32>(r) << 16) | (static_cast<quint32>(g) << 8) | static_cast<quint32>(b);
}

inline QColor argbCol(quint32 c) {
    return QColor((c >> 16) & 0xFF, (c >> 8) & 0xFF, c & 0xFF, (c >> 24) & 0xFF);
}

struct Rng {
    quint32 s;
    explicit Rng(quint32 seed) : s(seed) {}
    int next() {
        s = s * 1664525u + 1013904223u;
        return static_cast<int>((s >> 8) & 0xFFFFFFu);
    }
    int range(int a, int b) {
        return a + next() % (b - a + 1);
    }
};

QImage makeSky(const std::vector<quint32>& cols) {
    QImage img(SW, GH, QImage::Format_ARGB32_Premultiplied);
    const int n = static_cast<int>(cols.size());
    for (int y = 0; y < GH; ++y) {
        const float t = (static_cast<float>(y) / (GH - 1.0f)) * (n - 1.0f);
        const int idx = std::min(n - 2, static_cast<int>(t));
        const float frac = t - idx;
        const quint32 c0 = cols[static_cast<size_t>(idx)];
        const quint32 c1 = cols[static_cast<size_t>(idx + 1)];
        const int r = static_cast<int>(std::lround(((c0 >> 16) & 0xFF) * (1.0f - frac) + ((c1 >> 16) & 0xFF) * frac));
        const int g = static_cast<int>(std::lround(((c0 >> 8) & 0xFF) * (1.0f - frac) + ((c1 >> 8) & 0xFF) * frac));
        const int b = static_cast<int>(std::lround((c0 & 0xFF) * (1.0f - frac) + (c1 & 0xFF) * frac));
        const QRgb px = qPremultiply(rgb(r, g, b));
        auto* row = reinterpret_cast<QRgb*>(img.scanLine(y));
        std::fill(row, row + SW, px);
    }
    return img;
}

QImage newLayer() {
    QImage img(TW, GH, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    return img;
}

template <typename Fn>
void wrap(Fn&& action) {
    action(-TW);
    action(0);
    action(TW);
}

void rect(QPainter& p, float x1, float y1, float x2, float y2, const QColor& c) {
    p.fillRect(QRectF(x1, y1, x2 - x1, y2 - y1), c);
}

void cloud(QPainter& p, int x, int y, quint32 mainC, quint32 shadeC) {
    static constexpr int dx[5] = {0, 9, 20, 28, -6};
    static constexpr int dy[5] = {0, -5, -2, 2, 3};
    static constexpr int r[5]  = {7, 9, 8, 6, 5};
    for (int i = 0; i < 5; ++i) Sprites::pixEllipse(p, x + dx[i], y + dy[i] + 2, r[i], r[i], shadeC);
    for (int i = 0; i < 5; ++i) Sprites::pixEllipse(p, x + dx[i], y + dy[i], r[i], r[i], mainC);
    p.fillRect(x - 6, y + 3, 38, 5, argbCol(mainC));
}

void skyline(QPainter& p, int baseY, int minH, int maxH, int minW, int maxW,
             quint32 body, quint32 edge, quint32 w1, quint32 w2, int seed, int windowOdds) {
    Rng r(static_cast<quint32>(seed));
    int x = 0;
    while (x < TW) {
        int w = r.range(minW, maxW);
        if (x + w > TW || TW - (x + w) < minW) w = TW - x;
        const int h = r.range(minH, maxH);
        rect(p, static_cast<float>(x), static_cast<float>(baseY - h), static_cast<float>(x + w), static_cast<float>(baseY), argbCol(body));
        rect(p, static_cast<float>(x), static_cast<float>(baseY - h), static_cast<float>(x + w), static_cast<float>(baseY - h + 1), argbCol(edge));
        if (r.range(0, 3) == 0 && w > 10) {
            rect(p, static_cast<float>(x + w / 2), static_cast<float>(baseY - h - 6), static_cast<float>(x + w / 2 + 1), static_cast<float>(baseY - h), argbCol(edge));
        }
        int wy = baseY - h + 4;
        while (wy < baseY - 3) {
            int wx = x + 3;
            while (wx + 2 < x + w - 1) {
                if (r.range(0, windowOdds) == 0) {
                    const quint32 wc = (r.range(0, 1) == 0) ? w1 : w2;
                    rect(p, static_cast<float>(wx), static_cast<float>(wy), static_cast<float>(wx + 2), static_cast<float>(wy + 3), argbCol(wc));
                }
                wx += 5;
            }
            wy += 6;
        }
        x += w;
    }
}

QPixmap makeGroundTile(int stage) {
    QImage img(16, 40, QImage::Format_ARGB32_Premultiplied);
    for (int y = 0; y < 40; ++y) {
        auto* row = reinterpret_cast<QRgb*>(img.scanLine(y));
        for (int x = 0; x < 16; ++x) {
            quint32 c = 0;
            if (stage == 0) {
                if (y == 0) c = rgb(0x3A, 0x5A, 0x18);
                else if (y <= 5) c = (((x - y + 64) / 4) % 2 != 0) ? rgb(0x98, 0xE0, 0x50) : rgb(0x78, 0xC8, 0x30);
                else if (y == 6) c = rgb(0x4A, 0x8A, 0x20);
                else if (y == 7) c = rgb(0xF8, 0xF0, 0xB0);
                else c = ((x * 7 + y * 13) % 11 == 0) ? rgb(0xC8, 0xB8, 0x78) : rgb(0xDE, 0xD8, 0x95);
            } else if (stage == 1) {
                if (y <= 1) c = rgb(0x30, 0xF0, 0xF0);
                else if (y == 2) c = rgb(0x10, 0x88, 0x98);
                else if (x == 0 || y == 14 || y == 26 || y == 38) c = rgb(0x8A, 0x20, 0xA8);
                else c = ((x + y) % 7 == 0) ? rgb(0x20, 0x16, 0x48) : rgb(0x14, 0x0C, 0x30);
            } else {
                if (y == 0) c = rgb(0x8A, 0x50, 0x28);
                else if (y <= 3) c = rgb(0xC8, 0x88, 0x38);
                else if (((x + y) % 8) == 0) c = rgb(0xD4, 0x9A, 0x48);
                else if ((x * 5 + y * 3) % 13 == 0) c = rgb(0xC8, 0x88, 0x38);
                else c = rgb(0xE8, 0xB0, 0x60);
            }
            row[x] = qPremultiply(c);
        }
    }
    return QPixmap::fromImage(img);
}

Theme buildJungle() {
    Theme th;
    th.name = QStringLiteral("GREEN JUNGLE");
    th.blurb = QStringLiteral("LUSH AND EASY GOING");
    th.sky = QPixmap::fromImage(makeSky({
        rgb(0x2E, 0x94, 0xBC), rgb(0x3C, 0xA4, 0xC6), rgb(0x50, 0xB4, 0xCE),
        rgb(0x6C, 0xC6, 0xD8), rgb(0x90, 0xD8, 0xE2), rgb(0xB4, 0xE8, 0xE8)
    }));

    QImage l0 = newLayer();
    {
        QPainter c0(&l0);
        static constexpr int cxs[4] = {20, 88, 150, 205};
        static constexpr int cys[4] = {40, 78, 24, 60};
        for (int i = 0; i < 4; ++i) {
            wrap([&](int o) { cloud(c0, cxs[i] + o, cys[i], 0xFFF8FFFFu, 0xFFC0E4ECu); });
        }
    }

    QImage l1 = newLayer();
    {
        QPainter c1(&l1);
        c1.translate(0, OFF);
        const QColor hill = argbCol(rgb(0x4C, 0xA8, 0xA8));
        for (int x = 0; x < TW; ++x) {
            const double a = 2.0 * kPi * x / TW;
            const double h = 46.0 + 12.0 * std::sin(2.0 * a + 0.4) + 6.0 * std::sin(5.0 * a + 1.1);
            rect(c1, static_cast<float>(x), static_cast<float>(280.0 - h), static_cast<float>(x + 1), 280.0f, hill);
        }
        Rng rng1(5);
        for (int pass = 0; pass <= 1; ++pass) {
            int x = 0;
            while (x < TW) {
                const int rad = rng1.range(14, 22);
                const int cy = (pass == 0 ? 240 : 254) + rng1.range(-6, 6);
                const quint32 body = (pass == 0) ? rgb(0x22, 0x68, 0x44) : rgb(0x2E, 0x8A, 0x50);
                const quint32 hi   = (pass == 0) ? rgb(0x30, 0x80, 0x54) : rgb(0x46, 0xA8, 0x64);
                const int xx = x;
                wrap([&](int o) {
                    Sprites::pixEllipse(c1, xx + o, cy, rad, rad, body);
                    Sprites::pixEllipse(c1, xx + o - 4, cy - 5, rad / 2, rad / 2, hi);
                });
                x += rad + rng1.range(2, 12);
            }
        }
        rect(c1, 0, 262, TW, 280, argbCol(rgb(0x2E, 0x8A, 0x50)));
    }

    QImage l2 = newLayer();
    {
        QPainter c2(&l2);
        c2.translate(0, OFF);
        Rng rng2(9);
        rect(c2, 0, 274, TW, 280, argbCol(rgb(0x3E, 0x9A, 0x30)));
        int bx = 0;
        while (bx < TW) {
            const int rad = rng2.range(6, 11);
            const int bxx = bx;
            wrap([&](int o) {
                Sprites::pixEllipse(c2, bxx + o, 275, rad, rad, rgb(0x3E, 0x9A, 0x30));
                Sprites::pixEllipse(c2, bxx + o - 2, 272, rad / 2, rad / 2, rgb(0x6C, 0xCC, 0x48));
            });
            bx += rng2.range(12, 22);
        }
    }

    th.layer[0] = QPixmap::fromImage(l0);
    th.layer[1] = QPixmap::fromImage(l1);
    th.layer[2] = QPixmap::fromImage(l2);
    th.parallax[0] = 0.1f; th.parallax[1] = 0.3f; th.parallax[2] = 0.6f;
    th.ground = makeGroundTile(0);
    th.groundBrush = QBrush(th.ground);
    th.pipeOutline = rgb(0x2C, 0x4A, 0x14);
    th.pipeDark    = rgb(0x55, 0x80, 0x22);
    th.pipeBody    = rgb(0x73, 0xBF, 0x2E);
    th.pipeLight   = rgb(0x9C, 0xE6, 0x59);
    th.pipeAccent  = rgb(0xC8, 0xFF, 0x90);
    th.brick = false;
    th.neon = false;
    return th;
}

Theme buildNeon() {
    Theme th;
    th.name = QStringLiteral("NEON NIGHT");
    th.blurb = QStringLiteral("SYNTHWAVE SKYLINE");
    QImage skyImg = makeSky({
        rgb(0x0A, 0x08, 0x20), rgb(0x12, 0x0C, 0x34), rgb(0x1C, 0x10, 0x48),
        rgb(0x2C, 0x14, 0x60), rgb(0x46, 0x1A, 0x78), rgb(0x6E, 0x22, 0x88)
    });
    {
        QPainter skyC(&skyImg);
        Rng rng(3);
        for (int i = 0; i < 190; ++i) {
            const int sx = rng.range(0, SW - 1);
            const int sy = rng.range(0, 170);
            const int v = rng.range(120, 255);
            skyC.fillRect(sx, sy, 1, 1, QColor(v, v, 255, 255));
            if (rng.range(0, 9) == 0) {
                skyC.fillRect(sx - 1, sy, 3, 1, QColor(255, 255, 255, 140));
            }
        }
        const int mx = 440, my = 44;
        Sprites::pixEllipse(skyC, mx, my, 15, 15, rgb(0xF4, 0xEC, 0xC8));
        Sprites::pixEllipse(skyC, mx + 6, my - 5, 13, 13, rgb(0x1C, 0x10, 0x48));
        Sprites::pixEllipse(skyC, mx - 6, my + 4, 2, 2, rgb(0xD8, 0xCC, 0xA0));
    }
    th.sky = QPixmap::fromImage(skyImg);

    QImage l0 = newLayer();
    {
        QPainter c0(&l0);
        c0.translate(0, OFF);
        skyline(c0, 280, 70, 130, 14, 28, rgb(0x1A, 0x12, 0x40), rgb(0x3A, 0x2A, 0x70), rgb(0x4A, 0x3A, 0x90), rgb(0x38, 0x2C, 0x78), 21, 5);
    }
    QImage l1 = newLayer();
    {
        QPainter c1(&l1);
        c1.translate(0, OFF);
        skyline(c1, 280, 36, 80, 16, 30, rgb(0x0E, 0x0A, 0x28), rgb(0x30, 0xE8, 0xF0), rgb(0xF8, 0x38, 0xC8), rgb(0xF8, 0xE0, 0x50), 77, 3);
    }
    QImage l2 = newLayer();
    {
        QPainter c2(&l2);
        c2.translate(0, OFF);
        rect(c2, 0, 272, TW, 280, argbCol(rgb(0x08, 0x06, 0x18)));
        rect(c2, 0, 272, TW, 273, argbCol(rgb(0xF8, 0x38, 0xC8)));
        int lx = 20;
        while (lx < TW) {
            rect(c2, static_cast<float>(lx), 252, static_cast<float>(lx + 2), 280, argbCol(rgb(0x08, 0x06, 0x18)));
            rect(c2, static_cast<float>(lx - 3), 250, static_cast<float>(lx + 5), 253, argbCol(rgb(0x08, 0x06, 0x18)));
            rect(c2, static_cast<float>(lx - 2), 253, static_cast<float>(lx + 4), 255, QColor(0xFF, 0xE8, 0x90, 200));
            lx += 60;
        }
    }

    th.layer[0] = QPixmap::fromImage(l0);
    th.layer[1] = QPixmap::fromImage(l1);
    th.layer[2] = QPixmap::fromImage(l2);
    th.parallax[0] = 0.15f; th.parallax[1] = 0.35f; th.parallax[2] = 0.7f;
    th.ground = makeGroundTile(1);
    th.groundBrush = QBrush(th.ground);
    th.pipeOutline = rgb(0x08, 0x04, 0x1A);
    th.pipeDark    = rgb(0x3A, 0x10, 0x70);
    th.pipeBody    = rgb(0x5A, 0x20, 0xA8);
    th.pipeLight   = rgb(0x8A, 0x48, 0xE0);
    th.pipeAccent  = rgb(0x30, 0xF0, 0xF0);
    th.brick = false;
    th.neon = true;
    return th;
}

Theme buildDesert() {
    Theme th;
    th.name = QStringLiteral("DESERT RUINS");
    th.blurb = QStringLiteral("HOT SANDS, TIGHT GAPS");
    QImage skyImg = makeSky({
        rgb(0xE0, 0x58, 0x28), rgb(0xEE, 0x74, 0x36), rgb(0xF4, 0x90, 0x4A),
        rgb(0xF8, 0xAA, 0x60), rgb(0xFA, 0xC4, 0x7C), rgb(0xFC, 0xDC, 0x9C)
    });
    {
        QPainter skyC(&skyImg);
        Sprites::pixEllipse(skyC, 420, 116, 32, 32, rgb(0xF8, 0xB8, 0x58));
        Sprites::pixEllipse(skyC, 420, 116, 26, 26, rgb(0xFF, 0xD8, 0x78));
        Sprites::pixEllipse(skyC, 420, 116, 20, 20, rgb(0xFF, 0xF0, 0xB0));
    }
    th.sky = QPixmap::fromImage(skyImg);

    QImage l0 = newLayer();
    {
        QPainter c0(&l0);
        c0.translate(0, OFF);
        auto pyramid = [&](int cx, int baseY, int halfW, int h, quint32 lit, quint32 shade) {
            for (int y = 0; y < h; ++y) {
                const int half = halfW * y / h;
                rect(c0, static_cast<float>(cx - half), static_cast<float>(baseY - h + y), static_cast<float>(cx), static_cast<float>(baseY - h + y + 1), argbCol(lit));
                rect(c0, static_cast<float>(cx), static_cast<float>(baseY - h + y), static_cast<float>(cx + half + 1), static_cast<float>(baseY - h + y + 1), argbCol(shade));
            }
            rect(c0, static_cast<float>(cx), static_cast<float>(baseY - h), static_cast<float>(cx + 1), static_cast<float>(baseY), argbCol(rgb(0xF8, 0xD8, 0x90)));
        };
        static constexpr int cxs[3] = {46, 128, 208};
        static constexpr int hws[3] = {40, 54, 30};
        static constexpr int hs[3]  = {52, 70, 38};
        for (int i = 0; i <= 2; ++i) {
            wrap([&](int o) { pyramid(cxs[i] + o, 266, hws[i], hs[i], rgb(0xD0, 0x80, 0x40), rgb(0x94, 0x54, 0x2C)); });
        }
        rect(c0, 0, 262, TW, 280, argbCol(rgb(0xD8, 0x90, 0x50)));
    }

    QImage l1 = newLayer();
    {
        QPainter c1(&l1);
        c1.translate(0, OFF);
        for (int x = 0; x < TW; ++x) {
            const double a = 2.0 * kPi * x / TW;
            const double hgt = 22.0 + 8.0 * std::sin(2.0 * a + 0.5) + 4.0 * std::sin(5.0 * a + 1.2);
            const double a2 = 2.0 * kPi * (x + 1) / TW;
            const double hgt2 = 22.0 + 8.0 * std::sin(2.0 * a2 + 0.5) + 4.0 * std::sin(5.0 * a2 + 1.2);
            const int top = static_cast<int>(262.0 - (hgt - 20.0));
            rect(c1, static_cast<float>(x), static_cast<float>(top), static_cast<float>(x + 1), 280.0f, argbCol(rgb(0xE8, 0xB0, 0x60)));
            const quint32 ridge = (hgt2 < hgt) ? rgb(0xC8, 0x88, 0x38) : rgb(0xF8, 0xCC, 0x80);
            rect(c1, static_cast<float>(x), static_cast<float>(top), static_cast<float>(x + 1), static_cast<float>(top + 3), argbCol(ridge));
        }
    }

    QImage l2 = newLayer();
    {
        QPainter c2(&l2);
        c2.translate(0, OFF);
        auto cactus = [&](int cx) {
            const QColor o2 = argbCol(rgb(0x1C, 0x4A, 0x1C));
            const QColor g2 = argbCol(rgb(0x3C, 0x8A, 0x3C));
            const QColor h2 = argbCol(rgb(0x5C, 0xB4, 0x5C));
            rect(c2, cx - 1, 252, cx + 6, 280, o2); rect(c2, cx, 253, cx + 5, 280, g2); rect(c2, cx + 1, 253, cx + 2, 280, h2);
            rect(c2, cx - 8, 262, cx, 267, o2); rect(c2, cx - 7, 263, cx, 266, g2);
            rect(c2, cx - 8, 256, cx - 3, 267, o2); rect(c2, cx - 7, 257, cx - 4, 266, g2);
            rect(c2, cx + 5, 258, cx + 13, 263, o2); rect(c2, cx + 5, 259, cx + 12, 262, g2);
            rect(c2, cx + 9, 252, cx + 14, 263, o2); rect(c2, cx + 10, 253, cx + 13, 262, g2);
        };
        for (int cx : {34, 118, 196}) wrap([&](int o) { cactus(cx + o); });
        for (int rx : {70, 160, 228}) {
            wrap([&](int o) {
                Sprites::pixEllipse(c2, rx + o, 276, 8, 4, rgb(0x5A, 0x34, 0x20));
                Sprites::pixEllipse(c2, rx + o - 1, 275, 6, 3, rgb(0x8A, 0x5A, 0x34));
            });
        }
    }

    th.layer[0] = QPixmap::fromImage(l0);
    th.layer[1] = QPixmap::fromImage(l1);
    th.layer[2] = QPixmap::fromImage(l2);
    th.parallax[0] = 0.12f; th.parallax[1] = 0.35f; th.parallax[2] = 0.7f;
    th.ground = makeGroundTile(2);
    th.groundBrush = QBrush(th.ground);
    th.pipeOutline = rgb(0x4A, 0x2A, 0x10);
    th.pipeDark    = rgb(0x8A, 0x5A, 0x30);
    th.pipeBody    = rgb(0xC8, 0x90, 0x50);
    th.pipeLight   = rgb(0xE8, 0xB8, 0x78);
    th.pipeAccent  = rgb(0xF8, 0xD8, 0x98);
    th.brick = true;
    th.neon = false;
    return th;
}

Theme gThemes[3];
bool gReady[3]{};
QMutex gMutex;

void pipeBody(QPainter& p, const Theme& t, float bx, float y1, float y2) {
    if (y2 <= y1) return;
    const float bw = PIPE_W - BODY_INSET * 2.0f;
    rect(p, bx, y1, bx + bw, y2, argbCol(t.pipeOutline));
    rect(p, bx + 2.0f, y1, bx + bw - 2.0f, y2, argbCol(t.pipeDark));
    rect(p, bx + 5.0f, y1, bx + bw - 6.0f, y2, argbCol(t.pipeBody));
    rect(p, bx + 8.0f, y1, bx + 13.0f, y2, argbCol(t.pipeLight));
    if (t.neon) {
        rect(p, bx + 2.0f, y1, bx + 4.0f, y2, argbCol(t.pipeAccent));
        rect(p, bx + bw - 4.0f, y1, bx + bw - 2.0f, y2, argbCol(rgb(0xF8, 0x38, 0xC8)));
    }
    if (t.brick) {
        const QColor bc((t.pipeOutline >> 16) & 0xFF, (t.pipeOutline >> 8) & 0xFF, t.pipeOutline & 0xFF, 110);
        float ly = y1 + 6.0f;
        while (ly < y2) {
            rect(p, bx + 2.0f, ly, bx + bw - 2.0f, ly + 2.0f, bc);
            ly += 12.0f;
        }
    }
}

void pipeCap(QPainter& p, const Theme& t, float x, float y) {
    const float w = PIPE_W;
    const float h = CAP_H;
    rect(p, x, y, x + w, y + h, argbCol(t.pipeOutline));
    rect(p, x + 2.0f, y + 2.0f, x + w - 2.0f, y + h - 2.0f, argbCol(t.pipeDark));
    rect(p, x + 5.0f, y + 2.0f, x + w - 6.0f, y + h - 2.0f, argbCol(t.pipeBody));
    rect(p, x + 8.0f, y + 2.0f, x + 13.0f, y + h - 2.0f, argbCol(t.pipeLight));
    if (t.neon) {
        rect(p, x + 2.0f, y + 2.0f, x + w - 2.0f, y + 4.0f, argbCol(t.pipeAccent));
    }
}

}  // namespace

void prepare(const std::function<void(float)>& progress) {
    QMutexLocker lk(&gMutex);
    if (!gReady[0]) { gThemes[0] = buildJungle(); gReady[0] = true; if (progress) progress(0.33f); }
    if (!gReady[1]) { gThemes[1] = buildNeon();   gReady[1] = true; if (progress) progress(0.66f); }
    if (!gReady[2]) { gThemes[2] = buildDesert(); gReady[2] = true; if (progress) progress(1.0f); }
}

int count() { return 3; }

const Theme& get(int i) {
    const int k = std::clamp(i, 0, 2);
    if (!gReady[k]) prepare();
    return gThemes[k];
}

void drawScene(QPainter& p, int stage, float wLogical, float scroll, float drift) {
    const Theme& t = get(stage);
    p.save();
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);
    p.drawPixmap(QPointF((wLogical - SW) * 0.5f, 0.0f), t.sky);
    for (int i = 0; i < 3; ++i) {
        const float s = scroll * t.parallax[i] + (i == 0 ? drift * 4.0f : 0.0f);
        float off = std::fmod(s, static_cast<float>(TW));
        if (off < 0.0f) off += TW;
        float x = -off;
        while (x < wLogical) {
            p.drawPixmap(QPointF(x, 0.0f), t.layer[i]);
            x += TW;
        }
    }
    p.restore();
}

void drawGround(QPainter& p, int stage, float wLogical, float scroll, float bottom) {
    const Theme& t = get(stage);
    float off = std::fmod(scroll, 16.0f);
    if (off < 0.0f) off += 16.0f;
    QBrush br = t.groundBrush;
    br.setTransform(QTransform::fromTranslate(-off, GROUND_Y));
    p.save();
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);
    p.fillRect(QRectF(0.0f, GROUND_Y, wLogical, bottom - GROUND_Y), br);
    p.restore();
}

void drawPipe(QPainter& p, int stage, float x, float gapTop, float gapBottom) {
    const Theme& t = get(stage);
    pipeBody(p, t, x + BODY_INSET, -4.0f, gapTop - CAP_H);
    pipeCap(p, t, x, gapTop - CAP_H);
    pipeBody(p, t, x + BODY_INSET, gapBottom + CAP_H, GROUND_Y);
    pipeCap(p, t, x, gapBottom);
}

void drawPreview(QPainter& p, int stage, float wLogical, float scroll, float drift) {
    drawScene(p, stage, wLogical, scroll, drift);
    drawGround(p, stage, wLogical, scroll, GROUND_Y + 40.0f);
}

}  // namespace Stages
