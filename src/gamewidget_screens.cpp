#include "gamewidget.h"

#include <QLinearGradient>
#include <QPainterPath>
#include <QPen>
#include <algorithm>
#include <cmath>

#include "pixelfont.h"
#include "sprites.h"
#include "stages.h"

namespace {

constexpr quint32 kLogoTop  = 0xFFFCE050u;
constexpr quint32 kLogoBot  = 0xFFE87018u;
constexpr quint32 kLogoLine = 0xFF481C10u;
constexpr quint32 kOverTop  = 0xFFFF8050u;
constexpr quint32 kOverBot  = 0xFFD02828u;
constexpr quint32 kOverLine = 0xFF300808u;

const char* const kDiffNames[3] = {"EASY", "NORMAL", "HARD"};
const char* const kDiffDesc[3] = {
    "WIDE GAPS. SLOW PIPES. CHILL.",
    "THE ORIGINAL RECIPE.",
    "TIGHT GAPS. FAST PIPES. 2x COINS!"
};

struct TrophyInfo {
    const char* name;
    const char* desc;
    int reward;
    int target;
};

constexpr TrophyInfo kTrophyList[11] = {
    {"FIRST FLAP",    "FLAP YOUR WINGS ONCE",       5,   1},
    {"PIPELINE PRO",  "SCORE 10 IN ONE RUN",        20,  10},
    {"100 POINTS",    "SCORE 100 IN ONE RUN",       250, 100},
    {"COIN HOARDER",  "COLLECT 100 COINS",          30,  100},
    {"HAT TRICK",     "OWN 3 HATS",                 40,  3},
    {"WORLD TOURIST", "PLAY ALL 3 STAGES",          25,  3},
    {"HARD CORE",     "SCORE 15 ON HARD",           50,  15},
    {"BIG SPENDER",   "BUY 5 ITEMS",                60,  5},
    {"DEDICATED",     "PLAY 25 GAMES",              35,  25},
    {"FASHIONISTA",   "WEAR A HAT AND A TRAIL",     30,  1},
    {"LEVEL MASTER",  "CLEAR ALL 10 LEVELS",        300, 10}
};

int popcnt(quint32 v) {
    int c = 0;
    while (v) { c += (v & 1u); v >>= 1; }
    return c;
}

quint32 hsh(int n) {
    quint32 x = static_cast<quint32>(n) * 374761393u + 668265263u;
    x = (x ^ (x >> 13)) * 1274126177u;
    return x ^ (x >> 16);
}

}  // namespace

// ============================================================================== Loading

void GameWidget::drawLoading(QPainter& p) {
    if (!splash.isNull()) {
        const float sw = static_cast<float>(splash.width());
        const float sh = static_cast<float>(splash.height());
        const float s = std::max(W / sw, H / sh);
        const float dw = sw * s, dh = sh * s;
        p.save();
        p.setRenderHint(QPainter::SmoothPixmapTransform, true);
        p.drawPixmap(QRectF((W - dw) * 0.5f, (H - dh) * 0.5f, dw, dh), splash, splash.rect());
        p.restore();
    } else {
        p.fillRect(0, 0, W, H, argbCol(0xFF0A1028u));
        PixelFont::drawGradient(p, QStringLiteral("FLAPPY BIRD"), W * 0.5f, H * 0.3f, ui.ts(30.0f), kLogoTop, kLogoBot, kLogoLine);
    }
    const float prog = std::clamp(std::min(loadT / LOADING_SECONDS, assetProgress), 0.0f, 1.0f);
    const int pct = static_cast<int>(prog * 100.0f);
    const int sc = ui.ts(10.0f);
    const float rx = W - std::max(insR, dp(12.0f)) - dp(16.0f);
    const float ry = H - std::max(insB, dp(10.0f)) - dp(14.0f) - PixelFont::height(sc);
    PixelFont::draw(p, QStringLiteral("LOADING %1%").arg(pct), rx, ry, sc, Pal::WHITE, PixelFont::RIGHT, true);
}

// ============================================================================== Menu

bool GameWidget::tile(QPainter& p, int id, const QRectF& r, Ic ic, const QString& label,
                      const BtnStyle& st, bool badge) {
    const bool clicked = ui.button(p, id, r, QString(), st);
    const float off = dp(5.0f) * ui.animGet(id);
    const float faceH = static_cast<float>(r.height()) - dp(5.0f);
    ui.icon(p, ic, static_cast<float>(r.center().x()), static_cast<float>(r.top()) + faceH * 0.36f + off, faceH * 0.44f, st.text);
    const int sc = PixelFont::fit(label, static_cast<float>(r.width()) - dp(8.0f), ui.ts(9.0f));
    PixelFont::draw(p, label, static_cast<float>(r.center().x()), static_cast<float>(r.top()) + faceH * 0.70f + off,
                    sc, st.text, PixelFont::CENTER, &st != &Styles::YELLOW);
    if (badge) {
        p.save();
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setPen(Qt::NoPen);
        p.setBrush(argbCol(Pal::RED));
        p.drawEllipse(QPointF(r.right() - dp(6.0f), r.top() + dp(6.0f) + std::sin(t * 6.0f) * dp(1.5f)), dp(7.0f), dp(7.0f));
        p.restore();
        PixelFont::draw(p, QStringLiteral("!"), static_cast<float>(r.right()) - dp(6.0f),
                        static_cast<float>(r.top()) + dp(6.0f) - 3.5f * ui.ts(7.0f) + 1.0f, ui.ts(7.0f), Pal::WHITE, PixelFont::CENTER, false);
    }
    return clicked;
}

void GameWidget::drawMenu(QPainter& p) {
    drawWorld(p, false, false);
    p.fillRect(0, 0, W, H, QColor(4, 8, 32, 0x40));
    const QRectF& r = content;
    const float e = Ease::outCubic(screenT / 0.5f);
    const float menuCw = coinPill(p, static_cast<float>(r.left()), static_cast<float>(r.top()), dp(29.0f), false);
    gemPill(p, static_cast<float>(r.left()) + menuCw + dp(8.0f), static_cast<float>(r.top()), dp(29.0f), false, true);

    {
        const int cs = PixelFont::fit(sv.playerName, dp(120.0f), ui.ts(8.0f));
        const float chipW = PixelFont::width(sv.playerName, cs) + dp(44.0f);
        const QRectF chip = rc(static_cast<float>(r.left()), static_cast<float>(r.top()) + dp(35.0f),
                               static_cast<float>(r.left()) + chipW, static_cast<float>(r.top()) + dp(63.0f));
        if (ui.logic(ID_PROFILE_BTN, chip)) {
            if (ui.onClick) ui.onClick(AudioEngine::Select);
            go(Scr::Profile);
        }
        ui.panel(p, chip, dp(14.0f), 0xDD0A1030u, 0xFF8A70F8u, dp(2.0f));
        Sprites::drawBird(p, sv.bird, sv.hat, static_cast<float>(chip.left()) + dp(16.0f),
                          static_cast<float>(chip.center().y()), 1, 0.0f, dp(0.75f), 1.0f);
        PixelFont::draw(p, sv.playerName, static_cast<float>(chip.left()) + dp(32.0f),
                        static_cast<float>(chip.center().y()) - 3.5f * cs, cs, Pal::WHITE, PixelFont::LEFT, false);
    }

    const float bs = dp(35.0f), g = dp(8.0f);
    float bx = static_cast<float>(r.right()) - bs;
    if (ui.iconButton(p, ID_GEAR, rc(bx, static_cast<float>(r.top()), bx + bs, static_cast<float>(r.top()) + bs), Ic::GEAR, Styles::BLUE)) {
        go(Scr::Options);
    }
    bx -= bs + g;
    if (ui.iconButton(p, ID_HELP, rc(bx, static_cast<float>(r.top()), bx + bs, static_cast<float>(r.top()) + bs), Ic::HELP, Styles::BLUE)) {
        go(Scr::HowTo);
    }
    bx -= bs + g;
    const bool muted = !sv.sfxOn && !sv.musicOn;
    if (ui.iconButton(p, ID_SND, rc(bx, static_cast<float>(r.top()), bx + bs, static_cast<float>(r.top()) + bs),
                      muted ? Ic::SND_OFF : Ic::SND_ON, muted ? Styles::GRAY : Styles::BLUE)) {
        sv.sfxOn = muted;
        sv.musicOn = muted;
        applyAudio();
        saveAll();
    }
    bx -= bs + g;
    const float lanW = dp(56.0f);
    if (ui.button(p, ID_LAN_BTN, rc(bx - lanW + bs, static_cast<float>(r.top()), bx + bs, static_cast<float>(r.top()) + bs),
                  QStringLiteral("LAN"), Styles::PURPLE, static_cast<int>(Ic::BIRD))) {
        go(Scr::LanLobby);
    }

    // Logo
    const int s1 = PixelFont::fit(QStringLiteral("FLAPPY"), W * 0.34f, ui.ts(40.0f));
    const int s2 = PixelFont::fit(QStringLiteral("BIRD"), W * 0.34f, std::max(2, static_cast<int>(s1 * 0.75f)));
    const float ly = static_cast<float>(r.top()) + dp(2.0f) - (1.0f - e) * dp(50.0f) + std::sin(t * 2.0f) * dp(2.0f);
    PixelFont::drawGradient(p, QStringLiteral("FLAPPY"), W * 0.5f, ly, s1, kLogoTop, kLogoBot, kLogoLine);
    PixelFont::drawGradient(p, QStringLiteral("BIRD"), W * 0.5f, ly + 7.0f * s1 + dp(6.0f), s2, kLogoTop, kLogoBot, kLogoLine);

    const float logoBottom = ly + 7.0f * s1 + dp(6.0f) + 7.0f * s2 + dp(12.0f);
    const float tilesH = dp(62.0f);
    const float tilesTop = static_cast<float>(r.bottom()) - tilesH;
    const float midY = (logoBottom + tilesTop) * 0.5f;

    // Bird showcase
    const float bob = std::sin(t * 3.2f) * dp(7.0f);
    const float bxx = W * 0.19f;
    updateUiTrail(sv.trail, bxx - dp(40.0f), midY + bob + dp(2.0f), dp(2.4f), -dp(70.0f));
    drawParts(p, uiParts, 1.0f);
    Sprites::drawBird(p, sv.bird, sv.hat, bxx, midY + bob, wingFrame(), std::sin(t * 3.2f + 1.0f) * 6.0f, dp(5.2f), 1.0f);

    // Info card
    const float cw = std::min(dp(172.0f), static_cast<float>(r.width()) * 0.24f), ch = dp(104.0f);
    const QRectF card(W * 0.82f - cw * 0.5f, midY - ch * 0.5f, cw, ch);
    if (ui.logic(ID_INFO, card)) {
        if (ui.onClick) ui.onClick(AudioEngine::Select);
        go(Scr::Stages);
    }
    const float sc0 = 1.0f - 0.04f * ui.animTo(ID_INFO, ui.isDown(ID_INFO, card) ? 1.0f : 0.0f, 12.0f);
    p.save();
    p.translate(card.center());
    p.scale(sc0, sc0);
    p.translate(-card.center());
    ui.glass(p, card, dp(14.0f));
    PixelFont::draw(p, QStringLiteral("BEST"), static_cast<float>(card.center().x()), static_cast<float>(card.top()) + dp(10.0f), ui.ts(8.0f), Pal::GRAY);
    PixelFont::draw(p, QString::number(sv.best), static_cast<float>(card.center().x()), static_cast<float>(card.top()) + dp(24.0f), ui.ts(20.0f), Pal::GOLD);
    const QString stName = Stages::get(sv.stage).name;
    PixelFont::draw(p, stName, static_cast<float>(card.center().x()), static_cast<float>(card.top()) + dp(62.0f),
                    PixelFont::fit(stName, cw - dp(14.0f), ui.ts(8.0f)), Pal::WHITE);
    PixelFont::draw(p, QString::fromLatin1(kDiffNames[sv.diff]), static_cast<float>(card.center().x()), static_cast<float>(card.top()) + dp(78.0f),
                    ui.ts(9.0f), sv.diff == 0 ? Pal::GREEN : (sv.diff == 1 ? Pal::YELLOW : Pal::RED));
    p.restore();

    // Play & Levels
    const float pw = std::min(dp(192.0f), static_cast<float>(r.width()) * 0.29f), phh = dp(58.0f);
    if (ui.button(p, ID_PLAY, rc(W * 0.5f - pw * 0.5f, midY - phh * 0.5f, W * 0.5f + pw * 0.5f, midY + phh * 0.5f),
                  QStringLiteral("PLAY"), Styles::GREEN, static_cast<int>(Ic::PLAY), true, AudioEngine::Confirm, std::sin(t * 3.0f) * 0.02f)) {
        playMode = 0;
        startRun();
    }
    const float lvTop = midY + phh * 0.5f + dp(8.0f);
    const int stars = totalStars();
    if (ui.button(p, ID_MENU_LEVELS, rc(W * 0.5f - pw * 0.5f, lvTop, W * 0.5f + pw * 0.5f, lvTop + dp(40.0f)),
                  QStringLiteral("LEVELS  %1/30").arg(stars), Styles::PURPLE, static_cast<int>(Ic::STAGES))) {
        go(Scr::Levels);
    }

    // Bottom 4 tiles
    const float gap = dp(10.0f);
    const float tw = std::min(dp(70.0f), (static_cast<float>(r.width()) - gap * 3.0f) / 4.0f);
    const float total = tw * 4.0f + gap * 3.0f;
    float tx = W * 0.5f - total * 0.5f;
    static const char* const labels[4] = {"STAGES", "SHOP", "SCORES", "STATS"};
    static constexpr Ic icons[4] = {Ic::STAGES, Ic::SHOP, Ic::TROPHY, Ic::STATS};
    const BtnStyle* const styles[4] = {&Styles::BLUE, &Styles::YELLOW, &Styles::PURPLE, &Styles::BLUE};
    static constexpr Scr targets[4] = {Scr::Stages, Scr::Shop, Scr::Scores, Scr::Stats};
    const bool deal = shopHasDeal();
    for (int i = 0; i < 4; ++i) {
        if (tile(p, ID_TILE + i, rc(tx, tilesTop, tx + tw, static_cast<float>(r.bottom())),
                 icons[i], QString::fromLatin1(labels[i]), *styles[i], i == 1 && deal)) {
            go(targets[i]);
        }
        tx += tw + gap;
    }
}

