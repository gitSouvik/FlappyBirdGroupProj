#pragma once

#include <QColor>
#include <QPainter>
#include <QRectF>
#include <QString>
#include <QStringList>
#include <functional>

struct BtnStyle {
    quint32 top;
    quint32 ledge;
    quint32 border;
    quint32 text;
};

namespace Styles {
inline constexpr BtnStyle GREEN  {0xFF48D868u, 0xFF1E8A3Cu, 0xFF0C3A18u, 0xFFFFFFFFu};
inline constexpr BtnStyle BLUE   {0xFF4A78F0u, 0xFF2840A8u, 0xFF101C58u, 0xFFFFFFFFu};
inline constexpr BtnStyle YELLOW {0xFFF8C830u, 0xFFB88410u, 0xFF4A3200u, 0xFF3A2400u};
inline constexpr BtnStyle RED    {0xFFF05048u, 0xFFA82820u, 0xFF4A0C08u, 0xFFFFFFFFu};
inline constexpr BtnStyle PURPLE {0xFF9A5AF0u, 0xFF5A2AA8u, 0xFF24104Cu, 0xFFFFFFFFu};
inline constexpr BtnStyle GRAY   {0xFF69709Au, 0xFF434970u, 0xFF181C34u, 0xFFC8CCE4u};
inline constexpr BtnStyle DARK   {0xFF1E2A6Eu, 0xFF101846u, 0xFF060A24u, 0xFFFFFFFFu};
}  // namespace Styles

namespace Pal {
inline constexpr quint32 YELLOW = 0xFFF8E040u;
inline constexpr quint32 WHITE  = 0xFFFFFFFFu;
inline constexpr quint32 GRAY   = 0xFF98A0C0u;
inline constexpr quint32 DIM    = 0xFF606890u;
inline constexpr quint32 RED    = 0xFFE83828u;
inline constexpr quint32 GREEN  = 0xFF50E860u;
inline constexpr quint32 GOLD   = 0xFFF8C830u;
inline constexpr quint32 BLUE   = 0xFF40A0FFu;
inline constexpr quint32 CYAN   = 0xFF30D8FFu;
inline constexpr quint32 ORANGE = 0xFFFFA020u;
inline constexpr quint32 PANEL  = 0xEC121A4Cu;
inline constexpr quint32 PANEL2 = 0xFF1A2468u;
inline constexpr quint32 BORDER = 0xFF3C58C8u;
inline constexpr quint32 NAVY   = 0xFF080C28u;
inline constexpr quint32 GRID   = 0xFF101844u;
}  // namespace Pal

namespace Ease {
float outCubic(float t);
float outBack(float t);
float inOutQuad(float t);
}  // namespace Ease

enum class Ic {
    BACK, PLAY, GEAR, HELP, SND_ON, SND_OFF, MUS_ON, MUS_OFF, VIB_ON, VIB_OFF,
    PAUSE, HOME, RETRY, SHOP, STAGES, TROPHY, STATS, LOCK, CHECK, CLOSE,
    STAR, CHEVRON, PLUS, BIRD
};

class Ui;

class Scroller {
public:
    Scroller(bool horizontal, float snap = 0.0f) : snap(snap), horizontal_(horizontal) {}

    float pos = 0.0f;
    float vel = 0.0f;
    float target = 0.0f;
    bool dragging = false;
    float viewLen = 0.0f;
    float contentLen = 0.0f;
    float barAlpha = 0.0f;
    float snap = 0.0f;

    float maxPos() const;
    void jump(float p);
    void scrollTo(float p);
    void wheel(float deltaPx);
    void update(Ui& ui, const QRectF& view, float contentLen, float dt);
    void drawBar(QPainter& p, const Ui& ui, const QRectF& view) const;

private:
    bool horizontal_ = false;
    bool tracking_ = false;
    float startP_ = 0.0f;
    float lastP_ = 0.0f;
};

class Ui {
public:
    explicit Ui(float density = 1.0f);

    float d = 1.0f;
    float dt = 0.016f;
    float time = 0.0f;
    float ptrX = 0.0f, ptrY = 0.0f;
    bool ptrDown = false;
    bool pressedNow = false, releasedNow = false;
    float downX = 0.0f, downY = 0.0f, upX = 0.0f, upY = 0.0f;
    float wheelDeltaY = 0.0f;
    bool wheelUsed = false;
    int active = 0;
    bool blocked = false;
    bool hasClip = false;
    QRectF clip;
    bool sliderLock = false;
    bool sliderLockPrev = false;
    std::function<void(int)> onClick;

    float dp(float v) const { return v * d; }
    int ts(float hDp) const;

    bool hit(const QRectF& r, float x, float y) const;
    float animTo(int id, float target, float rate);
    void animSet(int id, float v);
    float animGet(int id) const;

    bool logic(int id, const QRectF& r, bool enabled = true);
    bool isDown(int id, const QRectF& r) const;

    void panel(QPainter& p, const QRectF& r, float radius, quint32 fill, quint32 border, float bw) const;
    void panel(QPainter& p, const QRectF& r, float radius, quint32 fill, quint32 border) const {
        panel(p, r, radius, fill, border, dp(2.0f));
    }
    void glass(QPainter& p, const QRectF& r, float radius, quint32 fill = Pal::PANEL, quint32 border = Pal::BORDER) const;
    void glass(QPainter& p, const QRectF& r) const { glass(p, r, dp(14.0f)); }

    void shadowText(QPainter& p, const QString& s, float x, float y, int scale, quint32 color, int align = 1) const;

    bool button(QPainter& p, int id, const QRectF& r, const QString& label, const BtnStyle& st,
                int ic = -1, bool enabled = true, int sfx = 5 /* Sfx::Select */, float pulse = 0.0f);

    bool iconButton(QPainter& p, int id, const QRectF& r, Ic ic, const BtnStyle& st, bool enabled = true);

    void switchGfx(QPainter& p, int id, float cx, float cy, bool on);
    float slider(QPainter& p, int id, const QRectF& r, float v, bool on = true);
    int segmented(QPainter& p, int idBase, const QRectF& r, const QStringList& labels, int sel,
                  const BtnStyle& activeStyle = Styles::BLUE);
    void progress(QPainter& p, const QRectF& r, float frac, quint32 color) const;
    void segBar(QPainter& p, float x, float y, float w, float h, int value, quint32 color) const;
    void icon(QPainter& p, Ic ic, float cx, float cy, float s, quint32 col) const;

private:
    float anim_[4096]{};
};
