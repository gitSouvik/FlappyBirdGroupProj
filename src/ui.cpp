#include "ui.h"
#include "audio.h"
#include "pixelfont.h"
#include "sprites.h"
#include <QPainterPath>
#include <QPen>
#include <algorithm>
#include <cmath>

namespace {

inline QColor argbCol(quint32 c) {
    return QColor((c >> 16) & 0xFF, (c >> 8) & 0xFF, c & 0xFF, (c >> 24) & 0xFF);
}

void speakerShape(QPainter& p, float cx, float cy, float s, const QColor& col) {
    p.fillRect(QRectF(cx - s * 0.42f, cy - s * 0.14f, s * 0.22f, s * 0.28f), col);
    QPainterPath path;
    path.moveTo(cx - s * 0.2f, cy - s * 0.14f);
    path.lineTo(cx + s * 0.04f, cy - s * 0.38f);
    path.lineTo(cx + s * 0.04f, cy + s * 0.38f);
    path.lineTo(cx - s * 0.2f, cy + s * 0.14f);
    path.closeSubpath();
    p.fillPath(path, col);
}

}  // namespace

namespace Ease {

float outCubic(float t) {
    const float k = 1.0f - std::clamp(t, 0.0f, 1.0f);
    return 1.0f - k * k * k;
}

float outBack(float t) {
    const float k = std::clamp(t, 0.0f, 1.0f) - 1.0f;
    constexpr float s = 1.70158f;
    return k * k * ((s + 1.0f) * k + s) + 1.0f;
}

float inOutQuad(float t) {
    const float k = std::clamp(t, 0.0f, 1.0f);
    return (k < 0.5f) ? (2.0f * k * k) : (1.0f - std::pow(-2.0f * k + 2.0f, 2.0f) * 0.5f);
}

}  // namespace Ease

float Scroller::maxPos() const {
    return std::max(0.0f, contentLen - viewLen);
}

void Scroller::jump(float p) {
    pos = std::clamp(p, 0.0f, maxPos());
    vel = 0.0f;
    target = pos;
}

void Scroller::scrollTo(float p) {
    target = std::clamp(p, 0.0f, maxPos());
}

void Scroller::wheel(float deltaPx) {
    const float mx = maxPos();
    if (snap > 0.0f) {
        target = std::clamp(std::round((target - deltaPx) / snap) * snap, 0.0f, mx);
    } else {
        pos = std::clamp(pos - deltaPx, 0.0f, mx);
        vel = 0.0f;
    }
    barAlpha = 1.0f;
}