// ============================================================================== Shop

void GameWidget::drawShop(QPainter& p) {
    drawGridBackdrop(p);
    const QRectF& r = content;
    const float top = header(p, QStringLiteral("SHOP"));
    const float gap = dp(12.0f);
    const float leftW = std::min(dp(340.0f), static_cast<float>(r.width()) * 0.40f);
    const QRectF pv(r.left(), top, leftW, r.bottom() - dp(50.0f) - gap - top);
    const QRectF act(r.left(), r.bottom() - dp(46.0f), leftW, dp(46.0f));
    const QRectF right(r.left() + leftW + gap, top, r.right() - (r.left() + leftW + gap), r.bottom() - top);
    drawShopPreview(p, pv);
    drawShopAction(p, act);
    drawShopGrid(p, right);
}

void GameWidget::drawShopPreview(QPainter& p, const QRectF& pv) {
    ui.panel(p, pv, dp(16.0f), 0xFF0A1030u, Pal::BORDER, dp(2.0f));
    const QRectF inner(pv.left() + dp(3.0f), pv.top() + dp(3.0f), pv.width() - dp(6.0f), pv.height() - dp(6.0f));
    const float sc = static_cast<float>(inner.height()) / 190.0f;
    const float wL = static_cast<float>(inner.width()) / sc;

    p.save();
    p.setClipRect(inner);
    p.translate(inner.left(), inner.top() + inner.height() * 0.74f - Stages::GROUND_Y * sc);
    p.scale(sc, sc);
    Stages::drawPreview(p, sv.stage, wL, scroll, t);
    const float bx = wL * 0.46f;
    const float by = Stages::GROUND_Y - 68.0f + std::sin(t * 4.0f) * 5.0f;
    if (burstPreview > 0.0f) {
        burst(uiParts.ps, uiParts.next, bx, by, 26, 0xFFFFE050u, 120.0f, 3.0f, 200.0f);
        burstPreview = 0.0f;
    }
    updateUiTrail(pvSel[2], bx - 14.0f, by + 2.0f, 1.0f, -60.0f);
    drawParts(p, uiParts, sc);
    Sprites::drawBird(p, pvSel[0], pvSel[1], bx, by, wingFrame(), std::sin(t * 4.0f) * 6.0f, 2.6f, sc);
    p.restore();

    const int tab = shopTab;
    const int i = pvSel[tab];
    const float bandH = (tab == 0) ? dp(110.0f) : dp(62.0f);
    const QRectF band(inner.left(), inner.bottom() - bandH, inner.width(), bandH);
    p.fillRect(band, argbCol(0xCC060A24u));
    const float pad = dp(12.0f);
    const QString nm = itemName(tab, i);
    const int ns = PixelFont::fit(nm, static_cast<float>(inner.width()) * 0.55f, ui.ts(14.0f));
    PixelFont::draw(p, nm, static_cast<float>(band.left()) + pad, static_cast<float>(band.top()) + dp(8.0f), ns, Pal::YELLOW, PixelFont::LEFT);

    const bool owned = isOwned(tab, i);
    const int chipS = ui.ts(8.0f);
    const QString chipTxt = isEquipped(tab, i) ? QStringLiteral("EQUIPPED") : (owned ? QStringLiteral("OWNED") : QString::number(itemPrice(tab, i)));
    const quint32 chipCol = isEquipped(tab, i) ? Pal::GREEN : (owned ? Pal::CYAN : Pal::GOLD);
    const float cw = PixelFont::width(chipTxt, chipS) + dp(owned ? 16.0f : 34.0f);
    const QRectF chip = rc(static_cast<float>(band.right()) - pad - cw, static_cast<float>(band.top()) + dp(7.0f),
                           static_cast<float>(band.right()) - pad, static_cast<float>(band.top()) + dp(7.0f) + dp(22.0f));
    ui.panel(p, chip, dp(11.0f), 0xFF0A1030u, chipCol, dp(1.5f));
    if (!owned) {
        Sprites::drawCoin(p, static_cast<float>(chip.left()) + dp(13.0f), static_cast<float>(chip.center().y()),
                          static_cast<int>(t * 8.0f), dp(10.0f) / 15.0f, 1.0f);
        PixelFont::draw(p, chipTxt, static_cast<float>(chip.left()) + dp(24.0f) + PixelFont::width(chipTxt, chipS) * 0.5f,
                        static_cast<float>(chip.center().y()) - 3.5f * chipS, chipS, chipCol, PixelFont::CENTER, false);
    } else {
        PixelFont::draw(p, chipTxt, static_cast<float>(chip.center().x()),
                        static_cast<float>(chip.center().y()) - 3.5f * chipS, chipS, chipCol, PixelFont::CENTER, false);
    }

    const QStringList bl = PixelFont::wrap(itemBlurb(tab, i), ui.ts(8.0f), static_cast<float>(inner.width()) - pad * 2.0f);
    float yy = static_cast<float>(band.top()) + dp(12.0f) + 7.0f * ns + dp(6.0f);
    for (const QString& ln : bl) {
        PixelFont::draw(p, ln, static_cast<float>(band.left()) + pad, yy, ui.ts(8.0f), Pal::GRAY, PixelFont::LEFT, false);
        yy += 7.0f * ui.ts(8.0f) + dp(3.0f);
    }
    if (tab == 0) {
        const auto& sk = Sprites::skin(i);
        static const char* const names[3] = {"SPEED", "FLIGHT", "SIZE"};
        const int vals[3] = {sk.speed, sk.flight, sk.size};
        static constexpr quint32 cols[3] = {Pal::ORANGE, Pal::CYAN, Pal::GREEN};
        const int ls = ui.ts(7.0f);
        const float rowY = static_cast<float>(band.bottom()) - dp(46.0f);
        for (int n = 0; n < 3; ++n) {
            const float y = rowY + n * dp(14.0f);
            PixelFont::draw(p, QString::fromLatin1(names[n]), static_cast<float>(band.left()) + pad, y, ls, Pal::GRAY, PixelFont::LEFT, false);
            ui.segBar(p, static_cast<float>(band.left()) + pad + dp(52.0f), y,
                      static_cast<float>(band.width()) - pad * 2.0f - dp(52.0f), 7.0f * ls, vals[n], cols[n]);
        }
    }
}

void GameWidget::drawShopAction(QPainter& p, const QRectF& act) {
    const int tab = shopTab;
    const int i = pvSel[tab];
    const bool owned = isOwned(tab, i);
    const int price = itemPrice(tab, i);
    if (isEquipped(tab, i)) {
        ui.button(p, ID_SHOP_ACT, act, QStringLiteral("EQUIPPED"), Styles::GREEN, static_cast<int>(Ic::CHECK), false);
    } else if (owned) {
        if (ui.button(p, ID_SHOP_ACT, act, QStringLiteral("EQUIP"), Styles::BLUE, static_cast<int>(Ic::CHECK), true, AudioEngine::Confirm)) {
            equip(tab, i);
        }
    } else if (sv.coins >= price) {
        if (ui.button(p, ID_SHOP_ACT, act, QStringLiteral("BUY  %1 COINS").arg(price), Styles::YELLOW)) {
            askBuy(tab, i);
        }
    } else {
        const float dx = std::sin(shopShake * 40.0f) * dp(7.0f) * shopShake;
        if (ui.button(p, ID_SHOP_ACT, rc(static_cast<float>(act.left()) + dx, static_cast<float>(act.top()),
                                          static_cast<float>(act.right()) + dx, static_cast<float>(act.bottom())),
                      QStringLiteral("NEED %1 MORE").arg(price - sv.coins), Styles::RED, static_cast<int>(Ic::LOCK), true, AudioEngine::Denied)) {
            shopShake = 1.0f;
            haptic(30);
            toast(QStringLiteral("NOT ENOUGH COINS"), QStringLiteral("KEEP FLAPPING TO EARN MORE"), 2);
        }
    }
}

void GameWidget::drawShopGrid(QPainter& p, const QRectF& right) {
    const float tabH = dp(34.0f);
    const int ti = ui.segmented(p, ID_SHOP_TAB, rc(static_cast<float>(right.left()), static_cast<float>(right.top()),
                                                    static_cast<float>(right.right()), static_cast<float>(right.top()) + tabH),
                                {QStringLiteral("BIRDS"), QStringLiteral("HATS"), QStringLiteral("TRAILS")}, shopTab);
    if (ti >= 0 && ti != shopTab) {
        shopTab = ti;
        shopScroll.jump(0.0f);
        uiParts.clear();
    }
    const QRectF view(right.left(), right.top() + tabH + dp(8.0f), right.width(), right.height() - tabH - dp(8.0f));
    ui.panel(p, view, dp(14.0f), 0x66080C28u, 0xFF2A3A90u, dp(2.0f));
    const QRectF inner(view.left() + dp(8.0f), view.top() + dp(10.0f), view.width() - dp(16.0f), view.height() - dp(20.0f));
    const float cw = dp(94.0f), chh = dp(118.0f), g = dp(10.0f);
    const int cols = std::max(1, static_cast<int>((inner.width() + g) / (cw + g)));
    const int n = itemCount(shopTab);
    const int rows = (n + cols - 1) / cols;
    shopScroll.update(ui, inner, rows * (chh + g) - g + dp(6.0f), lastDt);
    const float totalW = cols * cw + (cols - 1) * g;
    const float startX = static_cast<float>(inner.left()) + (static_cast<float>(inner.width()) - totalW) * 0.5f;

    p.save();
    p.setClipRect(QRectF(view.left() + dp(2.0f), view.top() + dp(2.0f), view.width() - dp(4.0f), view.height() - dp(4.0f)));
    ui.hasClip = true;
    ui.clip = inner;
    for (int i = 0; i < n; ++i) {
        const float y = static_cast<float>(inner.top()) + (i / cols) * (chh + g) - shopScroll.pos + dp(3.0f);
        if (y + chh < inner.top() - dp(8.0f) || y > inner.bottom() + dp(8.0f)) continue;
        const float x = startX + (i % cols) * (cw + g);
        drawShopCard(p, i, QRectF(x, y, cw, chh));
    }
    ui.hasClip = false;
    p.restore();
    shopScroll.drawBar(p, ui, view);
}

void GameWidget::drawShopCard(QPainter& p, int i, const QRectF& r) {
    const int tab = shopTab;
    const int id = ID_SHOP_CARD + i;
    const bool sel = (pvSel[tab] == i);
    const bool owned = isOwned(tab, i);
    const bool eq = isEquipped(tab, i);
    if (ui.logic(id, r) && !sel) {
        pvSel[tab] = i;
        audio.play(AudioEngine::Select);
        haptic(8);
        uiParts.clear();
    }
    const float pr = ui.animTo(id, ui.isDown(id, r) ? 1.0f : 0.0f, 12.0f);
    const float sa = ui.animTo(id | 0x800, sel ? 1.0f : 0.0f, 8.0f);

    p.save();
    const float s = 1.0f - 0.05f * pr;
    p.translate(r.center());
    p.scale(s, s);
    p.translate(-r.center());
    const quint32 fill = Sprites::mix(0xFF141C58u, 0xFF24348Eu, sa);
    const quint32 border = sel ? Pal::YELLOW : (eq ? Pal::GREEN : 0xFF34469Cu);
    ui.panel(p, r, dp(12.0f), fill, border, dp(2.5f));
    drawItemIcon(p, tab, i, static_cast<float>(r.center().x()), static_cast<float>(r.top()) + static_cast<float>(r.height()) * 0.34f, dp(44.0f), !owned);
    const QString nm = itemName(tab, i);
    const int sc = PixelFont::fit(nm, static_cast<float>(r.width()) - dp(10.0f), ui.ts(9.0f));
    PixelFont::draw(p, nm, static_cast<float>(r.center().x()), static_cast<float>(r.top()) + static_cast<float>(r.height()) * 0.60f, sc, sel ? Pal::YELLOW : Pal::WHITE);

    const float by = static_cast<float>(r.bottom()) - dp(26.0f);
    if (eq) {
        ui.icon(p, Ic::CHECK, static_cast<float>(r.center().x()) - dp(26.0f), by + dp(8.0f), dp(14.0f), Pal::GREEN);
        PixelFont::draw(p, QStringLiteral("WORN"), static_cast<float>(r.center().x()) + dp(6.0f), by + dp(8.0f) - 3.5f * ui.ts(7.0f), ui.ts(7.0f), Pal::GREEN, PixelFont::CENTER, false);
    } else if (owned) {
        PixelFont::draw(p, QStringLiteral("OWNED"), static_cast<float>(r.center().x()), by + dp(8.0f) - 3.5f * ui.ts(7.0f), ui.ts(7.0f), Pal::CYAN, PixelFont::CENTER, false);
    } else {
        const QString ps = QString::number(itemPrice(tab, i));
        const int psc = ui.ts(8.0f);
        const float tw = PixelFont::width(ps, psc) + dp(18.0f);
        const float x0 = static_cast<float>(r.center().x()) - tw * 0.5f;
        Sprites::drawCoin(p, x0 + dp(7.0f), by + dp(8.0f), static_cast<int>(t * 8.0f), dp(11.0f) / 15.0f, 1.0f);
        PixelFont::draw(p, ps, x0 + dp(18.0f) + PixelFont::width(ps, psc) * 0.5f, by + dp(8.0f) - 3.5f * psc, psc,
                        itemPrice(tab, i) <= sv.coins ? Pal::GOLD : Pal::RED, PixelFont::CENTER, false);
        ui.icon(p, Ic::LOCK, static_cast<float>(r.right()) - dp(13.0f), static_cast<float>(r.top()) + dp(13.0f), dp(14.0f), Pal::GRAY);
    }
    p.restore();
    if (sel) drawBrackets(p, r, Pal::YELLOW, (std::sin(t * 6.0f) + 1.0f) * 0.5f);
}

// ============================================================================== Stages

