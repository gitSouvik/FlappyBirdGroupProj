#include "weather.h"
#include <QPainterPath>
#include <QPen>
#include <algorithm>
#include <cmath>

namespace {

inline float frac(float v) { return v - std::floor(v); }

inline float approach(float cur, float target, float step) {
    return (cur < target) ? std::min(target, cur + step) : std::max(target, cur - step);
}

inline QColor argbF(float a, int r, int g, int b) {
    const int al = static_cast<int>(std::clamp(a, 0.0f, 1.0f) * 255.0f);
    return QColor(r, g, b, al);
}

}  // namespace

float Weather::rnd() {
    seed_ = seed_ * 1664525u + 1013904223u;
    return static_cast<float>((seed_ >> 8) & 0xFFFFu) / 65535.0f;
}

float Weather::rr(float a, float b) {
    return a + rnd() * (b - a);
}

void Weather::reset(float firstDelay) {
    kind = CLEAR; left_ = 0.0f; cool_ = firstDelay;
    rainT_ = 0.0f; windT_ = 0.0f; rainI = 0.0f; windI = 0.0f;
    boltT_ = 0.0f; thunderIn_ = -1.0f; strikeIn_ = 0.0f;
}

void Weather::begin(int k, int d, float dur) {
    kind = k;
    dir = (d < 0) ? -1 : 1;
    left_ = dur;
    rainT_ = (k == RAIN) ? 0.85f : (k == STORM ? 1.0f : 0.0f);
    windT_ = (k == WIND) ? 1.0f : (k == STORM ? 0.7f : 0.0f);
    strikeIn_ = (k == STORM) ? rr(1.6f, 3.0f) : 0.0f;
    if (onBegin) onBegin(k, dir, dur);
}

void Weather::strike(float xFrac) {
    boltX_ = std::clamp(xFrac, 0.05f, 0.95f);
    for (int i = 0; i <= SEG; ++i) {
        jit_[i] = rr(-1.0f, 1.0f);
        jit2_[i] = rr(-1.0f, 1.0f);
    }
    boltT_ = BOLT_DUR;
    thunderIn_ = rr(0.25f, 0.8f);
    if (onStrike) onStrike(boltX_);
}

void Weather::pickEvent(int mode) {
    const float r = rnd() * 100.0f;
    const int k = (mode >= 2)
        ? (r < 25.0f ? RAIN : (r < 55.0f ? WIND : STORM))
        : (r < 40.0f ? RAIN : (r < 80.0f ? WIND : STORM));
    const int d = (rnd() < 0.5f) ? 1 : -1;
    const float dur = (k == STORM) ? rr(12.0f, 18.0f) : rr(10.0f, 15.0f);
    begin(k, d, dur);
}

void Weather::update(float dt, bool running, int mode, bool authority) {
    clock_ += dt;
    if (!running) {
        if (kind != CLEAR) { kind = CLEAR; rainT_ = 0.0f; windT_ = 0.0f; }
    } else if (kind != CLEAR) {
        left_ -= dt;
        if (left_ <= 0.0f) {
            kind = CLEAR; rainT_ = 0.0f; windT_ = 0.0f;
            cool_ = (mode >= 2) ? rr(6.0f, 11.0f) : rr(14.0f, 24.0f);
        } else if (kind == STORM && authority) {
            strikeIn_ -= dt;
            if (strikeIn_ <= 0.0f) {
                strikeIn_ = (mode >= 2) ? rr(2.0f, 4.5f) : rr(3.2f, 6.5f);
                strike(rr(0.12f, 0.92f));
            }
        }
    } else if (authority && mode > 0) {
        cool_ -= dt;
        if (cool_ <= 0.0f) pickEvent(mode);
    }
    rainI = approach(rainI, rainT_, dt * (rainT_ > rainI ? 0.7f : 0.9f));
    windI = approach(windI, windT_, dt * (windT_ > windI ? 0.7f : 0.9f));
    if (boltT_ > 0.0f) boltT_ = std::max(0.0f, boltT_ - dt);
    if (thunderIn_ >= 0.0f) {
        thunderIn_ -= dt;
        if (thunderIn_ < 0.0f) {
            thunderIn_ = -1.0f;
            if (onThunder) onThunder();
        }
    }
}

float Weather::speedMul() const {
    if (windI <= 0.001f) return 1.0f;
    const float gust = 0.78f + 0.22f * std::sin(clock_ * 1.7f);
    return 1.0f - WIND_DRAG * windI * gust;
}

QString Weather::badge() const {
    switch (kind) {
        case RAIN: return QStringLiteral("RAIN - HEAVY BIRD");
        case WIND: return (dir > 0) ? QStringLiteral("WIND >> SLOWER") : QStringLiteral("<< WIND SLOWER");
        case STORM: return QStringLiteral("STORM - HEAVY + WIND");
        default: return QString();
    }
}