void Scroller::update(Ui& ui, const QRectF& view, float len, float dt) {
    contentLen = len;
    viewLen = horizontal_ ? static_cast<float>(view.width()) : static_cast<float>(view.height());
    const float mx = maxPos();
    const float slop = ui.dp(10.0f);

    if (!ui.blocked) {
        if (!ui.wheelUsed && std::abs(ui.wheelDeltaY) > 0.5f && ui.hit(view, ui.ptrX, ui.ptrY)) {
            wheel(ui.wheelDeltaY);
            ui.wheelUsed = true;
        }
        if (ui.pressedNow && ui.hit(view, ui.downX, ui.downY)) {
            tracking_ = true;
            dragging = false;
            startP_ = horizontal_ ? ui.downX : ui.downY;
            lastP_ = startP_;
            vel = 0.0f;
        }
        if (tracking_) {
            const float cur = ui.releasedNow
                ? (horizontal_ ? ui.upX : ui.upY)
                : (horizontal_ ? ui.ptrX : ui.ptrY);
            if (!dragging && std::abs(cur - startP_) > slop && !ui.sliderLockPrev) {
                dragging = true;
                ui.active = -1;
                lastP_ = cur;
            }
            if (dragging) {
                const float delta = cur - lastP_;
                const bool over = (pos < 0.0f || pos > mx);
                pos -= delta * (over ? 0.45f : 1.0f);
                if (dt > 0.0f) vel = vel * 0.55f + (-delta / dt) * 0.45f;
                barAlpha = 1.0f;
            }
            lastP_ = cur;
            if (!ui.ptrDown) {
                tracking_ = false;
                if (dragging) {
                    dragging = false;
                    if (snap > 0.0f) {
                        target = std::clamp(std::round((pos + vel * 0.16f) / snap) * snap, 0.0f, mx);
                    }
                } else if (snap > 0.0f) {
                    target = std::clamp(std::round(pos / snap) * snap, 0.0f, mx);
                }
            }
        }
    }

    if (!tracking_) {
        if (snap > 0.0f) {
            constexpr float k = 260.0f;
            const float acc = (target - pos) * k - vel * 2.0f * std::sqrt(k);
            vel += acc * dt;
            pos += vel * dt;
            if (std::abs(target - pos) < 0.3f && std::abs(vel) < 4.0f) {
                pos = target;
                vel = 0.0f;
            }
        } else if (pos < 0.0f || pos > mx) {
            const float tg = (pos < 0.0f) ? 0.0f : mx;
            constexpr float k = 240.0f;
            const float acc = (tg - pos) * k - vel * 2.0f * std::sqrt(k);
            vel += acc * dt;
            pos += vel * dt;
            if (std::abs(tg - pos) < 0.3f && std::abs(vel) < 4.0f) {
                pos = tg;
                vel = 0.0f;
            }
        } else {
            pos += vel * dt;
            vel *= std::exp(-4.0f * dt);
            if (std::abs(vel) < 8.0f) vel = 0.0f;
        }
    }
    barAlpha = (dragging || std::abs(vel) > 20.0f) ? 1.0f : std::max(0.0f, barAlpha - dt * 2.0f);
}

void Scroller::drawBar(QPainter& p, const Ui& ui, const QRectF& view) const {
    if (horizontal_ || contentLen <= viewLen + 1.0f || barAlpha <= 0.01f) return;
    const float trackH = static_cast<float>(view.height()) - ui.dp(8.0f);
    const float h = std::max(ui.dp(24.0f), trackH * viewLen / contentLen);
    const float frac = (maxPos() > 0.0f) ? std::clamp(pos / maxPos(), 0.0f, 1.0f) : 0.0f;
    const float y = static_cast<float>(view.top()) + ui.dp(4.0f) + (trackH - h) * frac;
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(255, 255, 255, static_cast<int>(barAlpha * 160)));
    const float rad = ui.dp(2.0f);
    p.drawRoundedRect(QRectF(view.right() - ui.dp(5.0f), y, ui.dp(3.0f), h), rad, rad);
    p.restore();
}

Ui::Ui(float density) : d(density) {}

int Ui::ts(float hDp) const {
    return std::max(1, static_cast<int>(hDp * d / 7.0f + 0.5f));
}

bool Ui::hit(const QRectF& r, float x, float y) const {
    if (!r.contains(x, y)) return false;
    return !hasClip || clip.contains(x, y);
}

float Ui::animTo(int id, float target, float rate) {
    const int i = id & 0xFFF;
    const float cur = anim_[i];
    const float step = rate * dt;
    const float n = (target > cur) ? std::min(target, cur + step) : std::max(target, cur - step);
    anim_[i] = n;
    return n;
}

void Ui::animSet(int id, float v) {
    anim_[id & 0xFFF] = v;
}

float Ui::animGet(int id) const {
    return anim_[id & 0xFFF];
}

bool Ui::logic(int id, const QRectF& r, bool enabled) {
    bool clicked = false;
    if (!blocked && enabled) {
        if (pressedNow && hit(r, downX, downY)) active = id;
        if (releasedNow && active == id) {
            if (hit(r, upX, upY)) clicked = true;
            active = 0;
        }
    }
    return clicked;
}

bool Ui::isDown(int id, const QRectF& r) const {
    return !blocked && active == id && ptrDown && hit(r, ptrX, ptrY);
}