void GameWidget::drawStages(QPainter& p) {
    drawGridBackdrop(p);
    const QRectF& r = content;
    const float top = header(p, QStringLiteral("SELECT STAGE"));
    const float bottomH = dp(118.0f);
    const QRectF view(r.left(), top, r.width(), r.bottom() - bottomH - top);
    const float cw = std::min(dp(250.0f), static_cast<float>(view.width()) * 0.42f);
    const float chh = static_cast<float>(view.height()) - dp(8.0f);
    const float spacing = cw + dp(18.0f);
    stageScroll.snap = spacing;
    stageScroll.update(ui, view, static_cast<float>(view.width()) + spacing * 2.0f, lastDt);
    if (jumpStage) { stageScroll.jump(sv.stage * spacing); jumpStage = false; }
    const int sel = std::clamp(static_cast<int>(std::lround(stageScroll.pos / spacing)), 0, 2);
    if (sel != sv.stage) {
        sv.stage = sel;
        haptic(8);
        audio.play(AudioEngine::Select);
        saveAll();
    }

    p.save();
    p.setClipRect(view);
    ui.hasClip = true;
    ui.clip = view;
    for (int i = 0; i < 3; ++i) {
        const float cx = static_cast<float>(view.center().x()) + i * spacing - stageScroll.pos;
        const float dist = std::min(1.0f, std::abs(i * spacing - stageScroll.pos) / spacing);
        const float s = 1.0f - 0.15f * dist;
        const QRectF card(cx - cw * 0.5f, view.top() + (view.height() - chh) * 0.5f, cw, chh);
        p.save();
        p.translate(cx, card.center().y());
        p.scale(s, s);
        p.translate(-cx, -card.center().y());
        drawStageCard(p, i, card, dist, spacing);
        p.restore();
    }
    ui.hasClip = false;
    p.restore();

    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(Qt::NoPen);
    for (int i = 0; i < 3; ++i) {
        p.setBrush(argbCol(i == sel ? Pal::YELLOW : 0xFF3A4688u));
        const float rad = (i == sel) ? dp(5.0f) : dp(3.5f);
        p.drawEllipse(QPointF(W * 0.5f + (i - 1) * dp(16.0f), view.bottom() + dp(2.0f)), rad, rad);
    }
    p.restore();

    const float by = static_cast<float>(r.bottom()) - bottomH + dp(14.0f);
    const float segW = std::min(dp(340.0f), static_cast<float>(r.width()) * 0.56f);
    PixelFont::draw(p, QStringLiteral("DIFFICULTY"), static_cast<float>(r.left()) + dp(4.0f), by, ui.ts(8.0f), Pal::GRAY, PixelFont::LEFT);
    const BtnStyle& diffStyle = (sv.diff == 0) ? Styles::GREEN : (sv.diff == 1 ? Styles::BLUE : Styles::RED);
    const int di = ui.segmented(p, ID_STG_DIFF, rc(static_cast<float>(r.left()), by + dp(14.0f), static_cast<float>(r.left()) + segW, by + dp(14.0f) + dp(37.0f)),
                                {QStringLiteral("EASY"), QStringLiteral("NORMAL"), QStringLiteral("HARD")}, sv.diff, diffStyle);
    if (di >= 0) { sv.diff = di; saveAll(); }
    const QString desc = QString::fromLatin1(kDiffDesc[sv.diff]);
    PixelFont::draw(p, desc, static_cast<float>(r.left()) + dp(4.0f), by + dp(56.0f), PixelFont::fit(desc, segW, ui.ts(8.0f)), Pal::WHITE, PixelFont::LEFT);
    const float pw = std::min(dp(184.0f), static_cast<float>(r.width()) * 0.27f);
    if (ui.button(p, ID_STG_PLAY, rc(static_cast<float>(r.right()) - pw, by, static_cast<float>(r.right()), by + dp(58.0f)),
                  QStringLiteral("PLAY"), Styles::GREEN, static_cast<int>(Ic::PLAY), true, AudioEngine::Confirm, std::sin(t * 3.0f) * 0.015f)) {
        playMode = 0;
        startRun();
    }
}

void GameWidget::drawStageCard(QPainter& p, int i, const QRectF& card, float dist, float spacing) {
    const int id = ID_STG_CARD + i;
    if (ui.logic(id, card) && sv.stage != i) stageScroll.scrollTo(i * spacing);
    const auto& th = Stages::get(i);
    const bool sel = (sv.stage == i);
    ui.panel(p, card, dp(16.0f), 0xFF0A1030u, sel ? Pal::YELLOW : 0xFF3C58C8u, dp(3.0f));
    const QRectF inner(card.left() + dp(4.0f), card.top() + dp(4.0f), card.width() - dp(8.0f), card.height() - dp(8.0f));
    const float sc = static_cast<float>(inner.height()) / 200.0f;
    const float wL = static_cast<float>(inner.width()) / sc;

    p.save();
    p.setClipRect(inner);
    p.translate(inner.left(), inner.top() + inner.height() * 0.70f - Stages::GROUND_Y * sc);
    p.scale(sc, sc);
    Stages::drawPreview(p, i, wL, scroll * 0.8f, t);
    const float gap = 76.0f;
    const float px = wL + 30.0f - std::fmod(scroll * 0.9f, wL + 90.0f);
    Stages::drawPipe(p, i, px, 112.0f - gap * 0.5f, 112.0f + gap * 0.5f);
    Sprites::drawBird(p, sv.bird, sv.hat, wL * 0.3f, Stages::GROUND_Y - 118.0f + std::sin(t * 3.0f + i) * 5.0f,
                      wingFrame(), std::sin(t * 3.0f + i) * 8.0f, 2.2f, sc);
    p.restore();

    if (dist > 0.01f) p.fillRect(inner, QColor(4, 8, 30, static_cast<int>(dist * 120)));

    const QRectF band(inner.left(), inner.bottom() - dp(60.0f), inner.width(), dp(60.0f));
    p.fillRect(band, argbCol(0xD0060A24u));
    PixelFont::draw(p, th.name, static_cast<float>(band.center().x()), static_cast<float>(band.top()) + dp(8.0f),
                    PixelFont::fit(th.name, static_cast<float>(band.width()) - dp(12.0f), ui.ts(12.0f)), Pal::YELLOW);
    PixelFont::draw(p, th.blurb, static_cast<float>(band.center().x()), static_cast<float>(band.top()) + dp(26.0f),
                    PixelFont::fit(th.blurb, static_cast<float>(band.width()) - dp(12.0f), ui.ts(7.0f)), Pal::GRAY, PixelFont::CENTER, false);
    const int m = medalFor(sv.stageBest[i]);
    Sprites::drawTrophy(p, static_cast<float>(band.center().x()) - dp(30.0f), static_cast<float>(band.top()) + dp(46.0f),
                        dp(14.0f), sv.stageBest[i] >= 10 ? std::max(0, m) : 3, 1.0f);
    PixelFont::draw(p, QStringLiteral("BEST %1").arg(sv.stageBest[i]), static_cast<float>(band.center().x()) + dp(8.0f),
                    static_cast<float>(band.top()) + dp(46.0f) - 3.5f * ui.ts(8.0f), ui.ts(8.0f), Pal::WHITE, PixelFont::CENTER, false);
    if (sel) {
        const QRectF tag = rc(static_cast<float>(inner.left()) + dp(8.0f), static_cast<float>(inner.top()) + dp(8.0f),
                              static_cast<float>(inner.left()) + dp(86.0f), static_cast<float>(inner.top()) + dp(28.0f));
        ui.panel(p, tag, dp(10.0f), 0xFF1E8A3Cu, 0xFF48D868u, dp(1.5f));
        PixelFont::draw(p, QStringLiteral("SELECTED"), static_cast<float>(tag.center().x()),
                        static_cast<float>(tag.center().y()) - 3.5f * ui.ts(7.0f), ui.ts(7.0f), Pal::WHITE, PixelFont::CENTER, false);
    }
}

// ============================================================================== Stats & Trophies

void GameWidget::drawStats(QPainter& p) {
    drawGridBackdrop(p);
    const QRectF& r = content;
    const float top = header(p, statsTab == 0 ? QStringLiteral("STATISTICS") : QStringLiteral("TROPHIES"));
    const float tw = std::min(dp(300.0f), static_cast<float>(r.width()) * 0.6f);
    const int ti = ui.segmented(p, ID_STATS_TAB, rc(W * 0.5f - tw * 0.5f, top, W * 0.5f + tw * 0.5f, top + dp(42.0f)),
                                {QStringLiteral("STATS"), QStringLiteral("TROPHIES")}, statsTab);
    if (ti >= 0 && ti != statsTab) { statsTab = ti; statsScroll.jump(0.0f); }
    const float pw = std::min(dp(700.0f), static_cast<float>(r.width()));
    const QRectF view(W * 0.5f - pw * 0.5f, top + dp(52.0f), pw, r.bottom() - (top + dp(52.0f)));
    if (statsTab == 0) drawStatTiles(p, view);
    else drawTrophyList(p, view);
}

void GameWidget::drawStatTiles(QPainter& p, const QRectF& view) {
    static const char* const labels[13] = {
        "HIGH SCORE", "GAMES PLAYED", "PIPES PASSED", "TOTAL FLAPS", "CRASHES",
        "COINS COLLECTED", "COINS IN WALLET", "HARD MODE BEST", "ITEMS BOUGHT",
        "TROPHIES", "JUNGLE BEST", "NEON BEST", "DESERT BEST"
    };
    const int earned = popcnt(sv.trophyMask & ((1u << 11) - 1u));
    const QString vals[13] = {
        QString::number(sv.best), QString::number(sv.games), QString::number(sv.pipes), QString::number(sv.flaps),
        QString::number(sv.crashes), QString::number(sv.coinsCollected), QString::number(sv.coins),
        QString::number(sv.hardBest), QString::number(sv.bought), QStringLiteral("%1/11").arg(earned),
        QString::number(sv.stageBest[0]), QString::number(sv.stageBest[1]), QString::number(sv.stageBest[2])
    };
    const float g = dp(10.0f);
    const int cols = (view.width() > dp(520.0f)) ? 3 : 2;
    const float tw = (static_cast<float>(view.width()) - g * (cols - 1)) / cols;
    const float th = dp(66.0f);
    const int rows = (13 + cols - 1) / cols;
    statsScroll.update(ui, view, rows * (th + g) - g + dp(8.0f), lastDt);

    p.save();
    p.setClipRect(view);
    for (int i = 0; i < 13; ++i) {
        const float x = static_cast<float>(view.left()) + (i % cols) * (tw + g);
        const float y = static_cast<float>(view.top()) + (i / cols) * (th + g) - statsScroll.pos;
        if (y + th < view.top() || y > view.bottom()) continue;
        const QRectF rr = rc(x, y, x + tw, y + th);
        ui.glass(p, rr, dp(12.0f));
        const QString lbl = QString::fromLatin1(labels[i]);
        PixelFont::draw(p, lbl, static_cast<float>(rr.center().x()), static_cast<float>(rr.top()) + dp(10.0f),
                        PixelFont::fit(lbl, tw - dp(12.0f), ui.ts(8.0f)), Pal::GRAY, PixelFont::CENTER, false);
        PixelFont::draw(p, vals[i], static_cast<float>(rr.center().x()), static_cast<float>(rr.top()) + dp(28.0f),
                        PixelFont::fit(vals[i], tw - dp(14.0f), ui.ts(18.0f)), i == 0 ? Pal::GOLD : Pal::WHITE);
    }
    p.restore();
    statsScroll.drawBar(p, ui, view);
}

void GameWidget::drawTrophyList(QPainter& p, const QRectF& view) {
    const float g = dp(10.0f), rh = dp(78.0f);
    statsScroll.update(ui, view, 11 * (rh + g) - g + dp(8.0f), lastDt);

    p.save();
    p.setClipRect(view);
    for (int i = 0; i < 11; ++i) {
        const float y = static_cast<float>(view.top()) + i * (rh + g) - statsScroll.pos;
        if (y + rh < view.top() || y > view.bottom()) continue;
        const auto& tr = kTrophyList[i];
        const bool got = trophyEarned(i);
        const QRectF rr(view.left(), y, view.width() - dp(8.0f), rh);
        ui.glass(p, rr, dp(14.0f), got ? 0xF0302808u : Pal::PANEL, got ? Pal::GOLD : Pal::BORDER);
        Sprites::drawTrophy(p, static_cast<float>(rr.left()) + dp(40.0f), static_cast<float>(rr.center().y()), dp(44.0f), got ? 0 : 3, 1.0f);
        const float tx = static_cast<float>(rr.left()) + dp(80.0f);
        PixelFont::draw(p, QString::fromLatin1(tr.name), tx, static_cast<float>(rr.top()) + dp(10.0f), ui.ts(12.0f), got ? Pal::GOLD : Pal::WHITE, PixelFont::LEFT);
        PixelFont::draw(p, QString::fromLatin1(tr.desc), tx, static_cast<float>(rr.top()) + dp(10.0f) + 7.0f * ui.ts(12.0f) + dp(5.0f), ui.ts(8.0f), Pal::GRAY, PixelFont::LEFT, false);
        const int cur = std::min(trophyProgress(i), tr.target);
        const float rewardW = dp(70.0f);
        const float bw = static_cast<float>(rr.right()) - dp(14.0f) - rewardW - tx;
        ui.progress(p, rc(tx, static_cast<float>(rr.bottom()) - dp(18.0f), tx + bw, static_cast<float>(rr.bottom()) - dp(8.0f)),
                    static_cast<float>(cur) / tr.target, got ? Pal::GOLD : Pal::GREEN);

        const QRectF chip = rc(static_cast<float>(rr.right()) - dp(12.0f) - rewardW, static_cast<float>(rr.center().y()) - dp(15.0f),
                               static_cast<float>(rr.right()) - dp(12.0f), static_cast<float>(rr.center().y()) + dp(15.0f));
        ui.panel(p, chip, dp(15.0f), 0xFF0A1030u, got ? Pal::DIM : Pal::GOLD, dp(1.5f));
        Sprites::drawCoin(p, static_cast<float>(chip.left()) + dp(15.0f), static_cast<float>(chip.center().y()), static_cast<int>(t * 8.0f), dp(12.0f) / 15.0f, 1.0f);
        PixelFont::draw(p, QStringLiteral("+%1").arg(tr.reward),
                        static_cast<float>(chip.left()) + dp(28.0f) + (static_cast<float>(chip.width()) - dp(28.0f)) * 0.5f - dp(6.0f),
                        static_cast<float>(chip.center().y()) - 3.5f * ui.ts(8.0f), ui.ts(8.0f), got ? Pal::DIM : Pal::GOLD, PixelFont::CENTER, false);
        if (got) ui.icon(p, Ic::CHECK, static_cast<float>(rr.right()) - dp(18.0f), static_cast<float>(rr.top()) + dp(14.0f), dp(14.0f), Pal::GREEN);
    }
    p.restore();
    statsScroll.drawBar(p, ui, view);
}