float Weather::flashAlpha() const {
    if (boltT_ <= 0.0f) return 0.0f;
    const float e = BOLT_DUR - boltT_;
    if (e < 0.05f) return e / 0.05f * 0.85f;
    if (e < 0.12f) return 0.85f - (e - 0.05f) / 0.07f * 0.75f;
    if (e < 0.17f) return 0.10f + (e - 0.12f) / 0.05f * 0.50f;
    return 0.60f * std::clamp(boltT_ / (BOLT_DUR - 0.17f), 0.0f, 1.0f);
}

void Weather::drawBack(QPainter& p, float worldW, float worldH, float t) const {
    const float dark = rainI * 0.34f + windI * 0.10f;
    if (dark < 0.01f) return;
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    p.fillRect(QRectF(-24.0f, -24.0f, worldW + 48.0f, worldH + 48.0f), argbF(dark, 0x0A, 0x10, 0x30));
    const float cl = std::max(rainI, windI * 0.6f);
    if (cl >= 0.05f) {
        const float span = worldW + 160.0f;
        p.setPen(Qt::NoPen);
        p.setBrush(argbF(0.80f * cl, 0x3A, 0x42, 0x62));
        for (int i = 0; i < 7; ++i) {
            const float spd = 5.0f + (i % 3) * 3.0f;
            float x = std::fmod(t * spd * dir + i * 83.0f, span);
            if (x < 0.0f) x += span;
            x -= 80.0f;
            const float y = 6.0f + (i % 4) * 7.0f;
            const float r = 15.0f + (i % 3) * 5.0f;
            p.drawEllipse(QPointF(x, y), r, r);
            p.drawEllipse(QPointF(x + r * 0.9f, y + 3.0f), r * 0.8f, r * 0.8f);
            p.drawEllipse(QPointF(x - r * 0.9f, y + 4.0f), r * 0.7f, r * 0.7f);
            p.drawEllipse(QPointF(x + r * 0.2f, y + 7.0f), r * 0.9f, r * 0.9f);
        }
    }
    p.restore();
}

void Weather::drawFront(QPainter& p, float w, float h, float groundPx, float d, float t, bool flashOn, int fx) const {
    if (fx > 0) {
        if (rainI > 0.02f) drawRain(p, w, h, groundPx, d, t, fx);
        if (windI > 0.02f) drawWind(p, w, h, d, fx);
    }
    if (boltT_ > 0.0f) drawBolt(p, w, groundPx, d);
    if (flashOn) {
        const float fa = flashAlpha() * 0.55f;
        if (fa > 0.01f) p.fillRect(QRectF(0, 0, w, h), argbF(fa, 255, 255, 255));
    }
}

void Weather::drawRain(QPainter& p, float w, float h, float groundPx, float d, float t, int fx) const {
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    const int n = (fx >= 2) ? DROPS : (DROPS / 2);
    const float sl = -0.10f + dir * 0.55f * windI;
    const float ext = std::abs(sl) * h;
    const float len = d * 14.0f;
    QLineF lines[DROPS];
    for (int i = 0; i < n; ++i) {
        const float x0 = frac(i * 0.5698403f + 0.21f);
        const float ph = frac(i * 0.7548777f + 0.3f);
        const float sp = 1.3f + frac(i * 0.381966f) * 0.7f;
        const float y = frac(t * sp + ph) * (h + len) - len;
        const float xs = x0 * (w + ext) - (sl > 0.0f ? ext : 0.0f);
        const float x = xs + sl * y;
        lines[i] = QLineF(x, y, x + sl * len, y + len);
    }
    p.setPen(QPen(argbF(0.55f * rainI, 0xC8, 0xDC, 0xFF), d * 1.3f, Qt::SolidLine, Qt::FlatCap));
    p.drawLines(lines, n);

    if (groundPx > 0.0f) {
        const int ns = (fx >= 2) ? 14 : 7;
        p.setBrush(Qt::NoBrush);
        for (int j = 0; j < ns; ++j) {
            const float ph = frac(t * 2.2f + j * 0.173f);
            const float sx = frac(j * 0.6180339f + 0.37f) * w;
            const float rad = d * (1.5f + ph * 6.0f);
            p.setPen(QPen(argbF((1.0f - ph) * 0.75f * rainI, 0xDD, 0xEE, 0xFF), d * 1.1f));
            p.drawEllipse(QPointF(sx, groundPx + d * 2.0f), rad, rad * 0.35f);
        }
    }
    p.restore();
}