void Ui::panel(QPainter& p, const QRectF& r, float radius, quint32 fill, quint32 border, float bw) const {
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(Qt::NoPen);
    p.setBrush(argbCol(fill));
    p.drawRoundedRect(r, radius, radius);
    if (bw > 0.0f && ((border >> 24) & 0xFF) > 0) {
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(argbCol(border), bw));
        const QRectF rf2(r.left() + bw * 0.5f, r.top() + bw * 0.5f,
                         r.width() - bw, r.height() - bw);
        p.drawRoundedRect(rf2, radius, radius);
    }
    p.restore();
}

void Ui::glass(QPainter& p, const QRectF& r, float radius, quint32 fill, quint32 border) const {
    panel(p, r, radius, fill, border, dp(2.0f));
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(QColor(255, 255, 255, 0x33), dp(1.0f)));
    const float inset = dp(4.0f);
    const float rad = std::max(1.0f, radius - dp(3.0f));
    p.drawRoundedRect(QRectF(r.left() + inset, r.top() + inset, r.width() - inset * 2.0f, r.height() - inset * 2.0f), rad, rad);
    p.restore();
}

void Ui::shadowText(QPainter& p, const QString& s, float x, float y, int scale, quint32 color, int align) const {
    PixelFont::draw(p, s, x, y, scale, color, align, true);
}

bool Ui::button(QPainter& p, int id, const QRectF& r, const QString& label, const BtnStyle& st,
                int ic, bool enabled, int sfx, float pulse) {
    const bool clicked = logic(id, r, enabled);
    if (clicked && onClick) onClick(sfx);
    const bool down = enabled && isDown(id, r);
    const float pr = animTo(id, down ? 1.0f : 0.0f, 14.0f);
    const BtnStyle& style = enabled ? st : Styles::GRAY;
    const float ledge = dp(4.0f);
    const float rad = std::min(static_cast<float>(r.height()) * 0.28f, dp(13.0f));
    const float pushed = ledge * pr;

    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    if (pulse != 0.0f) {
        p.translate(r.center());
        p.scale(1.0f + pulse, 1.0f + pulse);
        p.translate(-r.center());
    }
    // ledge + border
    const QRectF ledgeRect(r.left(), r.top() + ledge, r.width(), r.height() - ledge);
    panel(p, ledgeRect, rad, style.ledge, style.border, dp(2.0f));
    // top face
    const QRectF faceRect(r.left(), r.top() + pushed, r.width(), r.height() - ledge);
    panel(p, faceRect, rad, style.top, style.border, dp(2.0f));
    // gloss
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(255, 255, 255, 0x3C));
    p.drawRoundedRect(QRectF(faceRect.left() + dp(4.0f), faceRect.top() + dp(3.0f),
                             faceRect.width() - dp(8.0f), faceRect.height() * 0.42f - dp(3.0f)),
                      rad * 0.6f, rad * 0.6f);

    const float cy = static_cast<float>(faceRect.center().y());
    const float faceH = static_cast<float>(faceRect.height());
    const quint32 tcol = style.text;
    if (!label.isEmpty()) {
        const float maxW = static_cast<float>(faceRect.width()) - dp(16.0f) - (ic >= 0 ? faceH * 0.8f : 0.0f);
        const int sc = PixelFont::fit(label, maxW, std::max(1, static_cast<int>(faceH * 0.40f / 7.0f)));
        const float tw = static_cast<float>(PixelFont::width(label, sc));
        float tx = static_cast<float>(faceRect.center().x());
        if (ic >= 0) {
            const float isz = faceH * 0.5f;
            const float total = isz + dp(8.0f) + tw;
            const float startX = static_cast<float>(faceRect.center().x()) - total * 0.5f;
            icon(p, static_cast<Ic>(ic), startX + isz * 0.5f, cy, isz, tcol);
            tx = startX + isz + dp(8.0f) + tw * 0.5f;
        }
        const bool drawShadow = (&style != &Styles::YELLOW);
        PixelFont::draw(p, label, tx, cy - 3.5f * sc, sc, tcol, PixelFont::CENTER, drawShadow);
    } else if (ic >= 0) {
        icon(p, static_cast<Ic>(ic), static_cast<float>(faceRect.center().x()), cy, faceH * 0.5f, tcol);
    }
    p.restore();
    return clicked;
}