// ============================================================================== Scores

void GameWidget::drawScores(QPainter& p) {
    drawGridBackdrop(p);
    const QRectF& r = content;
    const float top = header(p, QStringLiteral("HIGH SCORES"));
    const float pw = std::min(dp(560.0f), static_cast<float>(r.width()));
    const QRectF panel(W * 0.5f - pw * 0.5f, top, pw, r.bottom() - top);
    ui.glass(p, panel, dp(16.0f));
    PixelFont::draw(p, QStringLiteral("TODAY'S TOP FLYERS"), W * 0.5f, static_cast<float>(panel.top()) + dp(12.0f), ui.ts(11.0f), Pal::CYAN);
    const QRectF view(panel.left() + dp(10.0f), panel.top() + dp(36.0f), panel.width() - dp(20.0f), panel.height() - dp(46.0f));
    const float rh = dp(44.0f);
    scoresScroll.update(ui, view, 10.0f * rh, lastDt);

    p.save();
    p.setClipRect(view);
    for (int i = 0; i < 10; ++i) {
        const float y = static_cast<float>(view.top()) + i * rh - scoresScroll.pos;
        if (y + rh < view.top() || y > view.bottom()) continue;
        const QRectF rr(view.left(), y + dp(2.0f), view.width() - dp(6.0f), rh - dp(4.0f));
        const bool hl = (i == highlightRank);
        const quint32 fill = (hl && (static_cast<int>(t * 4.0f) % 2 == 0)) ? 0xFF3A3010u : (i % 2 == 0 ? 0x66203080u : 0x33101850u);
        ui.panel(p, rr, dp(10.0f), fill, hl ? Pal::GOLD : 0u, hl ? dp(2.0f) : 0.0f);
        const float cy = static_cast<float>(rr.center().y());
        if (i < 3) Sprites::drawTrophy(p, static_cast<float>(rr.left()) + dp(24.0f), cy, dp(26.0f), i, 1.0f);
        else PixelFont::draw(p, QString::number(i + 1), static_cast<float>(rr.left()) + dp(24.0f), cy - 3.5f * ui.ts(11.0f), ui.ts(11.0f), Pal::GRAY, PixelFont::CENTER, false);
        PixelFont::draw(p, sv.names[i], static_cast<float>(rr.left()) + dp(70.0f), cy - 3.5f * ui.ts(13.0f), ui.ts(13.0f), i == 0 ? Pal::GOLD : Pal::WHITE, PixelFont::LEFT);
        PixelFont::draw(p, QString::number(sv.scores[i]), static_cast<float>(rr.right()) - dp(16.0f), cy - 3.5f * ui.ts(13.0f), ui.ts(13.0f), i == 0 ? Pal::GOLD : Pal::YELLOW, PixelFont::RIGHT);
    }
    p.restore();
    scoresScroll.drawBar(p, ui, view);
}

// ============================================================================== Options

void GameWidget::drawOptions(QPainter& p) {
    drawGridBackdrop(p);
    const QRectF& r = content;
    const float top = header(p, QStringLiteral("OPTIONS"), false);
    static const char* const tabNames[6] = {"SOUND", "CONTROLS", "VISUALS", "GAMEPLAY", "MULTIPLAYER", "MORE"};
    static constexpr int tabRows[6] = {3, 3, 6, 9, 6, 4};

    const float sideW = std::min(dp(136.0f), static_cast<float>(r.width()) * 0.27f);
    const float th = std::min(dp(44.0f), (static_cast<float>(r.bottom()) - top - dp(4.0f) * 5.0f) / 6.0f);
    for (int i = 0; i < 6; ++i) {
        const float ty = top + i * (th + dp(4.0f));
        const QRectF tr = rc(static_cast<float>(r.left()), ty, static_cast<float>(r.left()) + sideW, ty + th);
        if (ui.button(p, ID_OPT_TAB + i, tr, QString::fromLatin1(tabNames[i]), i == optTab ? Styles::YELLOW : Styles::DARK)) {
            if (i != optTab) { optTab = i; optScroll.jump(0.0f); optSeed = true; }
        }
    }
    const bool seed = optSeed;
    optSeed = false;

    const float vl = static_cast<float>(r.left()) + sideW + dp(12.0f);
    const QRectF view(vl, top, std::min(static_cast<float>(r.right()) - vl, dp(620.0f)), r.bottom() - top);
    const float rowH = dp(56.0f), gap = dp(6.0f);
    optScroll.update(ui, view, tabRows[optTab] * (rowH + gap) + dp(16.0f), lastDt);
    float y = static_cast<float>(view.top()) - optScroll.pos;

    p.save();
    p.setClipRect(view);
    ui.hasClip = true;
    ui.clip = view;
    int idx = 0;

    auto row = [&](const QString& label, const QString& sub, float ctrlW) -> QRectF {
        const QRectF rr(view.left(), y, view.width() - dp(8.0f), rowH);
        ui.panel(p, rr, dp(12.0f), 0xCC101850u, 0xFF2A3A90u, dp(1.5f));
        const float maxW = std::max(dp(60.0f), static_cast<float>(rr.width()) - ctrlW - dp(28.0f));
        const int ls = PixelFont::fit(label, maxW, ui.ts(10.0f));
        if (!sub.isEmpty()) {
            const int ss = PixelFont::fit(sub, maxW, ui.ts(7.0f));
            const float bh = 7.0f * ls + dp(5.0f) + 7.0f * ss;
            const float ty = static_cast<float>(rr.center().y()) - bh * 0.5f;
            PixelFont::draw(p, label, static_cast<float>(rr.left()) + dp(16.0f), ty, ls, Pal::WHITE, PixelFont::LEFT);
            PixelFont::draw(p, sub, static_cast<float>(rr.left()) + dp(16.0f), ty + 7.0f * ls + dp(5.0f), ss, Pal::GRAY, PixelFont::LEFT, false);
        } else {
            PixelFont::draw(p, label, static_cast<float>(rr.left()) + dp(16.0f), static_cast<float>(rr.center().y()) - 3.5f * ls, ls, Pal::WHITE, PixelFont::LEFT);
        }
        y += rowH + gap;
        ++idx;
        return rr;
    };

    auto switchRow = [&](const QString& label, const QString& sub, bool on) -> bool {
        const QRectF rr = row(label, sub, dp(80.0f));
        const int id = ID_OPT + idx * 8;
        if (seed) ui.animSet(id | 0x800, on ? 1.0f : 0.0f);
        const bool clicked = ui.logic(id, rr);
        ui.switchGfx(p, id, static_cast<float>(rr.right()) - dp(14.0f) - dp(26.0f), static_cast<float>(rr.center().y()), on);
        if (clicked && ui.onClick) ui.onClick(AudioEngine::Select);
        return clicked;
    };

    auto volumeRow = [&](const QString& label, const QString& sub, bool on, float vol, int which) {
        const QRectF rr = row(label, sub, dp(250.0f));
        const int id = ID_OPT + idx * 8;
        if (seed) ui.animSet(id | 0x800, on ? 1.0f : 0.0f);
        const float swX = static_cast<float>(rr.right()) - dp(14.0f) - dp(26.0f);
        const QRectF sw(swX - dp(30.0f), rr.top(), rr.right() - (swX - dp(30.0f)), rr.height());
        if (ui.logic(id, sw)) {
            if (ui.onClick) ui.onClick(AudioEngine::Select);
            if (which == 0) sv.sfxOn = !sv.sfxOn;
            else sv.musicOn = !sv.musicOn;
            applyAudio();
            saveAll();
        }
        ui.switchGfx(p, id, swX, static_cast<float>(rr.center().y()), on);
        const QRectF sl(swX - dp(30.0f) - dp(20.0f) - dp(150.0f), rr.center().y() - dp(10.0f), dp(150.0f), dp(20.0f));
        const float nv = ui.slider(p, id + 5, sl, vol, on);
        if (std::abs(nv - vol) > 0.001f) {
            if (which == 0) sv.sfxVol = nv;
            else sv.musicVol = nv;
            applyAudio();
            sliderTouched = true;
        }
    };

    auto segRow = [&](const QString& label, const QString& sub, const QStringList& labels, int sel, float wMax, const BtnStyle& style) -> int {
        const float w = std::min(wMax, static_cast<float>(view.width()) * 0.5f);
        const QRectF rr = row(label, sub, w + dp(12.0f));
        const int id = ID_OPT + idx * 8;
        if (seed) {
            for (int i = 0; i < labels.size(); ++i) ui.animSet((id + i) | 0x800, i == sel ? 1.0f : 0.0f);
        }
        return ui.segmented(p, id, QRectF(rr.right() - dp(10.0f) - w, rr.top() + dp(7.0f), w, rr.height() - dp(14.0f)), labels, sel, style);
    };

    auto sliderRow = [&](const QString& label, const QString& sub, float v) -> float {
        const QRectF rr = row(label, sub, dp(180.0f));
        const int id = ID_OPT + idx * 8;
        const float swX = static_cast<float>(rr.right()) - dp(14.0f);
        const QRectF sl(swX - dp(160.0f), rr.center().y() - dp(10.0f), dp(160.0f), dp(20.0f));
        return ui.slider(p, id + 5, sl, v, true);
    };

    auto btnRow = [&](const QString& label, const QString& sub, const QString& btnLabel, int ic, const BtnStyle& st, float w) -> bool {
        const QRectF rr = row(label, sub, w + dp(12.0f));
        const int id = ID_OPT + idx * 8;
        return ui.button(p, id, QRectF(rr.right() - dp(10.0f) - w, rr.top() + dp(6.0f), w, rr.height() - dp(12.0f)), btnLabel, st, ic);
    };

    if (optTab == 0) {
        volumeRow(QStringLiteral("SOUND FX"), QStringLiteral("EFFECTS AND JINGLES"), sv.sfxOn, sv.sfxVol, 0);
        volumeRow(QStringLiteral("MUSIC"), QStringLiteral("CHIPTUNE LOOP"), sv.musicOn, sv.musicVol, 1);
        if (switchRow(QStringLiteral("WEATHER SOUNDS"), QStringLiteral("THUNDER AND RUMBLE"), sv.wxSound)) { sv.wxSound = !sv.wxSound; saveAll(); }
    } else if (optTab == 1) {
        if (switchRow(QStringLiteral("HAPTICS"), QStringLiteral("VIBRATE ON FLAPS AND HITS"), sv.haptics)) { sv.haptics = !sv.haptics; saveAll(); haptic(25); }
        if (switchRow(QStringLiteral("LEFT-HANDED LAYOUT"), QStringLiteral("SPECTATE AND EMOTES ON THE LEFT"), sv.leftHand)) { sv.leftHand = !sv.leftHand; saveAll(); }
        if (switchRow(QStringLiteral("EMOTE BAR"), QStringLiteral("SHOW REACTIONS IN MATCHES"), sv.showEmotes)) { sv.showEmotes = !sv.showEmotes; saveAll(); }
    } else if (optTab == 2) {
        const int cr = segRow(QStringLiteral("CRT FILTER"), QStringLiteral("SCANLINES AND GLOW"), {QStringLiteral("OFF"), QStringLiteral("LOW"), QStringLiteral("HIGH")}, sv.crt, dp(210.0f), Styles::BLUE);
        if (cr >= 0) { sv.crt = cr; saveAll(); }
        if (switchRow(QStringLiteral("PIXEL GRID"), QStringLiteral("FINE GRID OVER THE GAME"), sv.grid)) { sv.grid = !sv.grid; saveAll(); }
        if (switchRow(QStringLiteral("SCREEN SHAKE"), QStringLiteral("CRASHES AND THUNDER"), sv.shake)) { sv.shake = !sv.shake; saveAll(); }
        if (switchRow(QStringLiteral("LIGHTNING FLASH"), QStringLiteral("TURN OFF IF FLASHES BOTHER YOU"), sv.flashFx)) { sv.flashFx = !sv.flashFx; saveAll(); }
        const int wf = segRow(QStringLiteral("WEATHER EFFECTS"), QStringLiteral("RAIN AND WIND PARTICLES"), {QStringLiteral("OFF"), QStringLiteral("LIGHT"), QStringLiteral("FULL")}, sv.wxFx, dp(210.0f), Styles::PURPLE);
        if (wf >= 0) { sv.wxFx = wf; saveAll(); }
        if (switchRow(QStringLiteral("SHOW FPS"), QString(), sv.fps)) { sv.fps = !sv.fps; saveAll(); }
    } else if (optTab == 3) {
        const int df = segRow(QStringLiteral("DIFFICULTY"), QStringLiteral("CLASSIC MODE"), {QStringLiteral("EASY"), QStringLiteral("NORMAL"), QStringLiteral("HARD")}, sv.diff, dp(250.0f), Styles::BLUE);
        if (df >= 0) { sv.diff = df; saveAll(); }
        const int wm = segRow(QStringLiteral("WEATHER EVENTS"), QStringLiteral("RAIN = HEAVIER, WIND = SLOWER"), {QStringLiteral("OFF"), QStringLiteral("NORMAL"), QStringLiteral("STORMY")}, cfg.weather, dp(250.0f), Styles::PURPLE);
        if (wm >= 0 && wm != cfg.weather) { cfg.weather = wm; cfg.save(prefs); }
        if (switchRow(QStringLiteral("FAKE PIPES"), QStringLiteral("GHOST PIPES THAT TURN SOLID"), cfg.fakePipes == 1)) { cfg.fakePipes = 1 - cfg.fakePipes; cfg.save(prefs); }
        const int ps = segRow(QStringLiteral("PHYSICS PRESET"), QString(), GameConfig::presetNames(), cfg.presetIndex, dp(300.0f), Styles::PURPLE);
        if (ps >= 0 && ps != cfg.presetIndex) {
            cfg.applyPreset(ps);
            cfg.save(prefs);
            toast(QStringLiteral("APPLIED %1 PRESET").arg(GameConfig::presetNames()[ps]), QString(), 1);
        }
        const float gFrac = std::clamp((cfg.gravity - 300.0f) / 500.0f, 0.0f, 1.0f);
        const float gNew = sliderRow(QStringLiteral("GRAVITY"), QString(), gFrac);
        if (std::abs(gNew - gFrac) > 0.005f) { cfg.gravity = 300.0f + gNew * 500.0f; cfg.save(prefs); }

        const float fFrac = std::clamp((cfg.flapStrength - 140.0f) / 140.0f, 0.0f, 1.0f);
        const float fNew = sliderRow(QStringLiteral("FLAP IMPULSE"), QString(), fFrac);
        if (std::abs(fNew - fFrac) > 0.005f) { cfg.flapStrength = 140.0f + fNew * 140.0f; cfg.save(prefs); }

        const float pgFrac = std::clamp((cfg.pipeGap - 65.0f) / 50.0f, 0.0f, 1.0f);
        const float pgNew = sliderRow(QStringLiteral("PIPE GAP"), QString(), pgFrac);
        if (std::abs(pgNew - pgFrac) > 0.005f) { cfg.pipeGap = 65.0f + pgNew * 50.0f; cfg.save(prefs); }

        const float psFrac = std::clamp((cfg.pipeSpeed - 80.0f) / 90.0f, 0.0f, 1.0f);
        const float psNew = sliderRow(QStringLiteral("PIPE SPEED"), QString(), psFrac);
        if (std::abs(psNew - psFrac) > 0.005f) { cfg.pipeSpeed = 80.0f + psNew * 90.0f; cfg.save(prefs); }

        if (btnRow(QStringLiteral("RESET PHYSICS"), QString(), QStringLiteral("DEFAULT"), -1, Styles::BLUE, dp(88.0f))) {
            cfg.applyPreset(0);
            cfg.save(prefs);
            toast(QStringLiteral("PHYSICS RESET TO DEFAULT"), QString(), 1);
        }
    } else if (optTab == 4) {
        const int mt = segRow(QStringLiteral("MATCH TYPE"), QStringLiteral("VERSUS OR CO-OP TEAM"), GameConfig::matchTypeNames(), cfg.mpMatchType, dp(220.0f), Styles::BLUE);
        if (mt >= 0 && mt != cfg.mpMatchType) { cfg.mpMatchType = mt; cfg.save(prefs); }
        const int curLivesIdx = (cfg.livesPerPlayer == 2) ? 1 : (cfg.livesPerPlayer == 3 ? 2 : (cfg.livesPerPlayer == 5 ? 3 : 0));
        const int lv = segRow(QStringLiteral("STARTING LIVES"), QStringLiteral("CRASHES BEFORE YOU ARE OUT"),
                              {QStringLiteral("1"), QStringLiteral("2"), QStringLiteral("3"), QStringLiteral("5")}, curLivesIdx, dp(220.0f), Styles::BLUE);
        if (lv >= 0) { cfg.livesPerPlayer = (lv == 1) ? 2 : (lv == 2 ? 3 : (lv == 3 ? 5 : 1)); cfg.save(prefs); }
        const int wr = segRow(QStringLiteral("WIN RULE"), QStringLiteral("SCORE, LAST BIRD ALIVE OR 60S TIMER"), GameConfig::winRuleNames(), cfg.winRule, dp(260.0f), Styles::PURPLE);
        if (wr >= 0 && wr != cfg.winRule) { cfg.winRule = wr; cfg.save(prefs); }
        const float fadeFrac = std::clamp((sv.specAlpha - 0.05f) / 0.55f, 0.0f, 1.0f);
        const float fadeNew = sliderRow(QStringLiteral("SPECTATE FADE"), QStringLiteral("HOW VISIBLE THE OTHER BIRDS ARE"), fadeFrac);
        if (std::abs(fadeNew - fadeFrac) > 0.004f) { sv.specAlpha = 0.05f + fadeNew * 0.55f; sliderTouched = true; }
        if (switchRow(QStringLiteral("AUTO-REVIVE"), QStringLiteral("SPEND GEMS TO COME BACK BY ITSELF"), sv.autoRevive)) { sv.autoRevive = !sv.autoRevive; saveAll(); }
        if (btnRow(QStringLiteral("GEMS: %1").arg(sv.gems), QStringLiteral("REVIVE COSTS %1 - MAX %2 PER MATCH").arg(REVIVE_COST).arg(REVIVE_MAX),
                   QStringLiteral("GET GEMS"), -1, Styles::BLUE, dp(104.0f))) {
            openGemShop();
        }
    } else {
        if (btnRow(QStringLiteral("PROFILE"), playerName(), QStringLiteral("EDIT"), -1, Styles::PURPLE, dp(80.0f))) go(Scr::Profile);
        if (btnRow(QStringLiteral("HOW TO PLAY"), QString(), QString(), static_cast<int>(Ic::CHEVRON), Styles::BLUE, dp(56.0f))) go(Scr::HowTo);
        if (btnRow(QStringLiteral("CREDITS"), QString(), QString(), static_cast<int>(Ic::CHEVRON), Styles::BLUE, dp(56.0f))) go(Scr::Credits);
        if (btnRow(QStringLiteral("RESET PROGRESS"), QString(), QStringLiteral("RESET"), -1, Styles::RED, dp(88.0f))) {
            showModal(
                QStringLiteral("RESET EVERYTHING?"),
                {QStringLiteral("COINS, GEMS, ITEMS, TROPHIES AND HIGH SCORES WILL BE ERASED."), QStringLiteral("THIS CANNOT BE UNDONE.")},
                nullptr,
                {
                    {QStringLiteral("CANCEL"), Styles::GRAY, nullptr},
                    {QStringLiteral("RESET"), Styles::RED, [this]() { resetSave(); toast(QStringLiteral("PROGRESS RESET"), QString(), 1); }}
                },
                Pal::RED
            );
        }
    }

    ui.hasClip = false;
    p.restore();
    optScroll.drawBar(p, ui, view);
    if (sliderTouched && ui.releasedNow) {
        sliderTouched = false;
        audio.play(AudioEngine::Score);
        saveAll();
    }
}