void Weather::drawWind(QPainter& p, float w, float h, float d, int fx) const {
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    const float gust = 0.8f + 0.25f * std::sin(clock_ * 1.7f);
    const int n = (fx >= 2) ? STREAKS : (STREAKS / 2);
    p.setBrush(Qt::NoBrush);
    for (int s = 0; s < n; ++s) {
        const float y = h * (0.08f + frac(s * 0.4142136f + 0.2f) * 0.74f);
        const float len = d * (46.0f + frac(s * 0.7071068f) * 80.0f);
        const float sp = (w * 0.55f + frac(s * 0.3333f + 0.1f) * w * 0.5f) * gust;
        const float m = w + len * 2.0f;
        const float pos = std::fmod(clock_ * sp + s * 97.3f * d, m);
        const float head = (dir > 0) ? (pos - len) : (w + len - pos);
        const float tail = head - dir * len;
        const float bend = d * 6.0f * std::sin(clock_ * 2.3f + s);
        QPainterPath path;
        path.moveTo(tail, y);
        path.quadTo((head + tail) * 0.5f, y - bend, head, y);
        p.setPen(QPen(argbF(0.38f * windI, 0xFF, 0xFF, 0xFF), d * 1.6f, Qt::SolidLine, Qt::RoundCap));
        p.drawPath(path);
    }

    p.setPen(Qt::NoPen);
    const int nl = (fx >= 2) ? LEAVES : (LEAVES / 2);
    for (int s = 0; s < nl; ++s) {
        const float sp = (w * 0.75f + frac(s * 0.5773f) * w * 0.4f) * gust;
        const float m = w + d * 40.0f;
        const float pos = std::fmod(clock_ * sp + s * 131.7f * d, m);
        const float x = (dir > 0) ? (pos - d * 20.0f) : (w + d * 20.0f - pos);
        const float y = h * (0.12f + frac(s * 0.618034f + 0.4f) * 0.66f) + std::sin(clock_ * 3.0f + s * 1.9f) * d * 16.0f;
        const float sz = d * (2.2f + frac(s * 0.9f) * 2.2f);
        QColor col;
        if (s % 3 == 0) col = argbF(0.85f * windI, 0x7B, 0xC7, 0x4A);
        else if (s % 3 == 1) col = argbF(0.85f * windI, 0xD2, 0xA2, 0x4A);
        else col = argbF(0.7f * windI, 0xE8, 0xE0, 0xC0);
        p.save();
        p.translate(x, y);
        p.rotate(clock_ * 260.0f * dir + s * 40.0f);
        p.fillRect(QRectF(-sz, -sz * 0.55f, sz * 2.0f, sz * 1.1f), col);
        p.restore();
    }
    p.restore();
}

void Weather::drawBolt(QPainter& p, float w, float groundPx, float d) const {
    const float e = BOLT_DUR - boltT_;
    float a = 0.0f;
    if (e < 0.05f) a = 1.0f;
    else if (e < 0.12f) a = 0.35f;
    else if (e < 0.17f) a = 0.95f;
    else a = std::clamp(boltT_ / (BOLT_DUR - 0.17f), 0.0f, 1.0f);

    const float bottom = (groundPx > 0.0f) ? groundPx : d * 240.0f;
    const float sway = d * 26.0f;
    QPainterPath path, path2;
    path.moveTo(boltX_ * w, 0.0f);
    for (int i = 1; i <= SEG; ++i) {
        path.lineTo(boltX_ * w + jit_[i] * sway, bottom * i / SEG);
    }
    const int bi = 3 + (static_cast<int>(boltX_ * 10.0f) % 3);
    const float bx0 = boltX_ * w + jit_[bi] * sway;
    const float by0 = bottom * bi / SEG;
    path2.moveTo(bx0, by0);
    path2.lineTo(bx0 + jit2_[bi] * d * 40.0f, by0 + bottom * 0.14f);
    path2.lineTo(bx0 + jit2_[bi + 1] * d * 52.0f, by0 + bottom * 0.26f);

    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setBrush(Qt::NoBrush);

    QPen pen(argbF(0.28f * a, 0x9C, 0xBC, 0xFF), d * 11.0f, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    p.setPen(pen);
    p.drawPath(path);

    pen.setColor(argbF(0.75f * a, 0xD8, 0xE6, 0xFF));
    pen.setWidthF(d * 4.5f);
    p.setPen(pen);
    p.drawPath(path);
    p.drawPath(path2);

    pen.setColor(argbF(a, 255, 255, 255));
    pen.setWidthF(d * 1.8f);
    p.setPen(pen);
    p.drawPath(path);
    p.drawPath(path2);

    p.setPen(Qt::NoPen);
    p.setBrush(argbF(0.35f * a, 0xD8, 0xE6, 0xFF));
    p.drawEllipse(QPointF(boltX_ * w + jit_[SEG] * sway, bottom), d * 14.0f, d * 14.0f);
    p.restore();
}