bool Ui::iconButton(QPainter& p, int id, const QRectF& r, Ic ic, const BtnStyle& st, bool enabled) {
    return button(p, id, r, QString(), st, static_cast<int>(ic), enabled, AudioEngine::Select, 0.0f);
}

void Ui::switchGfx(QPainter& p, int id, float cx, float cy, bool on) {
    const float a = animTo(id | 0x800, on ? 1.0f : 0.0f, 7.0f);
    const float w = dp(52.0f), h = dp(28.0f);
    const QRectF r(cx - w * 0.5f, cy - h * 0.5f, w, h);
    panel(p, r, h * 0.5f, Sprites::mix(0xFF2A3262u, 0xFF3CC85Cu, a), 0xFF0A1030u, dp(2.0f));
    const float kr = h * 0.5f - dp(3.0f);
    const float kx = static_cast<float>(r.left()) + h * 0.5f + (w - h) * a;
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(Qt::NoPen);
    p.setBrush(Qt::white);
    p.drawEllipse(QPointF(kx, cy), kr, kr);
    p.restore();
}

float Ui::slider(QPainter& p, int id, const QRectF& r, float v, bool on) {
    float nv = v;
    const QRectF hitR(r.left() - dp(14.0f), r.center().y() - dp(24.0f),
                      r.width() + dp(28.0f), dp(48.0f));
    if (!blocked && on) {
        if (pressedNow && hit(hitR, downX, downY)) {
            active = id;
            nv = std::clamp(static_cast<float>((downX - r.left()) / r.width()), 0.0f, 1.0f);
        }
        if (active == id && ptrDown) {
            nv = std::clamp(static_cast<float>((ptrX - r.left()) / r.width()), 0.0f, 1.0f);
            sliderLock = true;
        }
        if (releasedNow && active == id) {
            nv = std::clamp(static_cast<float>((upX - r.left()) / r.width()), 0.0f, 1.0f);
            active = 0;
        }
    }
    const float th = dp(10.0f);
    const QRectF track(r.left(), r.center().y() - th * 0.5f, r.width(), th);
    panel(p, track, th * 0.5f, 0xFF0A1030u, 0xFF3A4688u, dp(1.5f));
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(Qt::NoPen);
    if (nv > 0.001f) {
        p.setBrush(argbCol(on ? Pal::GREEN : Pal::DIM));
        p.drawRoundedRect(QRectF(r.left(), r.center().y() - th * 0.5f, r.width() * nv, th), th * 0.5f, th * 0.5f);
    }
    const float kx = static_cast<float>(r.left() + r.width() * nv);
    const float kr = dp(11.0f) * (1.0f + 0.12f * animTo(id | 0x800, active == id ? 1.0f : 0.0f, 10.0f));
    p.setBrush(argbCol(0xFF0A1030u));
    p.drawEllipse(QPointF(kx, r.center().y() + dp(1.5f)), kr, kr);
    p.setBrush(argbCol(on ? 0xFFFFFFFFu : 0xFFB8BED8u));
    p.drawEllipse(QPointF(kx, r.center().y()), kr - dp(1.5f), kr - dp(1.5f));
    p.restore();
    return nv;
}