// ============================================================================== HowTo & Credits

void GameWidget::drawHowTo(QPainter& p) {
    drawGridBackdrop(p);
    const QRectF& r = content;
    const float top = header(p, QStringLiteral("HOW TO PLAY"), false);
    const float pw = std::min(dp(620.0f), static_cast<float>(r.width()));
    const QRectF view(W * 0.5f - pw * 0.5f, top, pw, r.bottom() - dp(66.0f) - top);
    howScroll.snap = static_cast<float>(view.width());
    howScroll.update(ui, view, static_cast<float>(view.width()) * 3.0f, lastDt);
    if (jumpHow) { howScroll.jump(0.0f); jumpHow = false; }
    howPage = std::clamp(static_cast<int>(std::lround(howScroll.pos / view.width())), 0, 2);

    static const char* const titles[3] = {"TAP TO FLAP", "DODGE THE PIPES", "COINS AND STYLE"};
    static const char* const texts[3] = {
        "TAP ANYWHERE ON THE SCREEN TO FLAP. GRAVITY DOES THE REST. TWO FINGERS MEAN TWO FLAPS!",
        "FLY THROUGH THE GAPS TO SCORE. TOUCH A PIPE OR THE GROUND AND THE RUN IS OVER.",
        "GRAB COINS TO BUY BIRDS, HATS AND TRAILS IN THE SHOP. TOP 10 SCORES GET ARCADE INITIALS."
    };

    p.save();
    p.setClipRect(view);
    for (int pg = 0; pg < 3; ++pg) {
        const float x = static_cast<float>(view.left()) + pg * static_cast<float>(view.width()) - howScroll.pos;
        if (x > view.right() || x + view.width() < view.left()) continue;
        const QRectF card(x + dp(6.0f), view.top(), view.width() - dp(12.0f), view.height());
        ui.glass(p, card, dp(16.0f));
        const QString ttl = QString::fromLatin1(titles[pg]);
        const int ts1 = PixelFont::fit(ttl, static_cast<float>(card.width()) - dp(20.0f), ui.ts(15.0f));
        PixelFont::drawGradient(p, ttl, static_cast<float>(card.center().x()), static_cast<float>(card.top()) + dp(12.0f), ts1, kLogoTop, kLogoBot, kLogoLine);
        const QRectF demo(card.left() + dp(14.0f), card.top() + dp(14.0f) + 7.0f * ts1 + dp(8.0f),
                          card.width() - dp(28.0f), card.height() - dp(84.0f) - 7.0f * ts1 - dp(8.0f));
        drawHowDemo(p, pg, demo);
        const QStringList lines = PixelFont::wrap(QString::fromLatin1(texts[pg]), ui.ts(8.5f), static_cast<float>(card.width()) - dp(28.0f));
        float yy = static_cast<float>(demo.bottom()) + dp(10.0f);
        for (const QString& ln : lines) {
            PixelFont::draw(p, ln, static_cast<float>(card.center().x()), yy, ui.ts(8.5f), Pal::WHITE, PixelFont::CENTER, false);
            yy += 7.0f * ui.ts(8.5f) + dp(4.0f);
        }
    }
    p.restore();

    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(Qt::NoPen);
    for (int i = 0; i < 3; ++i) {
        p.setBrush(argbCol(i == howPage ? Pal::YELLOW : 0xFF3A4688u));
        const float rad = (i == howPage) ? dp(5.0f) : dp(3.5f);
        p.drawEllipse(QPointF(W * 0.5f + (i - 1) * dp(16.0f), r.bottom() - dp(36.0f)), rad, rad);
    }
    p.restore();

    const bool last = (howPage == 2);
    if (ui.button(p, ID_HOW, rc(W * 0.5f + pw * 0.5f - dp(120.0f), static_cast<float>(r.bottom()) - dp(46.0f),
                                 W * 0.5f + pw * 0.5f, static_cast<float>(r.bottom())),
                  last ? QStringLiteral("GOT IT!") : QStringLiteral("NEXT"), last ? Styles::GREEN : Styles::BLUE, -1, true, AudioEngine::Confirm)) {
        if (last) goBack();
        else howScroll.scrollTo((howPage + 1) * static_cast<float>(view.width()));
    }
}

void GameWidget::drawHowDemo(QPainter& p, int page, const QRectF& demo) {
    ui.panel(p, demo, dp(10.0f), 0xFF0A1030u, 0xFF2A3A90u, dp(1.5f));
    const QRectF inner(demo.left() + dp(2.0f), demo.top() + dp(2.0f), demo.width() - dp(4.0f), demo.height() - dp(4.0f));
    const float sc = static_cast<float>(inner.height()) / 170.0f;
    const float wL = static_cast<float>(inner.width()) / sc;

    p.save();
    p.setClipRect(inner);
    p.translate(inner.left(), inner.top() + inner.height() * 0.78f - Stages::GROUND_Y * sc);
    p.scale(sc, sc);
    Stages::drawPreview(p, 0, wL, scroll, t);
    const float bx = wL * 0.3f;
    if (page == 0) {
        const float by = Stages::GROUND_Y - 80.0f + std::sin(t * 5.0f) * 14.0f;
        Sprites::drawBird(p, sv.bird, sv.hat, bx, by, wingFrame(), std::cos(t * 5.0f) * -12.0f, 2.4f, sc);
        const float ph = std::fmod(t * 1.4f, 1.0f);
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(argbCol(withAlpha(0xFFFFFFFFu, 1.0f - ph)), 2.0f));
        p.drawEllipse(QPointF(wL * 0.7f, Stages::GROUND_Y - 70.0f), 8.0f + ph * 26.0f, 8.0f + ph * 26.0f);
        p.setPen(Qt::NoPen);
        p.setBrush(Qt::white);
        p.drawEllipse(QPointF(wL * 0.7f, Stages::GROUND_Y - 70.0f), 7.0f, 7.0f);
    } else if (page == 1) {
        const float gap = 70.0f;
        const float px = wL + 30.0f - std::fmod(t * 70.0f, wL + 90.0f);
        Stages::drawPipe(p, 0, px, 100.0f - gap * 0.5f, 100.0f + gap * 0.5f);
        Sprites::drawBird(p, sv.bird, sv.hat, bx, 100.0f + std::sin(t * 3.0f) * 18.0f, wingFrame(), std::sin(t * 3.0f) * 10.0f, 2.4f, sc);
    } else {
        for (int i = 0; i < 5; ++i) {
            Sprites::drawCoin(p, wL * (0.45f + i * 0.1f), Stages::GROUND_Y - 90.0f + std::sin(t * 4.0f + i) * 10.0f,
                              static_cast<int>(t * 8.0f) + i, COIN_UNIT, sc);
        }
        Sprites::drawBird(p, sv.bird, sv.hat == 0 ? 1 : sv.hat, bx, Stages::GROUND_Y - 90.0f + std::sin(t * 4.0f) * 8.0f, wingFrame(), 0.0f, 2.4f, sc);
    }
    p.restore();
}

void GameWidget::drawCredits(QPainter& p) {
    static const char* const creditLines[19] = {
        "FLAPPY BIRD", "RETRO QT EDITION", "", "ENGINE", "C++17 + QT WIDGETS", "",
        "ORIGINAL CONCEPT", "BY DONG NGUYEN", "", "CHIPTUNE AUDIO", "SYNTHESISED ON DEVICE", "",
        "ART", "PIXEL SPRITES AND STAGES", "DRAWN IN CODE", "", "THANKS FOR FLAPPING!", "", ""
    };

    drawGridBackdrop(p);
    const QRectF& r = content;
    const float top = header(p, QStringLiteral("CREDITS"), false);
    const float pw = std::min(dp(480.0f), static_cast<float>(r.width()));
    const QRectF view(W * 0.5f - pw * 0.5f, top, pw, r.bottom() - top);
    ui.glass(p, view, dp(16.0f));
    const float lh = dp(30.0f);
    const float total = 19 * lh + dp(20.0f);
    creditsScroll.update(ui, view, total, lastDt);
    if (!creditsScroll.dragging && creditsScroll.vel == 0.0f && creditsScroll.pos < creditsScroll.maxPos()) {
        creditsScroll.pos += dp(26.0f) * lastDt;
    }

    p.save();
    p.setClipRect(view);
    for (int i = 0; i < 19; ++i) {
        const float y = static_cast<float>(view.top()) + dp(14.0f) + i * lh - creditsScroll.pos;
        if (y < view.top() - lh || y > view.bottom()) continue;
        const QString line = QString::fromLatin1(creditLines[i]);
        const bool head = (i == 0) || (i > 0 && creditLines[i - 1][0] == '\0' && !line.isEmpty() && i < 16);
        if (i == 0) {
            PixelFont::drawGradient(p, line, W * 0.5f, y, PixelFont::fit(line, pw - dp(30.0f), ui.ts(16.0f)), kLogoTop, kLogoBot, kLogoLine);
        } else {
            PixelFont::draw(p, line, W * 0.5f, y + dp(4.0f), ui.ts(head ? 10.0f : 8.5f), head ? Pal::CYAN : Pal::WHITE, PixelFont::CENTER, false);
        }
    }
    p.restore();
    creditsScroll.drawBar(p, ui, view);
}

// ============================================================================== Run screens

void GameWidget::drawReady(QPainter& p) {
    drawWorld(p, true, true);
    drawHud(p, 2);
    const float e = Ease::outBack(screenT / 0.5f);
    const int s = ui.ts(24.0f);
    p.save();
    p.translate(W * 0.5f, H * 0.22f);
    p.scale(e, e);
    p.translate(-W * 0.5f, -H * 0.22f);
    PixelFont::drawGradient(p, QStringLiteral("GET READY!"), W * 0.5f, H * 0.22f - 3.5f * s, s, kLogoTop, kLogoBot, kLogoLine);
    p.restore();

    const float bxp = birdX * k, byp = birdY * k;
    const float ph = std::fmod(t * 1.2f, 1.0f);
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(argbCol(withAlpha(0xFFFFFFFFu, 1.0f - ph)), dp(2.5f)));
    const float rad = dp(34.0f) + ph * dp(36.0f);
    p.drawEllipse(QPointF(bxp, byp), rad, rad);
    p.restore();

    if ((static_cast<int>(t * 2.2f) % 2) == 0) {
        PixelFont::drawOutlined(p, QStringLiteral("TAP TO FLAP"), W * 0.5f, H * 0.66f, ui.ts(15.0f), Pal::WHITE, 0xFF201830u);
    }
    const QString chip = (playMode == 1)
        ? QStringLiteral("LEVEL %1  -  PASS %2 PIPES").arg(curLevel + 1).arg(runGoal)
        : (Stages::get(worldStage).name + QStringLiteral("  -  ") + QString::fromLatin1(kDiffNames[sv.diff]));
    const int cs = ui.ts(8.0f);
    const float cw = PixelFont::width(chip, cs) + dp(28.0f);
    const QRectF cr = rc(W * 0.5f - cw * 0.5f, static_cast<float>(content.bottom()) - dp(30.0f), W * 0.5f + cw * 0.5f, static_cast<float>(content.bottom()));
    ui.panel(p, cr, dp(15.0f), 0xCC0A1030u, 0xFF3C58C8u, dp(1.5f));
    PixelFont::draw(p, chip, static_cast<float>(cr.center().x()), static_cast<float>(cr.center().y()) - 3.5f * cs, cs, Pal::WHITE, PixelFont::CENTER, false);
}

void GameWidget::drawCountdown(QPainter& p) {
    drawWorld(p, true, true);
    drawHud(p, 0);
    p.fillRect(0, 0, W, H, QColor(0, 0, 16, 0x66));
    const int n = std::clamp(static_cast<int>(std::ceil(cdT)), 1, 3);
    const float frac = cdT - std::floor(cdT);
    const int s = ui.ts(80.0f);
    p.save();
    const float sc = 1.0f + 0.5f * (1.0f - frac);
    p.translate(W * 0.5f, H * 0.5f);
    p.scale(sc, sc);
    p.translate(-W * 0.5f, -H * 0.5f);
    PixelFont::drawOutlined(p, QString::number(n), W * 0.5f, H * 0.5f - 3.5f * s, s, Pal::YELLOW, 0xFF402800u);
    p.restore();
    PixelFont::draw(p, QStringLiteral("GET READY"), W * 0.5f, H * 0.5f + 4.0f * s, ui.ts(10.0f), Pal::WHITE);
}

void GameWidget::drawPause(QPainter& p) {
    drawWorld(p, true, true);
    drawHud(p, 0);
    p.fillRect(0, 0, W, H, QColor(0, 0, 16, 160));
    const float e = Ease::outBack(screenT / 0.3f);
    const float pw = std::min(dp(260.0f), W * 0.75f);
    const float pad = dp(14.0f);
    const float ph = dp(26.0f) + dp(46.0f) + dp(8.0f) + dp(38.0f) + dp(8.0f) + dp(38.0f) + dp(8.0f) + dp(38.0f) + pad * 2.0f;
    const float cx = W * 0.5f, cy = H * 0.5f;

    p.save();
    p.translate(cx, cy);
    p.scale(e, e);
    p.translate(-cx, -cy);
    const QRectF pr(cx - pw * 0.5f, cy - ph * 0.5f, pw, ph);
    ui.glass(p, pr, dp(18.0f));
    float y = static_cast<float>(pr.top()) + pad;
    PixelFont::drawGradient(p, QStringLiteral("PAUSED"), cx, y, ui.ts(16.0f), kLogoTop, kLogoBot, kLogoLine);
    y += dp(26.0f) + dp(6.0f);
    const float bw = pw - pad * 2.0f;
    if (ui.button(p, ID_PM, rc(static_cast<float>(pr.left()) + pad, y, static_cast<float>(pr.left()) + pad + bw, y + dp(46.0f)),
                  QStringLiteral("RESUME"), Styles::GREEN, static_cast<int>(Ic::PLAY), true, AudioEngine::Confirm)) {
        startCountdown();
    }
    y += dp(46.0f) + dp(8.0f);
    if (ui.button(p, ID_PM + 1, rc(static_cast<float>(pr.left()) + pad, y, static_cast<float>(pr.left()) + pad + bw, y + dp(38.0f)),
                  QStringLiteral("RESTART"), Styles::BLUE, static_cast<int>(Ic::RETRY))) {
        startRun();
    }
    y += dp(38.0f) + dp(8.0f);
    const float tw = (bw - dp(16.0f)) / 3.0f;
    if (ui.iconButton(p, ID_PM + 2, rc(static_cast<float>(pr.left()) + pad, y, static_cast<float>(pr.left()) + pad + tw, y + dp(38.0f)),
                      sv.sfxOn ? Ic::SND_ON : Ic::SND_OFF, sv.sfxOn ? Styles::BLUE : Styles::GRAY)) {
        sv.sfxOn = !sv.sfxOn; applyAudio(); saveAll();
    }
    if (ui.iconButton(p, ID_PM + 3, rc(static_cast<float>(pr.left()) + pad + tw + dp(8.0f), y, static_cast<float>(pr.left()) + pad + tw * 2.0f + dp(8.0f), y + dp(38.0f)),
                      sv.musicOn ? Ic::MUS_ON : Ic::MUS_OFF, sv.musicOn ? Styles::BLUE : Styles::GRAY)) {
        sv.musicOn = !sv.musicOn; applyAudio(); saveAll();
    }
    if (ui.iconButton(p, ID_PM + 4, rc(static_cast<float>(pr.left()) + pad + tw * 2.0f + dp(16.0f), y, static_cast<float>(pr.left()) + pad + bw, y + dp(38.0f)),
                      sv.haptics ? Ic::VIB_ON : Ic::VIB_OFF, sv.haptics ? Styles::BLUE : Styles::GRAY)) {
        sv.haptics = !sv.haptics; saveAll(); haptic(25);
    }
    y += dp(38.0f) + dp(8.0f);
    if (ui.button(p, ID_PM + 5, rc(static_cast<float>(pr.left()) + pad, y, static_cast<float>(pr.left()) + pad + bw, y + dp(38.0f)),
                  QStringLiteral("QUIT TO MENU"), Styles::RED, static_cast<int>(Ic::HOME))) {
        showModal(QStringLiteral("QUIT TO MENU?"), {QStringLiteral("YOUR CURRENT RUN WILL BE LOST.")}, nullptr,
                  {
                      {QStringLiteral("KEEP PLAYING"), Styles::GRAY, nullptr},
                      {QStringLiteral("QUIT"), Styles::RED, [this]() { saveAll(); go(Scr::Menu); }}
                  }, Pal::RED);
    }
    p.restore();
}

void GameWidget::drawNameEntry(QPainter& p) {
    drawGridBackdrop(p);
    const QRectF& r = content;
    const bool blink = (static_cast<int>(t * 3.0f) % 2) == 0;
    const int s1 = ui.ts(17.0f);
    PixelFont::drawGradient(p, QStringLiteral("NEW HIGH SCORE!"), W * 0.5f, static_cast<float>(r.top()) + dp(4.0f),
                            s1, blink ? kLogoTop : 0xFFFFFFFFu, kLogoBot, kLogoLine);
    static const char* const ranks[10] = {"1ST", "2ND", "3RD", "4TH", "5TH", "6TH", "7TH", "8TH", "9TH", "10TH"};
    const QString rank = QString::fromLatin1(ranks[std::clamp(nameRank, 0, 9)]);
    PixelFont::draw(p, QStringLiteral("RANK %1   SCORE %2").arg(rank).arg(score), W * 0.5f,
                    static_cast<float>(r.top()) + dp(4.0f) + 7.0f * s1 + dp(12.0f), ui.ts(11.0f), Pal::CYAN);

    const float slotW = dp(70.0f), slotH = dp(92.0f), g = dp(16.0f);
    const float total = slotW * 3.0f + g * 2.0f;
    const float sx = W * 0.5f - total * 0.5f;
    const float cy = H * 0.5f + dp(6.0f);
    for (int i = 0; i < 3; ++i) {
        const float x = sx + i * (slotW + g);
        const QRectF slot(x, cy - slotH * 0.5f, slotW, slotH);
        const bool sel = (i == namePos);
        if (ui.logic(ID_NAME + 3 + i, slot)) { namePos = i; audio.play(AudioEngine::Select); }
        ui.panel(p, slot, dp(12.0f), 0xFF0E1650u, sel ? Pal::YELLOW : 0xFF3C58C8u, dp(3.0f));
        const int ls = ui.ts(46.0f);
        PixelFont::drawOutlined(p, QString(QLatin1Char(initials[i])), static_cast<float>(slot.center().x()),
                                static_cast<float>(slot.center().y()) - 3.5f * ls, ls, sel ? Pal::YELLOW : Pal::WHITE, 0xFF201830u);
        if (sel) drawBrackets(p, slot, Pal::YELLOW, (std::sin(t * 6.0f) + 1.0f) * 0.5f);
        const float ab = dp(35.0f);
        if (ui.iconButton(p, ID_NAME + i * 2, QRectF(slot.center().x() - slotW * 0.5f, slot.top() - dp(10.0f) - ab, slotW, ab), Ic::CHEVRON, Styles::BLUE)) {
            namePos = i;
            initials[i] = (initials[i] >= 'Z') ? 'A' : static_cast<char>(initials[i] + 1);
        }
        if (ui.iconButton(p, ID_NAME + i * 2 + 1, QRectF(slot.center().x() - slotW * 0.5f, slot.bottom() + dp(10.0f), slotW, ab), Ic::CHEVRON, Styles::BLUE)) {
            namePos = i;
            initials[i] = (initials[i] <= 'A') ? 'Z' : static_cast<char>(initials[i] - 1);
        }
    }
    const float bw = std::min(dp(176.0f), static_cast<float>(r.width()) * 0.32f);
    if (ui.button(p, ID_NAME + 10, rc(W * 0.5f - bw * 0.5f, static_cast<float>(r.bottom()) - dp(48.0f),
                                       W * 0.5f + bw * 0.5f, static_cast<float>(r.bottom())),
                  QStringLiteral("OK"), Styles::GREEN, static_cast<int>(Ic::CHECK), true, AudioEngine::Confirm)) {
        commitName();
    }
}