int Ui::segmented(QPainter& p, int idBase, const QRectF& r, const QStringList& labels, int sel,
                  const BtnStyle& activeStyle) {
    int res = -1;
    const int n = labels.size();
    if (n <= 0) return -1;
    const float rad = static_cast<float>(r.height()) * 0.3f;
    panel(p, r, rad, 0xFF0A1030u, 0xFF3A4688u, dp(2.0f));
    const float sw = (static_cast<float>(r.width()) - dp(8.0f)) / n;
    for (int i = 0; i < n; ++i) {
        const QRectF sr(r.left() + dp(4.0f) + sw * i, r.top() + dp(4.0f), sw, r.height() - dp(8.0f));
        if (logic(idBase + i, sr)) {
            res = i;
            if (onClick) onClick(AudioEngine::Select);
        }
        const bool on = (i == sel);
        const float a = animTo((idBase + i) | 0x800, on ? 1.0f : 0.0f, 9.0f);
        if (a > 0.01f) {
            p.save();
            p.setRenderHint(QPainter::Antialiasing, true);
            p.setPen(Qt::NoPen);
            QColor ac = argbCol(activeStyle.top);
            ac.setAlpha(static_cast<int>(a * 255));
            p.setBrush(ac);
            p.drawRoundedRect(sr, rad * 0.8f, rad * 0.8f);
            p.restore();
        }
        const int sc = PixelFont::fit(labels[i], static_cast<float>(sr.width()) - dp(8.0f),
                                      std::max(1, static_cast<int>(sr.height() * 0.42f / 7.0f)));
        PixelFont::draw(p, labels[i], static_cast<float>(sr.center().x()),
                        static_cast<float>(sr.center().y()) - 3.5f * sc, sc,
                        on ? Pal::WHITE : Pal::GRAY, PixelFont::CENTER, on);
    }
    return res;
}

void Ui::progress(QPainter& p, const QRectF& r, float frac, quint32 color) const {
    panel(p, r, static_cast<float>(r.height()) * 0.5f, 0xFF0A1030u, 0xFF3A4688u, dp(1.5f));
    const float f = std::clamp(frac, 0.0f, 1.0f);
    if (f > 0.01f) {
        const float inset = dp(2.5f);
        const QRectF rf2(r.left() + inset, r.top() + inset,
                         (r.width() - inset * 2.0f) * f, r.height() - inset * 2.0f);
        const float rad = static_cast<float>(rf2.height()) * 0.5f;
        p.save();
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setPen(Qt::NoPen);
        p.setBrush(argbCol(color));
        p.drawRoundedRect(rf2, rad, rad);
        p.setBrush(QColor(255, 255, 255, 0x44));
        p.drawRoundedRect(QRectF(rf2.left(), rf2.top(), rf2.width(), rf2.height() * 0.45f), rad, rad);
        p.restore();
    }
}

void Ui::segBar(QPainter& p, float x, float y, float w, float h, int value, quint32 color) const {
    const float gap = dp(2.0f);
    const float sw = (w - gap * 9.0f) / 10.0f;
    for (int i = 0; i < 10; ++i) {
        const float bx = x + i * (sw + gap);
        p.fillRect(QRectF(bx, y, sw, h), argbCol(i < value ? color : 0xFF1C2450u));
        if (i < value) {
            p.fillRect(QRectF(bx, y, sw, h * 0.4f), QColor(255, 255, 255, 0x55));
        }
    }
}