void GameWidget::drawGameOver(QPainter& p) {
    if (isLanMatch) { drawMpGameOver(p); return; }

    drawWorld(p, true, false);
    const float e = Ease::outCubic(screenT / 0.45f);
    p.fillRect(0, 0, W, H, QColor(0, 0, 16, static_cast<int>(e * 175)));
    const QRectF& r = content;
    const float pw = std::min(dp(680.0f), static_cast<float>(r.width()));
    const float ph = std::min(dp(310.0f), static_cast<float>(r.height()));
    const float cx = W * 0.5f, cy = H * 0.5f + (1.0f - e) * dp(70.0f);
    const QRectF pr(cx - pw * 0.5f, cy - ph * 0.5f, pw, ph);
    ui.glass(p, pr, dp(18.0f));
    const float pad = dp(16.0f);
    PixelFont::drawGradient(p, QStringLiteral("GAME OVER"), cx, static_cast<float>(pr.top()) + dp(12.0f), ui.ts(20.0f), kOverTop, kOverBot, kOverLine);
    const bool two = pw > dp(520.0f);
    const float bodyTop = static_cast<float>(pr.top()) + dp(12.0f) + 7.0f * ui.ts(20.0f) + dp(16.0f);
    const float btnTop = static_cast<float>(pr.bottom()) - pad - dp(43.0f);
    const float leftX = two ? (static_cast<float>(pr.left()) + pad + (pw * 0.5f - pad * 1.5f) * 0.5f) : cx;
    const int shown = std::min(score, static_cast<int>(score * Ease::outCubic((screenT - 0.3f) / 0.8f)));
    PixelFont::draw(p, QStringLiteral("SCORE"), leftX - dp(30.0f), bodyTop, ui.ts(8.0f), Pal::GRAY);
    PixelFont::drawOutlined(p, QString::number(shown), leftX - dp(30.0f), bodyTop + dp(14.0f), ui.ts(30.0f), Pal::WHITE, 0xFF201830u);
    const int medal = medalFor(score);
    Sprites::drawTrophy(p, leftX + dp(62.0f), bodyTop + dp(34.0f), dp(54.0f), medal >= 0 ? medal : 3, 1.0f, medal >= 0 ? 255 : 120);
    const float by2 = bodyTop + dp(14.0f) + 7.0f * ui.ts(30.0f) + dp(14.0f);
    PixelFont::draw(p, QStringLiteral("BEST %1").arg(sv.best), leftX - dp(30.0f), by2, ui.ts(11.0f), Pal::GOLD);
    if (newBest && (static_cast<int>(t * 4.0f) % 2 == 0)) {
        ui.icon(p, Ic::STAR, leftX - dp(76.0f), by2 + dp(24.0f), dp(18.0f), Pal::GOLD);
        PixelFont::draw(p, QStringLiteral("NEW BEST!"), leftX - dp(10.0f), by2 + dp(18.0f), ui.ts(11.0f), Pal::YELLOW);
    }
    Sprites::drawCoin(p, leftX - dp(70.0f), by2 + dp(52.0f), static_cast<int>(t * 8.0f), dp(14.0f) / 15.0f, 1.0f);
    PixelFont::draw(p, QStringLiteral("+%1 COINS").arg(runCoins), leftX, by2 + dp(52.0f) - 3.5f * ui.ts(9.0f), ui.ts(9.0f), Pal::GOLD, PixelFont::CENTER, false);

    if (two) {
        const float bx = cx + pad * 0.5f;
        const QRectF board = rc(bx, bodyTop - dp(2.0f), static_cast<float>(pr.right()) - pad, btnTop - dp(8.0f));
        ui.panel(p, board, dp(12.0f), 0x66080C28u, 0xFF2A3A90u, dp(1.5f));
        PixelFont::draw(p, QStringLiteral("TODAY'S TOP FLYERS"), static_cast<float>(board.center().x()), static_cast<float>(board.top()) + dp(7.0f),
                        PixelFont::fit(QStringLiteral("TODAY'S TOP FLYERS"), static_cast<float>(board.width()) - dp(8.0f), ui.ts(8.0f)), Pal::CYAN, PixelFont::CENTER, false);
        const float rh = (static_cast<float>(board.height()) - dp(24.0f)) / 5.0f;
        for (int i = 0; i < 5; ++i) {
            const float y = static_cast<float>(board.top()) + dp(22.0f) + i * rh;
            const bool hl = (i == highlightRank && (static_cast<int>(t * 4.0f) % 2 == 0));
            if (hl) p.fillRect(QRectF(board.left() + dp(4.0f), y, board.width() - dp(8.0f), rh), argbCol(0x55F8C830u));
            const int ts2 = ui.ts(9.0f);
            const float ty = y + rh * 0.5f - 3.5f * ts2;
            PixelFont::draw(p, QString::number(i + 1), static_cast<float>(board.left()) + dp(14.0f), ty, ts2, Pal::GRAY, PixelFont::CENTER, false);
            PixelFont::draw(p, sv.names[i], static_cast<float>(board.left()) + dp(34.0f), ty, ts2, i == highlightRank ? Pal::YELLOW : Pal::WHITE, PixelFont::LEFT, false);
            PixelFont::draw(p, QString::number(sv.scores[i]), static_cast<float>(board.right()) - dp(12.0f), ty, ts2, Pal::YELLOW, PixelFont::RIGHT, false);
        }
    }

    const float g = dp(10.0f);
    const float bw1 = (pw - pad * 2.0f - g * 2.0f) * 0.44f;
    const float bw2 = (pw - pad * 2.0f - g * 2.0f) * 0.28f;
    float bx = static_cast<float>(pr.left()) + pad;
    if (ui.button(p, ID_GO, rc(bx, btnTop, bx + bw1, btnTop + dp(43.0f)), QStringLiteral("RETRY"), Styles::GREEN, static_cast<int>(Ic::RETRY), true, AudioEngine::Confirm, std::sin(t * 3.0f) * 0.015f)) startRun();
    bx += bw1 + g;
    if (ui.button(p, ID_GO + 1, rc(bx, btnTop, bx + bw2, btnTop + dp(43.0f)), QStringLiteral("SHOP"), Styles::YELLOW, static_cast<int>(Ic::SHOP))) go(Scr::Shop);
    bx += bw2 + g;
    if (ui.button(p, ID_GO + 2, rc(bx, btnTop, bx + bw2, btnTop + dp(43.0f)), QStringLiteral("MENU"), Styles::BLUE, static_cast<int>(Ic::HOME))) go(Scr::Menu);
}

// ============================================================================== Levels (Jungle Trail)

void GameWidget::drawJungle(QPainter& p, float off) {
    const float w = static_cast<float>(W), h = static_cast<float>(H);
    if (jungleGradH != H) {
        jungleGradH = H;
        QLinearGradient lg(0, 0, 0, h);
        lg.setColorAt(0.0, argbCol(0xFF0B3B2Au));
        lg.setColorAt(0.35, argbCol(0xFF1E7B3Cu));
        lg.setColorAt(0.75, argbCol(0xFF6FC24Cu));
        lg.setColorAt(1.0, argbCol(0xFFC4EC80u));
        jungleGradBrush = QBrush(lg);
    }
    p.fillRect(0, 0, W, H, jungleGradBrush);

    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(Qt::NoPen);

    // Light shafts
    for (int i = 0; i < 4; ++i) {
        float x = std::fmod(i * dp(260.0f) - off * 0.1f, w + dp(300.0f));
        if (x < 0.0f) x += w + dp(300.0f);
        x -= dp(150.0f);
        QPainterPath path;
        path.moveTo(x, 0.0f); path.lineTo(x + dp(46.0f), 0.0f);
        path.lineTo(x + dp(230.0f), h * 0.85f); path.lineTo(x + dp(150.0f), h * 0.85f);
        path.closeSubpath();
        p.fillPath(path, argbCol(0x14FFFFE0u));
    }

    // Far trees
    const float step = dp(74.0f);
    int first = static_cast<int>(std::floor(off * 0.22f / step)) - 1;
    int cnt = static_cast<int>(w / step) + 4;
    for (int i = first; i < first + cnt; ++i) {
        const int hv = static_cast<int>(hsh(i) & 0xFFu);
        const float x = i * step - off * 0.22f + (hv % 20) * dp(1.0f);
        const float th = dp(80.0f) + (hv % 50) * dp(1.2f);
        const float by = h * 0.8f;
        p.fillRect(QRectF(x - dp(4.0f), by - th, dp(8.0f), th), argbCol(0xFF0C4026u));
        p.setBrush(argbCol(0xFF125A34u));
        p.drawEllipse(QPointF(x, by - th), dp(30.0f), dp(30.0f));
        p.drawEllipse(QPointF(x - dp(18.0f), by - th + dp(10.0f)), dp(22.0f), dp(22.0f));
        p.drawEllipse(QPointF(x + dp(18.0f), by - th + dp(10.0f)), dp(22.0f), dp(22.0f));
    }

    // Hanging vines
    const float vstep = dp(120.0f);
    first = static_cast<int>(std::floor(off * 0.5f / vstep)) - 1;
    cnt = static_cast<int>(w / vstep) + 3;
    for (int i = first; i < first + cnt; ++i) {
        const int hv = static_cast<int>(hsh(i * 7 + 3) & 0xFFu);
        const float x = i * vstep - off * 0.5f + (hv % 40) * dp(1.0f);
        const float len = dp(50.0f) + (hv % 90) * dp(1.0f);
        const float sway = std::sin(t * 1.2f + i) * dp(5.0f);
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(argbCol(0xFF1B6A28u), dp(3.0f)));
        p.drawLine(QPointF(x, 0.0f), QPointF(x + sway, len));
        p.setPen(Qt::NoPen);
        p.setBrush(argbCol(0xFF2E9A3Au));
        for (int j = 1; j <= 3; ++j) {
            const float ly = len * j / 3.2f;
            const float lx = x + sway * j / 3.0f;
            p.drawEllipse(QRectF(lx - dp(9.0f), ly - dp(4.0f), dp(10.0f), dp(8.0f)));
            p.drawEllipse(QRectF(lx - dp(1.0f), ly, dp(10.0f), dp(8.0f)));
        }
    }

    // Foreground bushes + flowers
    const float bstep = dp(90.0f);
    first = static_cast<int>(std::floor(off * 0.9f / bstep)) - 1;
    cnt = static_cast<int>(w / bstep) + 3;
    for (int i = first; i < first + cnt; ++i) {
        const int hv = static_cast<int>(hsh(i * 13 + 5) & 0xFFu);
        const float x = i * bstep - off * 0.9f + (hv % 30) * dp(1.0f);
        const float by = h - dp(6.0f) - (hv % 14) * dp(1.0f);
        p.setBrush(argbCol(0xFF2F8E34u));
        p.drawEllipse(QPointF(x, by), dp(26.0f), dp(26.0f));
        p.drawEllipse(QPointF(x + dp(22.0f), by + dp(6.0f)), dp(20.0f), dp(20.0f));
        p.setBrush(argbCol(0xFF47B047u));
        p.drawEllipse(QPointF(x - dp(8.0f), by - dp(8.0f)), dp(16.0f), dp(16.0f));
        p.setBrush(argbCol((hv % 3 == 0) ? 0xFFFF7AB8u : (hv % 3 == 1 ? 0xFFFFE050u : 0xFFFFFFFFu)));
        p.drawEllipse(QPointF(x + dp(6.0f), by - dp(14.0f)), dp(3.0f), dp(3.0f));
    }

    // Fireflies
    for (int i = 0; i < 14; ++i) {
        const quint32 hv = hsh(i * 31 + 9);
        float fx = std::fmod((hv & 0xFFFFu) / 65535.0f * w + std::sin(t * 0.6f + i) * dp(24.0f) - off * 0.3f, w);
        const float fy = h * 0.2f + ((hv >> 16) & 0xFFu) / 255.0f * h * 0.55f + std::cos(t * 0.8f + i) * dp(14.0f);
        if (fx < 0.0f) fx += w;
        p.setBrush(argbCol(withAlpha(0xFFFFF4A0u, 0.35f + 0.35f * std::sin(t * 3.0f + i))));
        p.drawEllipse(QPointF(fx, fy), dp(2.0f), dp(2.0f));
    }
    p.restore();
}

void GameWidget::drawLevels(QPainter& p) {
    static constexpr float nodeFrac[10] = {0.70f, 0.42f, 0.66f, 0.34f, 0.60f, 0.30f, 0.68f, 0.38f, 0.62f, 0.40f};
    const float spacing = dp(138.0f);
    const float padL = dp(110.0f), padR = dp(130.0f);
    const float contentW = padL + padR + spacing * (Levels::COUNT - 1);
    const QRectF view(0, 0, W, H);
    if (jumpLevels) {
        int tgt = 0;
        for (int i = 0; i < Levels::COUNT; ++i) if (levelUnlocked(i)) tgt = i;
        lvlScroll.contentLen = contentW;
        lvlScroll.viewLen = static_cast<float>(W);
        lvlScroll.jump(padL + tgt * spacing - W * 0.4f);
        jumpLevels = false;
    }
    lvlScroll.update(ui, view, contentW, lastDt);
    const float off = lvlScroll.pos;
    drawJungle(p, off);

    const float top = static_cast<float>(content.top()) + dp(64.0f);
    const float bottom = H - std::max(insB, dp(4.0f)) - dp(70.0f);
    float xs[Levels::COUNT], ys[Levels::COUNT];
    for (int i = 0; i < Levels::COUNT; ++i) {
        xs[i] = padL + i * spacing - off;
        ys[i] = top + (bottom - top) * nodeFrac[i];
    }

    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setBrush(Qt::NoBrush);
    for (int i = 0; i < Levels::COUNT - 1; ++i) {
        if (xs[i + 1] < -dp(60.0f) || xs[i] > W + dp(60.0f)) continue;
        const float mx = (xs[i] + xs[i + 1]) * 0.5f;
        QPainterPath path;
        path.moveTo(xs[i], ys[i]);
        path.cubicTo(mx, ys[i], mx, ys[i + 1], xs[i + 1], ys[i + 1]);
        const bool done = sv.lvlStars[i] > 0;
        p.setPen(QPen(argbCol(0xFF2E2210u), dp(22.0f), Qt::SolidLine, Qt::RoundCap));
        p.drawPath(path);
        p.setPen(QPen(argbCol(done ? 0xFFEBCB85u : 0xFF8FA37Eu), dp(15.0f), Qt::SolidLine, Qt::RoundCap));
        p.drawPath(path);
        QPen dashPen(argbCol(0xA0FFFFFFu), dp(2.5f), Qt::CustomDashLine, Qt::RoundCap);
        dashPen.setDashPattern({3.2, 3.2});
        p.setPen(dashPen);
        p.drawPath(path);
    }
    p.restore();

    int frontier = 0;
    for (int i = 0; i < Levels::COUNT; ++i) {
        if (levelUnlocked(i) && sv.lvlStars[i] == 0) { frontier = i; break; }
        else if (levelUnlocked(i)) frontier = i;
    }
    static constexpr quint32 stageCol[3] = {0xFF3CB04Au, 0xFF8A4AF0u, 0xFFE8A030u};
    for (int i = 0; i < Levels::COUNT; ++i) {
        const float cx = xs[i], cy = ys[i];
        if (cx < -dp(80.0f) || cx > W + dp(80.0f)) continue;
        const auto& d = Levels::def(i);
        const bool unlocked = levelUnlocked(i);
        const int stars = sv.lvlStars[i];
        const bool boss = (i == Levels::COUNT - 1);
        const float rad = boss ? dp(34.0f) : dp(27.0f);
        const bool cur = unlocked && stars == 0;
        const float pulse = cur ? (1.0f + 0.06f * std::sin(t * 5.0f)) : 1.0f;
        const QRectF hitR(cx - rad - dp(6.0f), cy - rad - dp(6.0f), (rad + dp(6.0f)) * 2.0f, rad * 2.0f + dp(28.0f));
        if (ui.logic(ID_LVL + i, hitR)) {
            audio.play(AudioEngine::Select);
            if (unlocked) showLevelModal(i);
            else { toast(QStringLiteral("LOCKED"), QStringLiteral("CLEAR LEVEL %1 FIRST").arg(i), 2); audio.play(AudioEngine::Denied); }
        }
        const float press = ui.isDown(ID_LVL + i, hitR) ? 0.93f : 1.0f;
        const float sc = pulse * press;

        p.save();
        p.setRenderHint(QPainter::Antialiasing, true);
        p.translate(cx, cy);
        p.scale(sc, sc);
        p.translate(-cx, -cy);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0, 0, 0, 0x55));
        p.drawEllipse(QRectF(cx - rad, cy + rad * 0.55f, rad * 2.0f, rad * 0.65f));
        p.setBrush(argbCol(stars > 0 ? Pal::GOLD : (unlocked ? 0xFFFFFFFFu : 0xFF55655Cu)));
        p.drawEllipse(QPointF(cx, cy), rad, rad);
        p.setBrush(argbCol(!unlocked ? 0xFF6F8077u : (boss ? 0xFFD83A30u : stageCol[std::clamp(d.stage, 0, 2)])));
        p.drawEllipse(QPointF(cx, cy), rad - dp(4.0f), rad - dp(4.0f));
        p.setBrush(QColor(255, 255, 255, 0x38));
        p.drawEllipse(QRectF(cx - rad * 0.7f, cy - rad * 0.85f, rad * 1.4f, rad * 0.8f));
        if (unlocked) {
            const int ns = ui.ts(boss ? 18.0f : 15.0f);
            PixelFont::draw(p, QString::number(i + 1), cx, cy - 3.5f * ns, ns, Pal::WHITE, PixelFont::CENTER, true);
        } else {
            ui.icon(p, Ic::LOCK, cx, cy, rad * 0.9f, 0xFFD8E0DCu);
        }
        p.restore();

        if (unlocked) {
            const float sy = cy + rad + dp(11.0f);
            for (int s = 0; s < 3; ++s) {
                const float sx = cx + (s - 1) * dp(18.0f);
                ui.icon(p, Ic::STAR, sx, sy + (s == 1 ? dp(3.0f) : 0.0f), dp(17.0f), s < stars ? Pal::GOLD : 0x66000000u);
            }
        }
        if (boss) PixelFont::draw(p, QStringLiteral("BOSS"), cx, cy - rad - dp(14.0f), ui.ts(9.0f), Pal::RED, PixelFont::CENTER, true);
        if (i == frontier) {
            Sprites::drawBird(p, sv.bird, sv.hat, cx, cy - rad - dp(30.0f) + std::sin(t * 3.0f) * dp(4.0f), wingFrame(), 0.0f, dp(1.6f), 1.0f);
        }
    }

    p.fillRect(QRectF(0, 0, W, content.top() + dp(52.0f)), argbCol(0x66051A0Eu));
    header(p, QStringLiteral("JUNGLE TRAIL"));
    const QRectF chip = rc(W * 0.5f - dp(60.0f), static_cast<float>(content.top()) + dp(46.0f),
                           W * 0.5f + dp(60.0f), static_cast<float>(content.top()) + dp(66.0f));
    ui.panel(p, chip, dp(10.0f), 0xCC0C2A18u, Pal::GOLD, dp(1.5f));
    ui.icon(p, Ic::STAR, static_cast<float>(chip.left()) + dp(16.0f), static_cast<float>(chip.center().y()), dp(14.0f), Pal::GOLD);
    PixelFont::draw(p, QStringLiteral("%1/30").arg(totalStars()), static_cast<float>(chip.center().x()) + dp(8.0f),
                    static_cast<float>(chip.center().y()) - 3.5f * ui.ts(8.0f), ui.ts(8.0f), Pal::WHITE, PixelFont::CENTER, false);
}

void GameWidget::drawLevelEnd(QPainter& p) {
    drawWorld(p, true, false);
    const float e = Ease::outCubic(screenT / 0.45f);
    p.fillRect(0, 0, W, H, QColor(0, 0, 16, static_cast<int>(e * 175)));
    const QRectF& r = content;
    const float pw = std::min(dp(470.0f), static_cast<float>(r.width()));
    const float ph = std::min(dp(290.0f), static_cast<float>(r.height()));
    const float cx = W * 0.5f, cy = H * 0.5f + (1.0f - e) * dp(60.0f);
    const QRectF pr(cx - pw * 0.5f, cy - ph * 0.5f, pw, ph);
    ui.glass(p, pr, dp(18.0f), Pal::PANEL, levelWon ? Pal::GOLD : Pal::BORDER);
    const float pad = dp(16.0f);
    const auto& d = Levels::def(curLevel);
    const QString title = levelWon ? QStringLiteral("LEVEL CLEAR!") : QStringLiteral("LEVEL FAILED");
    const int tts = PixelFont::fit(title, pw - pad * 2.0f, ui.ts(18.0f));
    if (levelWon) PixelFont::drawGradient(p, title, cx, static_cast<float>(pr.top()) + dp(12.0f), tts, kLogoTop, kLogoBot, kLogoLine);
    else PixelFont::drawGradient(p, title, cx, static_cast<float>(pr.top()) + dp(12.0f), tts, kOverTop, kOverBot, kOverLine);
    const QString sub = QStringLiteral("LEVEL %1  %2").arg(curLevel + 1).arg(QString::fromLatin1(d.name));
    PixelFont::draw(p, sub, cx, static_cast<float>(pr.top()) + dp(12.0f) + 7.0f * tts + dp(8.0f),
                    PixelFont::fit(sub, pw - pad * 2.0f, ui.ts(9.0f)), Pal::CYAN);

    const float sy = static_cast<float>(pr.top()) + dp(104.0f);
    for (int i = 0; i < 3; ++i) {
        const bool earned = levelWon && i < lvlStarsGot;
        const float appear = earned ? Ease::outBack((screenT - 0.4f - i * 0.25f) / 0.35f) : 1.0f;
        ui.icon(p, Ic::STAR, cx + (i - 1) * dp(58.0f), sy - (i == 1 ? dp(8.0f) : 0.0f), dp(46.0f) * appear,
                earned ? Pal::GOLD : 0xFF3A4688u);
    }
    const QString info = levelWon
        ? QStringLiteral("PIPES %1/%2   COINS %3   +%4 BONUS").arg(score).arg(runGoal).arg(lvlCoinTaken).arg(lvlReward)
        : QStringLiteral("PIPES %1/%2 - SO CLOSE!").arg(score).arg(runGoal);
    PixelFont::draw(p, info, cx, sy + dp(34.0f), PixelFont::fit(info, pw - pad * 2.0f, ui.ts(9.0f)), Pal::WHITE);
    const QString hint = levelWon
        ? (lvlStarsGot < 3 ? QStringLiteral("GRAB MORE COINS FOR MORE STARS!") : QStringLiteral("PERFECT RUN!"))
        : QStringLiteral("TIP: GRAB SHIELD ORBS TO SURVIVE A HIT");
    PixelFont::draw(p, hint, cx, sy + dp(50.0f), PixelFont::fit(hint, pw - pad * 2.0f, ui.ts(7.0f)), Pal::GRAY);

    const float btnTop = static_cast<float>(pr.bottom()) - pad - dp(43.0f);
    const bool hasNext = levelWon && curLevel < Levels::COUNT - 1;
    const int n = hasNext ? 3 : 2;
    const float g = dp(10.0f);
    const float bw = (pw - pad * 2.0f - g * (n - 1)) / n;
    float bx = static_cast<float>(pr.left()) + pad;
    if (ui.button(p, ID_LVL_END, rc(bx, btnTop, bx + bw, btnTop + dp(43.0f)), QStringLiteral("RETRY"), Styles::GREEN, static_cast<int>(Ic::RETRY), true, AudioEngine::Confirm)) startRun();
    bx += bw + g;
    if (hasNext) {
        if (ui.button(p, ID_LVL_END + 1, rc(bx, btnTop, bx + bw, btnTop + dp(43.0f)), QStringLiteral("NEXT"), Styles::YELLOW, static_cast<int>(Ic::PLAY), true, AudioEngine::Confirm, std::sin(t * 3.0f) * 0.02f)) {
            startLevel(curLevel + 1);
        }
        bx += bw + g;
    }
    if (ui.button(p, ID_LVL_END + 2, rc(bx, btnTop, bx + bw, btnTop + dp(43.0f)), QStringLiteral("MAP"), Styles::BLUE, static_cast<int>(Ic::HOME))) go(Scr::Levels);
}

// ============================================================================== Profile

void GameWidget::drawProfile(QPainter& p) {
    drawGridBackdrop(p);
    const QRectF& r = content;
    const float top = header(p, QStringLiteral("PROFILE"), false);
    const float gap = dp(10.0f);
    const float leftW = std::min(dp(190.0f), static_cast<float>(r.width()) * 0.32f);
    const QRectF leftR(r.left(), top, leftW, r.bottom() - top);
    const QRectF rightR(leftR.right() + gap, top, r.right() - (leftR.right() + gap), r.bottom() - top);

    ui.glass(p, leftR, dp(14.0f));
    const float cx = static_cast<float>(leftR.center().x());
    const float by = static_cast<float>(leftR.top()) + dp(50.0f);
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(Qt::NoPen);
    p.setBrush(argbCol(0x2230D8FFu));
    p.drawEllipse(QPointF(cx, by), dp(40.0f), dp(40.0f));
    p.restore();
    Sprites::drawBird(p, sv.bird, sv.hat, cx, by + std::sin(t * 3.0f) * dp(3.0f), wingFrame(), std::sin(t * 3.0f + 1.0f) * 6.0f, dp(3.4f), 1.0f);
    const QString nm = sv.playerName.isEmpty() ? QStringLiteral("...") : sv.playerName;
    const int ns = PixelFont::fit(nm, static_cast<float>(leftR.width()) - dp(16.0f), ui.ts(12.0f));
    const float ny = by + dp(44.0f);
    PixelFont::draw(p, nm, cx, ny, ns, Pal::WHITE, PixelFont::CENTER, true);
    PixelFont::draw(p, QStringLiteral("#%1").arg(sv.playerTag), cx, ny + 7.0f * ns + dp(5.0f), ui.ts(8.0f), Pal::GRAY, PixelFont::CENTER, false);
    const QString title = playerTitle();
    PixelFont::draw(p, title, cx, ny + 7.0f * ns + dp(20.0f), PixelFont::fit(title, static_cast<float>(leftR.width()) - dp(16.0f), ui.ts(9.0f)), Pal::GOLD, PixelFont::CENTER, true);
    float sy = ny + 7.0f * ns + dp(42.0f);
    const int st = ui.ts(8.0f);
    const QPair<QString, QString> statRows[4] = {
        {QStringLiteral("BEST"), QString::number(sv.best)},
        {QStringLiteral("GAMES"), QString::number(sv.games)},
        {QStringLiteral("COINS"), QString::number(sv.coins)},
        {QStringLiteral("GEMS"), QString::number(sv.gems)}
    };
    for (const auto& row : statRows) {
        PixelFont::draw(p, row.first, static_cast<float>(leftR.left()) + dp(14.0f), sy, st, Pal::GRAY, PixelFont::LEFT, false);
        PixelFont::draw(p, row.second, static_cast<float>(leftR.right()) - dp(14.0f), sy, st, Pal::WHITE, PixelFont::RIGHT, false);
        sy += dp(16.0f);
    }

    // Name field + random button
    const QRectF nameR(rightR.left(), top, rightR.width() - dp(112.0f), dp(44.0f));
    ui.panel(p, nameR, dp(10.0f), 0xFF0C1240u, Pal::CYAN, dp(2.0f));
    const QString& shown = sv.playerName;
    const int fs = PixelFont::fit(shown.isEmpty() ? QStringLiteral("A") : shown, static_cast<float>(nameR.width()) - dp(72.0f), ui.ts(16.0f));
    const float textW = shown.isEmpty() ? 0.0f : static_cast<float>(PixelFont::width(shown, fs));
    PixelFont::draw(p, shown, static_cast<float>(nameR.left()) + dp(14.0f), static_cast<float>(nameR.center().y()) - 3.5f * fs, fs, Pal::WHITE, PixelFont::LEFT, true);
    if ((static_cast<int>(t * 2.0f) % 2) == 0 && shown.size() < 10) {
        const float kx = static_cast<float>(nameR.left()) + dp(14.0f) + textW + dp(3.0f);
        p.fillRect(QRectF(kx, static_cast<float>(nameR.center().y()) - 3.5f * fs, fs, 7.0f * fs), argbCol(Pal::CYAN));
    }
    PixelFont::draw(p, QStringLiteral("%1/10").arg(shown.size()), static_cast<float>(nameR.right()) - dp(10.0f),
                    static_cast<float>(nameR.center().y()) - 3.5f * ui.ts(7.0f), ui.ts(7.0f), Pal::GRAY, PixelFont::RIGHT, false);
    const QRectF diceR(nameR.right() + dp(8.0f), top, rightR.right() - (nameR.right() + dp(8.0f)), dp(44.0f));
    if (ui.button(p, ID_NAME_DICE, diceR, QStringLiteral("RANDOM"), Styles::PURPLE, static_cast<int>(Ic::RETRY))) {
        sv.playerName = genName();
    }

    // Retro keyboard
    const float kbTop = top + dp(54.0f);
    const float kg = dp(4.0f);
    const float keyW = (static_cast<float>(rightR.width()) - kg * 9.0f) / 10.0f;
    const float keyH = std::min(dp(42.0f), (static_cast<float>(rightR.bottom()) - kbTop - kg * 3.0f) / 4.0f);
    static const char* const kRows[4] = {"1234567890", "QWERTYUIOP", "ASDFGHJKL", "ZXCVBNM"};
    int kid = 0;
    for (int ri = 0; ri < 4; ++ri) {
        const QString row = QString::fromLatin1(kRows[ri]);
        const float ky = kbTop + ri * (keyH + kg);
        for (int ci = 0; ci < row.size(); ++ci) {
            const float kx = static_cast<float>(rightR.left()) + ci * (keyW + kg);
            if (ui.button(p, ID_KEY + kid, rc(kx, ky, kx + keyW, ky + keyH), QString(row[ci]), Styles::DARK)) {
                typeKey(row[ci]);
            }
            ++kid;
        }
        if (ri == 2) {
            const float dx = static_cast<float>(rightR.left()) + 9.0f * (keyW + kg);
            if (ui.button(p, ID_KEY + 38, rc(dx, ky, dx + keyW, ky + keyH), QStringLiteral("DEL"), Styles::RED)) {
                if (!sv.playerName.isEmpty()) sv.playerName.chop(1);
            }
        }
        if (ri == 3) {
            const float sx = static_cast<float>(rightR.left()) + 7.0f * (keyW + kg);
            if (ui.button(p, ID_KEY + 39, rc(sx, ky, sx + keyW * 3.0f + kg * 2.0f, ky + keyH), QStringLiteral("SPACE"), Styles::BLUE)) {
                typeKey(QLatin1Char(' '));
            }
        }
    }
}