void Ui::icon(QPainter& p, Ic ic, float cx, float cy, float s, quint32 col) const {
    const QColor c = argbCol(col);
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);

    auto setStroke = [&](float w) {
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(c, w, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    };
    auto setFill = [&]() {
        p.setPen(Qt::NoPen);
        p.setBrush(c);
    };

    switch (ic) {
        case Ic::BACK: {
            setStroke(s * 0.17f);
            QPainterPath path;
            path.moveTo(cx + s * 0.14f, cy - s * 0.4f);
            path.lineTo(cx - s * 0.28f, cy);
            path.lineTo(cx + s * 0.14f, cy + s * 0.4f);
            p.drawPath(path);
            break;
        }
        case Ic::CHEVRON: {
            setStroke(s * 0.17f);
            QPainterPath path;
            path.moveTo(cx - s * 0.14f, cy - s * 0.4f);
            path.lineTo(cx + s * 0.28f, cy);
            path.lineTo(cx - s * 0.14f, cy + s * 0.4f);
            p.drawPath(path);
            break;
        }
        case Ic::PLAY: {
            setFill();
            QPainterPath path;
            path.moveTo(cx - s * 0.3f, cy - s * 0.42f);
            path.lineTo(cx + s * 0.44f, cy);
            path.lineTo(cx - s * 0.3f, cy + s * 0.42f);
            path.closeSubpath();
            p.drawPath(path);
            break;
        }
        case Ic::GEAR: {
            setStroke(s * 0.17f);
            p.drawEllipse(QPointF(cx, cy), s * 0.25f, s * 0.25f);
            setFill();
            for (int i = 0; i < 8; ++i) {
                p.save();
                p.translate(cx, cy);
                p.rotate(i * 45.0f);
                p.drawRoundedRect(QRectF(-s * 0.09f, -s * 0.46f, s * 0.18f, s * 0.18f), s * 0.03f, s * 0.03f);
                p.restore();
            }
            break;
        }
        case Ic::HELP: {
            const int sc = std::max(1, static_cast<int>(s / 7.0f * 0.95f));
            PixelFont::draw(p, QStringLiteral("?"), cx, cy - 3.5f * sc, sc, col, PixelFont::CENTER, false);
            break;
        }
        case Ic::SND_ON: {
            speakerShape(p, cx, cy, s, c);
            setStroke(s * 0.1f);
            p.drawArc(QRectF(cx - s * 0.06f, cy - s * 0.2f, s * 0.26f, s * 0.4f), 55 * 16, -110 * 16);
            p.drawArc(QRectF(cx - s * 0.12f, cy - s * 0.36f, s * 0.50f, s * 0.72f), 55 * 16, -110 * 16);
            break;
        }
        case Ic::SND_OFF: {
            speakerShape(p, cx, cy, s, c);
            setStroke(s * 0.11f);
            p.drawLine(QPointF(cx + s * 0.16f, cy - s * 0.16f), QPointF(cx + s * 0.44f, cy + s * 0.16f));
            p.drawLine(QPointF(cx + s * 0.44f, cy - s * 0.16f), QPointF(cx + s * 0.16f, cy + s * 0.16f));
            break;
        }
        case Ic::MUS_ON:
        case Ic::MUS_OFF: {
            setFill();
            p.drawEllipse(QRectF(cx - s * 0.32f, cy + s * 0.12f, s * 0.30f, s * 0.26f));
            p.drawRect(QRectF(cx - s * 0.06f, cy - s * 0.36f, s * 0.10f, s * 0.62f));
            QPainterPath path;
            path.moveTo(cx + s * 0.04f, cy - s * 0.36f);
            path.quadTo(cx + s * 0.4f, cy - s * 0.2f, cx + s * 0.3f, cy + s * 0.04f);
            path.quadTo(cx + s * 0.26f, cy - s * 0.12f, cx + s * 0.04f, cy - s * 0.14f);
            path.closeSubpath();
            p.drawPath(path);
            if (ic == Ic::MUS_OFF) {
                setStroke(s * 0.11f);
                p.drawLine(QPointF(cx - s * 0.4f, cy + s * 0.4f), QPointF(cx + s * 0.4f, cy - s * 0.4f));
            }
            break;
        }
        case Ic::VIB_ON:
        case Ic::VIB_OFF: {
            setStroke(s * 0.11f);
            p.drawRoundedRect(QRectF(cx - s * 0.15f, cy - s * 0.34f, s * 0.30f, s * 0.68f), s * 0.06f, s * 0.06f);
            p.drawLine(QPointF(cx - s * 0.28f, cy - s * 0.16f), QPointF(cx - s * 0.28f, cy + s * 0.16f));
            p.drawLine(QPointF(cx + s * 0.28f, cy - s * 0.16f), QPointF(cx + s * 0.28f, cy + s * 0.16f));
            p.drawLine(QPointF(cx - s * 0.4f, cy - s * 0.08f), QPointF(cx - s * 0.4f, cy + s * 0.08f));
            p.drawLine(QPointF(cx + s * 0.4f, cy - s * 0.08f), QPointF(cx + s * 0.4f, cy + s * 0.08f));
            if (ic == Ic::VIB_OFF) {
                p.drawLine(QPointF(cx - s * 0.42f, cy + s * 0.4f), QPointF(cx + s * 0.42f, cy - s * 0.4f));
            }
            break;
        }
        case Ic::PAUSE: {
            setFill();
            p.drawRoundedRect(QRectF(cx - s * 0.3f, cy - s * 0.34f, s * 0.22f, s * 0.68f), s * 0.05f, s * 0.05f);
            p.drawRoundedRect(QRectF(cx + s * 0.08f, cy - s * 0.34f, s * 0.22f, s * 0.68f), s * 0.05f, s * 0.05f);
            break;
        }
        case Ic::HOME: {
            setFill();
            QPainterPath path;
            path.moveTo(cx - s * 0.46f, cy - s * 0.02f);
            path.lineTo(cx, cy - s * 0.42f);
            path.lineTo(cx + s * 0.46f, cy - s * 0.02f);
            path.closeSubpath();
            p.drawPath(path);
            p.drawRect(QRectF(cx - s * 0.3f, cy - s * 0.04f, s * 0.6f, s * 0.42f));
            break;
        }
        case Ic::RETRY: {
            setStroke(s * 0.15f);
            p.drawArc(QRectF(cx - s * 0.3f, cy - s * 0.3f, s * 0.6f, s * 0.6f), 50 * 16, -280 * 16);
            setFill();
            QPainterPath path;
            path.moveTo(cx + s * 0.1f, cy - s * 0.46f);
            path.lineTo(cx + s * 0.42f, cy - s * 0.28f);
            path.lineTo(cx + s * 0.04f, cy - s * 0.1f);
            path.closeSubpath();
            p.drawPath(path);
            break;
        }
        case Ic::SHOP: {
            setFill();
            p.drawRoundedRect(QRectF(cx - s * 0.46f, cy + s * 0.12f, s * 0.92f, s * 0.18f), s * 0.05f, s * 0.05f);
            p.drawRoundedRect(QRectF(cx - s * 0.28f, cy - s * 0.38f, s * 0.56f, s * 0.54f), s * 0.05f, s * 0.05f);
            p.fillRect(QRectF(cx - s * 0.28f, cy - s * 0.06f, s * 0.56f, s * 0.10f), QColor(0, 0, 0, 0x66));
            break;
        }
        case Ic::STAGES: {
            setFill();
            QPainterPath p1;
            p1.moveTo(cx - s * 0.48f, cy + s * 0.34f);
            p1.lineTo(cx - s * 0.12f, cy - s * 0.16f);
            p1.lineTo(cx + s * 0.22f, cy + s * 0.34f);
            p1.closeSubpath();
            p.drawPath(p1);
            QPainterPath p2;
            p2.moveTo(cx - s * 0.02f, cy + s * 0.34f);
            p2.lineTo(cx + s * 0.26f, cy);
            p2.lineTo(cx + s * 0.5f, cy + s * 0.34f);
            p2.closeSubpath();
            p.drawPath(p2);
            p.drawEllipse(QPointF(cx + s * 0.26f, cy - s * 0.26f), s * 0.11f, s * 0.11f);
            break;
        }
        case Ic::TROPHY: {
            setFill();
            QPainterPath path;
            path.moveTo(cx - s * 0.26f, cy - s * 0.38f);
            path.lineTo(cx + s * 0.26f, cy - s * 0.38f);
            path.lineTo(cx + s * 0.2f, cy - s * 0.02f);
            path.quadTo(cx, cy + s * 0.2f, cx - s * 0.2f, cy - s * 0.02f);
            path.closeSubpath();
            p.drawPath(path);
            p.drawRect(QRectF(cx - s * 0.05f, cy + s * 0.1f, s * 0.10f, s * 0.16f));
            p.drawRoundedRect(QRectF(cx - s * 0.22f, cy + s * 0.26f, s * 0.44f, s * 0.12f), s * 0.03f, s * 0.03f);
            setStroke(s * 0.08f);
            p.drawArc(QRectF(cx - s * 0.46f, cy - s * 0.32f, s * 0.34f, s * 0.30f), -90 * 16, -180 * 16);
            p.drawArc(QRectF(cx + s * 0.12f, cy - s * 0.32f, s * 0.34f, s * 0.30f), 90 * 16, -180 * 16);
            break;
        }
        case Ic::STATS: {
            setFill();
            p.drawRoundedRect(QRectF(cx - s * 0.38f, cy, s * 0.22f, s * 0.38f), s * 0.04f, s * 0.04f);
            p.drawRoundedRect(QRectF(cx - s * 0.11f, cy - s * 0.2f, s * 0.22f, s * 0.58f), s * 0.04f, s * 0.04f);
            p.drawRoundedRect(QRectF(cx + s * 0.16f, cy - s * 0.4f, s * 0.22f, s * 0.78f), s * 0.04f, s * 0.04f);
            break;
        }
        case Ic::LOCK: {
            setFill();
            p.drawRoundedRect(QRectF(cx - s * 0.3f, cy - s * 0.04f, s * 0.6f, s * 0.44f), s * 0.06f, s * 0.06f);
            setStroke(s * 0.1f);
            p.drawArc(QRectF(cx - s * 0.19f, cy - s * 0.42f, s * 0.38f, s * 0.50f), 180 * 16, -180 * 16);
            p.drawLine(QPointF(cx - s * 0.19f, cy - s * 0.17f), QPointF(cx - s * 0.19f, cy));
            p.drawLine(QPointF(cx + s * 0.19f, cy - s * 0.17f), QPointF(cx + s * 0.19f, cy));
            break;
        }
        case Ic::CHECK: {
            setStroke(s * 0.18f);
            QPainterPath path;
            path.moveTo(cx - s * 0.32f, cy + s * 0.02f);
            path.lineTo(cx - s * 0.1f, cy + s * 0.26f);
            path.lineTo(cx + s * 0.34f, cy - s * 0.24f);
            p.drawPath(path);
            break;
        }
        case Ic::CLOSE: {
            setStroke(s * 0.17f);
            p.drawLine(QPointF(cx - s * 0.3f, cy - s * 0.3f), QPointF(cx + s * 0.3f, cy + s * 0.3f));
            p.drawLine(QPointF(cx + s * 0.3f, cy - s * 0.3f), QPointF(cx - s * 0.3f, cy + s * 0.3f));
            break;
        }
        case Ic::PLUS: {
            setStroke(s * 0.17f);
            p.drawLine(QPointF(cx - s * 0.32f, cy), QPointF(cx + s * 0.32f, cy));
            p.drawLine(QPointF(cx, cy - s * 0.32f), QPointF(cx, cy + s * 0.32f));
            break;
        }
        case Ic::STAR: {
            setFill();
            QPainterPath path;
            constexpr double deg2rad = 3.14159265358979323846 / 180.0;
            for (int i = 0; i < 10; ++i) {
                const float r = (i % 2 == 0) ? (s * 0.46f) : (s * 0.2f);
                const double a = (-90 + i * 36) * deg2rad;
                const float x = cx + static_cast<float>(std::cos(a)) * r;
                const float y = cy + static_cast<float>(std::sin(a)) * r;
                if (i == 0) path.moveTo(x, y);
                else path.lineTo(x, y);
            }
            path.closeSubpath();
            p.drawPath(path);
            break;
        }
        case Ic::BIRD: {
            Sprites::drawBird(p, 0, 0, cx, cy, 1, 0.0f, s / 17.0f, 1.0f);
            break;
        }
    }
    p.restore();
}
