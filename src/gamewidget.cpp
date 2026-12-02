#include "gamewidget.h"

#include <QCloseEvent>
#include <QDateTime>
#include <QKeyEvent>
#include <QLinearGradient>
#include <QMouseEvent>
#include <QPaintEvent>
#include <QRadialGradient>
#include <QResizeEvent>
#include <QTouchEvent>
#include <QWheelEvent>
#include <algorithm>
#include <cmath>

#include "gem.h"
#include "pixelfont.h"
#include "sprites.h"
#include "stages.h"

namespace {

constexpr float kTwoPi = 6.2831853f;

constexpr float kDiffGap[3]       = {102.0f, 88.0f, 76.0f};
constexpr float kDiffSpeed[3]     = {104.0f, 120.0f, 138.0f};
constexpr float kDiffSpacing[3]   = {172.0f, 160.0f, 150.0f};
constexpr int   kDiffCoin[3]      = {1, 1, 2};

const char* const kNameAdj[20] = {
    "ZIPPY", "LUCKY", "SNEAKY", "JOLLY", "SPICY", "CHILL", "BRAVE", "SLEEPY", "TURBO", "COSMIC",
    "FUZZY", "NINJA", "ROYAL", "SALTY", "SUNNY", "WILD", "CRISPY", "MIGHTY", "LAZY", "SWIFT"
};
const char* const kNameBird[20] = {
    "WREN", "KIWI", "OWL", "FINCH", "ROBIN", "CROW", "EMU", "DUCK", "LARK", "HAWK",
    "TERN", "IBIS", "DOVE", "SWAN", "PUFFIN", "MYNA", "JAY", "STORK", "PARROT", "EAGLE"
};

constexpr quint32 kRainbow[6] = {
    0xFFF03030u, 0xFFF89020u, 0xFFF8E030u, 0xFF40D850u, 0xFF3898F8u, 0xFF9060E8u
};

constexpr quint32 kLogoTop  = 0xFFFCE050u;
constexpr quint32 kLogoBot  = 0xFFE87018u;
constexpr quint32 kLogoLine = 0xFF481C10u;

struct TrophyDefLocal {
    const char* name;
    const char* desc;
    int reward;
    int target;
};

constexpr TrophyDefLocal kTrophies[11] = {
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

int popcount(quint32 v) {
    int c = 0;
    while (v) { c += (v & 1u); v >>= 1; }
    return c;
}

}  // namespace

// ============================================================================== PartPool

void GameWidget::PartPool::spawn(float x, float y, float vx, float vy, float life,
                                 quint32 col, float size, int kind, float grav) {
    if (ps.isEmpty()) return;
    int tries = 0;
    while (ps[next].alive && tries < ps.size()) {
        next = (next + 1) % ps.size();
        ++tries;
    }
    Particle& p = ps[next];
    next = (next + 1) % ps.size();
    p.alive = true;
    p.x = x; p.y = y; p.vx = vx; p.vy = vy;
    p.life = life; p.max = life;
    p.col = col; p.size = size; p.kind = kind; p.grav = grav;
}

void GameWidget::PartPool::update(float dt) {
    for (Particle& p : ps) {
        if (!p.alive) continue;
        p.x += p.vx * dt;
        p.y += p.vy * dt;
        p.vy += p.grav * dt;
        p.life -= dt;
        if (p.life <= 0.0f) p.alive = false;
    }
}

void GameWidget::PartPool::clear() {
    for (Particle& p : ps) p.alive = false;
}

// ============================================================================== Lifecycle

GameWidget::GameWidget(QWidget* parent)
    : QWidget(parent),
      prefs(QStringLiteral("RetroQt"), QStringLiteral("FlappyBird")),
      ui(1.5f),
      audio(this),
      lanNetwork(this) {
    setWindowTitle(QStringLiteral("FLAPPY BIRD"));
    setFocusPolicy(Qt::StrongFocus);
    setAttribute(Qt::WA_AcceptTouchEvents, true);
    setAttribute(Qt::WA_OpaquePaintEvent, true);
    setMouseTracking(true);
    setMinimumSize(640, 360);
    resize(960, 540);

    rngState = static_cast<quint32>(QDateTime::currentMSecsSinceEpoch() | 1LL);
    loadSave();
    cfg.load(prefs);

    const QString ip = lanNetwork.getLocalIpAddress();
    const int dot = ip.lastIndexOf(QLatin1Char('.'));
    joinInfo.clear();
    Q_UNUSED(dot);

    applyAudio();
    ui.onClick = [this](int sfx) {
        audio.play(static_cast<AudioEngine::Sfx>(sfx));
        haptic(8);
    };
    splash.load(QStringLiteral(":/assets/loading_splash.png"));
    setupWeather();
    for (int i = 0; i < 3; ++i) pvSel[i] = 0;
    for (int i = 0; i < 8; ++i) { seatPop[i] = 1.0f; seatWas[i] = false; }

    updateMetrics();

    // Prepare procedural stages & chiptune audio at startup
    Stages::prepare([this](float prog) { assetProgress = 0.7f * prog; });
    audio.init();
    assetProgress = 1.0f;
    loadStarted = true;

    clock.start();
    lastNs = clock.nsecsElapsed();
    connect(&frameTimer, &QTimer::timeout, this, &GameWidget::tick);
    frameTimer.start(8);  // ~120 Hz smooth loop
}

GameWidget::~GameWidget() {
    saveAll();
}

void GameWidget::onAppPause() {
    if (isLanMatch && (scr == Scr::Play || scr == Scr::Countdown)) {
        leaveLanFully();
        scr = Scr::Menu;
    } else if (scr == Scr::Play || scr == Scr::Countdown) {
        scr = Scr::Pause;
    }
    audio.onAppPause();
    saveAll();
}

void GameWidget::onAppResume() {
    audio.onAppResume();
    lastNs = clock.nsecsElapsed();
}

void GameWidget::closeEvent(QCloseEvent* e) {
    leaveLanFully();
    saveAll();
    QWidget::closeEvent(e);
}

void GameWidget::resizeEvent(QResizeEvent* e) {
    QWidget::resizeEvent(e);
    updateMetrics();
}

void GameWidget::updateMetrics() {
    W = std::max(1, width());
    H = std::max(1, height());
    ui.d = std::max(0.75f, static_cast<float>(H) / 380.0f);
    k = static_cast<float>(H) / Stages::WORLD_H;
    worldW = static_cast<float>(W) / k;
    birdX = std::clamp(worldW * 0.2f, 84.0f, 130.0f);
    overlaysReady = false;
    jungleGradH = 0;
}

void GameWidget::tick() {
    const qint64 now = clock.nsecsElapsed();
    float dt = static_cast<float>(now - lastNs) / 1e9f;
    lastNs = now;
    dt = std::clamp(dt, 0.002f, 0.05f);
    lastDt = dt;

    handleNetworkMessages();
    update(dt);
    repaint();

    ui.pressedNow = false;
    ui.releasedNow = false;
    ui.wheelDeltaY = 0.0f;
    ui.wheelUsed = false;
}

void GameWidget::paintEvent(QPaintEvent*) {
    QPainter p(this);
    render(p);
}

// ============================================================================== Input

void GameWidget::mousePressEvent(QMouseEvent* e) {
    if (e->button() != Qt::LeftButton) return;
    const QPointF pos = e->position();
    ui.ptrDown = true;
    ui.ptrX = static_cast<float>(pos.x());
    ui.ptrY = static_cast<float>(pos.y());
    ui.downX = ui.ptrX;
    ui.downY = ui.ptrY;
    ui.pressedNow = true;
}

void GameWidget::mouseMoveEvent(QMouseEvent* e) {
    const QPointF pos = e->position();
    ui.ptrX = static_cast<float>(pos.x());
    ui.ptrY = static_cast<float>(pos.y());
}

void GameWidget::mouseReleaseEvent(QMouseEvent* e) {
    if (e->button() != Qt::LeftButton) return;
    const QPointF pos = e->position();
    ui.ptrDown = false;
    ui.ptrX = static_cast<float>(pos.x());
    ui.ptrY = static_cast<float>(pos.y());
    ui.upX = ui.ptrX;
    ui.upY = ui.ptrY;
    ui.releasedNow = true;
}

void GameWidget::wheelEvent(QWheelEvent* e) {
    ui.wheelDeltaY += static_cast<float>(e->angleDelta().y()) * 0.4f;
    e->accept();
}

bool GameWidget::event(QEvent* e) {
    if (e->type() == QEvent::TouchBegin || e->type() == QEvent::TouchUpdate ||
        e->type() == QEvent::TouchEnd || e->type() == QEvent::TouchCancel) {
        auto* te = static_cast<QTouchEvent*>(e);
        const auto& pts = te->points();
        if (!pts.isEmpty()) {
            const auto& p0 = pts.first();
            const float x = static_cast<float>(p0.position().x());
            const float y = static_cast<float>(p0.position().y());
            if (e->type() == QEvent::TouchBegin) {
                ui.ptrDown = true;
                ui.ptrX = x; ui.ptrY = y;
                ui.downX = x; ui.downY = y;
                ui.pressedNow = true;
            } else if (e->type() == QEvent::TouchUpdate) {
                ui.ptrX = x; ui.ptrY = y;
                for (int i = 1; i < pts.size(); ++i) {
                    if (pts[i].state() == QEventPoint::Pressed) ++extraFlaps;
                }
            } else {
                ui.ptrDown = false;
                ui.ptrX = x; ui.ptrY = y;
                ui.upX = x; ui.upY = y;
                ui.releasedNow = true;
            }
        }
        e->accept();
        return true;
    }
    return QWidget::event(e);
}

void GameWidget::keyPressEvent(QKeyEvent* e) {
    const int key = e->key();
    if (key == Qt::Key_F11) {
        if (isFullScreen()) showNormal();
        else showFullScreen();
        return;
    }
    if (key == Qt::Key_Escape || key == Qt::Key_Back) {
        backReq = true;
        return;
    }

    if (scr == Scr::Profile && !hasModal) {
        if (key == Qt::Key_Backspace) {
            if (!sv.playerName.isEmpty()) sv.playerName.chop(1);
            return;
        }
        if (key == Qt::Key_Return || key == Qt::Key_Enter) {
            commitProfile();
            go(Scr::Menu);
            return;
        }
        const QString txt = e->text().toUpper();
        if (!txt.isEmpty()) {
            const QChar ch = txt[0];
            if (ch == QLatin1Char(' ') || ch.isLetterOrNumber()) {
                typeKey(ch);
                return;
            }
        }
    }

    if (scr == Scr::LanLobby && !lanNetwork.isHost && !lanNetwork.isConnected && lanTab == 1 && !hasModal) {
        if (key == Qt::Key_Backspace && !joinCode.isEmpty()) {
            joinCode.chop(1);
            codeAutoTried = false;
            return;
        }
        const QString txt = e->text().toUpper();
        if (!txt.isEmpty() && joinCode.size() < 4) {
            const QString alpha = QString::fromLatin1(LanNetwork::codeAlphabet());
            if (alpha.contains(txt[0])) {
                joinCode.append(txt[0]);
                if (joinCode.size() == 4 && !codeAutoTried) {
                    codeAutoTried = true;
                    joinByCode(joinCode);
                }
                return;
            }
        }
    }

    if (isLanMatch && (scr == Scr::Play || scr == Scr::Countdown) && !hasModal) {
        if (key >= Qt::Key_1 && key <= Qt::Key_5) {
            sendEmote(key - Qt::Key_1);
            return;
        }
    }

    if (key == Qt::Key_Space || key == Qt::Key_Up || key == Qt::Key_W) {
        if (!hasModal) {
            if (scr == Scr::Ready) {
                go(Scr::Play);
                flap();
            } else if (scr == Scr::Play) {
                ++extraFlaps;
            } else if (scr == Scr::Pause) {
                startCountdown();
            }
        }
        return;
    }

    if (key == Qt::Key_P && !isLanMatch && !hasModal) {
        if (scr == Scr::Play) pauseGame();
        else if (scr == Scr::Pause) startCountdown();
        return;
    }

    QWidget::keyPressEvent(e);
}

// ============================================================================== Persistence

void GameWidget::loadSave() {
    sv.coins = prefs.value(QStringLiteral("coins"), 60).toInt();
    sv.flaps = prefs.value(QStringLiteral("flaps"), 0).toLongLong();
    sv.crashes = prefs.value(QStringLiteral("crashes"), 0).toInt();
    sv.games = prefs.value(QStringLiteral("games"), 0).toInt();
    sv.pipes = prefs.value(QStringLiteral("pipes"), 0).toLongLong();
    sv.coinsCollected = prefs.value(QStringLiteral("coinsCollected"), 0).toInt();
    sv.best = prefs.value(QStringLiteral("best"), 0).toInt();
    sv.hardBest = prefs.value(QStringLiteral("hardBest"), 0).toInt();
    sv.bought = prefs.value(QStringLiteral("bought"), 0).toInt();
    for (int i = 0; i < 3; ++i) sv.stageBest[i] = prefs.value(QStringLiteral("stageBest%1").arg(i), 0).toInt();

    sv.bird = std::clamp(prefs.value(QStringLiteral("bird"), 0).toInt(), 0, Sprites::birdCount() - 1);
    sv.hat = std::clamp(prefs.value(QStringLiteral("hat"), 0).toInt(), 0, Sprites::hatCount() - 1);
    sv.trail = std::clamp(prefs.value(QStringLiteral("trail"), 0).toInt(), 0, Sprites::trailCount() - 1);
    sv.stage = std::clamp(prefs.value(QStringLiteral("stage"), 0).toInt(), 0, 2);
    sv.diff = std::clamp(prefs.value(QStringLiteral("diff"), 1).toInt(), 0, 2);

    sv.sfxOn = prefs.value(QStringLiteral("sound"), true).toBool();
    sv.musicOn = prefs.value(QStringLiteral("music"), true).toBool();
    sv.sfxVol = prefs.value(QStringLiteral("sfxVol"), 1.0f).toFloat();
    sv.musicVol = prefs.value(QStringLiteral("musicVol"), 0.7f).toFloat();
    sv.haptics = prefs.value(QStringLiteral("haptics"), true).toBool();
    sv.shake = prefs.value(QStringLiteral("shake"), true).toBool();
    sv.fps = prefs.value(QStringLiteral("fps"), false).toBool();
    sv.crt = std::clamp(prefs.value(QStringLiteral("crtLevel_v2"), 0).toInt(), 0, 2);
    sv.grid = prefs.value(QStringLiteral("gridOn"), false).toBool();
    sv.specAlpha = std::clamp(prefs.value(QStringLiteral("specAlpha"), 0.22f).toFloat(), 0.05f, 0.6f);
    sv.gems = std::max(0, prefs.value(QStringLiteral("gems"), 5).toInt());
    sv.leftHand = prefs.value(QStringLiteral("leftHand"), false).toBool();
    sv.showEmotes = prefs.value(QStringLiteral("showEmotes"), true).toBool();
    sv.autoRevive = prefs.value(QStringLiteral("autoRevive"), false).toBool();
    sv.flashFx = prefs.value(QStringLiteral("flashFx"), true).toBool();
    sv.wxFx = std::clamp(prefs.value(QStringLiteral("wxFx"), 2).toInt(), 0, 2);
    sv.wxSound = prefs.value(QStringLiteral("wxSound"), true).toBool();

    sv.ownedHats = prefs.value(QStringLiteral("ownedHats"), 1u).toUInt() | 1u;
    sv.ownedTrails = prefs.value(QStringLiteral("ownedTrails"), 1u).toUInt() | 1u;
    sv.ownedBirds = prefs.value(QStringLiteral("ownedBirds"), 1u).toUInt() | 1u | (1u << sv.bird);
    sv.stagesPlayed = prefs.value(QStringLiteral("stagesPlayed"), 0u).toUInt();
    sv.trophyMask = prefs.value(QStringLiteral("trophyMask"), 0u).toUInt();

    static const char* const defN[10] = {"BOB", "ANM", "FLY", "QTE", "NEW", "ACE", "ZIP", "TOM", "SUE", "JAX"};
    static constexpr int defS[10] = {30, 25, 20, 15, 12, 9, 7, 5, 3, 2};
    for (int i = 0; i < 10; ++i) {
        sv.names[i] = prefs.value(QStringLiteral("name%1").arg(i), QString::fromLatin1(defN[i])).toString();
        sv.scores[i] = prefs.value(QStringLiteral("score%1").arg(i), defS[i]).toInt();
    }
    sv.lastName = prefs.value(QStringLiteral("lastName"), QStringLiteral("AAA")).toString();
    sv.playerName = prefs.value(QStringLiteral("playerName"), QString()).toString().trimmed().left(10);
    if (sv.playerName.isEmpty()) sv.playerName = genName();
    sv.playerTag = prefs.value(QStringLiteral("playerTag"), 0).toInt();
    if (sv.playerTag < 1000) sv.playerTag = rndInt(1000, 9999);
    for (int i = 0; i < 10; ++i) {
        sv.lvlStars[i] = std::clamp(prefs.value(QStringLiteral("lvlStars%1").arg(i), 0).toInt(), 0, 3);
    }
    sv.lastGiftDay = prefs.value(QStringLiteral("lastGiftDay"), 0LL).toLongLong();
    sv.giftStreak = prefs.value(QStringLiteral("giftStreak"), 0).toInt();

    if (((sv.ownedHats >> sv.hat) & 1u) == 0u) sv.hat = 0;
    if (((sv.ownedTrails >> sv.trail) & 1u) == 0u) sv.trail = 0;

    cfg.load(prefs);
    if (!prefs.value(QStringLiteral("cfgV2"), false).toBool()) {
        if (cfg.presetIndex == 0) {
            cfg.pipeGap = 88.0f;
            cfg.pipeSpeed = 120.0f;
            cfg.pipeSpacing = 160.0f;
        }
        cfg.save(prefs);
        prefs.setValue(QStringLiteral("cfgV2"), true);
    }
}

void GameWidget::saveAll() {
    prefs.setValue(QStringLiteral("coins"), sv.coins);
    prefs.setValue(QStringLiteral("flaps"), sv.flaps);
    prefs.setValue(QStringLiteral("crashes"), sv.crashes);
    prefs.setValue(QStringLiteral("games"), sv.games);
    prefs.setValue(QStringLiteral("pipes"), sv.pipes);
    prefs.setValue(QStringLiteral("coinsCollected"), sv.coinsCollected);
    prefs.setValue(QStringLiteral("best"), sv.best);
    prefs.setValue(QStringLiteral("hardBest"), sv.hardBest);
    prefs.setValue(QStringLiteral("bought"), sv.bought);
    for (int i = 0; i < 3; ++i) prefs.setValue(QStringLiteral("stageBest%1").arg(i), sv.stageBest[i]);
    prefs.setValue(QStringLiteral("bird"), sv.bird);
    prefs.setValue(QStringLiteral("hat"), sv.hat);
    prefs.setValue(QStringLiteral("trail"), sv.trail);
    prefs.setValue(QStringLiteral("stage"), sv.stage);
    prefs.setValue(QStringLiteral("diff"), sv.diff);
    prefs.setValue(QStringLiteral("sound"), sv.sfxOn);
    prefs.setValue(QStringLiteral("music"), sv.musicOn);
    prefs.setValue(QStringLiteral("sfxVol"), sv.sfxVol);
    prefs.setValue(QStringLiteral("musicVol"), sv.musicVol);
    prefs.setValue(QStringLiteral("haptics"), sv.haptics);
    prefs.setValue(QStringLiteral("shake"), sv.shake);
    prefs.setValue(QStringLiteral("fps"), sv.fps);
    prefs.setValue(QStringLiteral("crtLevel_v2"), sv.crt);
    prefs.setValue(QStringLiteral("crtLevel"), sv.crt);
    prefs.setValue(QStringLiteral("gridOn"), sv.grid);
    prefs.setValue(QStringLiteral("specAlpha"), sv.specAlpha);
    prefs.setValue(QStringLiteral("gems"), sv.gems);
    prefs.setValue(QStringLiteral("leftHand"), sv.leftHand);
    prefs.setValue(QStringLiteral("showEmotes"), sv.showEmotes);
    prefs.setValue(QStringLiteral("autoRevive"), sv.autoRevive);
    prefs.setValue(QStringLiteral("flashFx"), sv.flashFx);
    prefs.setValue(QStringLiteral("wxFx"), sv.wxFx);
    prefs.setValue(QStringLiteral("wxSound"), sv.wxSound);
    prefs.setValue(QStringLiteral("ownedBirds"), sv.ownedBirds);
    prefs.setValue(QStringLiteral("ownedHats"), sv.ownedHats);
    prefs.setValue(QStringLiteral("ownedTrails"), sv.ownedTrails);
    prefs.setValue(QStringLiteral("stagesPlayed"), sv.stagesPlayed);
    prefs.setValue(QStringLiteral("trophyMask"), sv.trophyMask);
    for (int i = 0; i < 10; ++i) {
        prefs.setValue(QStringLiteral("name%1").arg(i), sv.names[i]);
        prefs.setValue(QStringLiteral("score%1").arg(i), sv.scores[i]);
    }
    prefs.setValue(QStringLiteral("lastName"), sv.lastName);
    prefs.setValue(QStringLiteral("playerName"), sv.playerName);
    prefs.setValue(QStringLiteral("playerTag"), sv.playerTag);
    for (int i = 0; i < 10; ++i) prefs.setValue(QStringLiteral("lvlStars%1").arg(i), sv.lvlStars[i]);
    prefs.setValue(QStringLiteral("lastGiftDay"), sv.lastGiftDay);
    prefs.setValue(QStringLiteral("giftStreak"), sv.giftStreak);
    cfg.save(prefs);
    prefs.sync();
}

void GameWidget::resetSave() {
    prefs.clear();
    cfg.applyPreset(0);
    loadSave();
    applyAudio();
}

void GameWidget::applyAudio() {
    audio.setSfxOn(sv.sfxOn);
    audio.setSfxVol(sv.sfxVol);
    audio.setMusicOn(sv.musicOn);
    audio.setMusicVol(sv.musicVol);
}

void GameWidget::haptic(int) {
    // Desktop Qt has no vibrator hardware; setting is preserved for Android/UI parity.
}

// ============================================================================== Helpers

int GameWidget::rndInt(int a, int b) {
    rngState = rngState * 1664525u + 1013904223u;
    const quint32 u = (rngState >> 8) & 0x7FFFFFu;
    return a + static_cast<int>(u % static_cast<quint32>(b - a + 1));
}

float GameWidget::rndF(float a, float b) {
    return a + (static_cast<float>(rndInt(0, 10000)) / 10000.0f) * (b - a);
}

quint32 GameWidget::withAlpha(quint32 c, float a) {
    const int base = static_cast<int>((c >> 24) & 0xFFu);
    const int al = static_cast<int>(base * std::clamp(a, 0.0f, 1.0f));
    return (c & 0x00FFFFFFu) | (static_cast<quint32>(al) << 24);
}

QColor GameWidget::argbCol(quint32 c) {
    return QColor((c >> 16) & 0xFF, (c >> 8) & 0xFF, c & 0xFF, (c >> 24) & 0xFF);
}

void GameWidget::toast(const QString& msg, const QString& sub, int kind) {
    toasts.push_back({msg, sub, kind});
}

void GameWidget::updateToast(float dt) {
    if (!hasToast && !toasts.empty()) {
        toastCur = toasts.front();
        toasts.pop_front();
        hasToast = true;
        toastT = 0.0f;
    }
    if (hasToast) {
        toastT += dt;
        if (toastT > 2.6f) hasToast = false;
    }
}

void GameWidget::go(Scr s) {
    prevScr = scr;
    scr = s;
    screenT = 0.0f;
    uiParts.clear();
    switch (s) {
        case Scr::Shop:
            shopScroll.jump(0.0f);
            shopTab = 0;
            pvSel[0] = sv.bird;
            pvSel[1] = sv.hat;
            pvSel[2] = sv.trail;
            break;
        case Scr::Stages:   jumpStage = true; break;
        case Scr::HowTo:    jumpHow = true; howPage = 0; break;
        case Scr::Stats:    statsScroll.jump(0.0f); break;
        case Scr::Menu:     worldStage = sv.stage; break;
        case Scr::Levels:   jumpLevels = true; break;
        case Scr::LanLobby: lobbyEnter(); break;
        case Scr::Scores:   scoresScroll.jump(0.0f); break;
        case Scr::Options:  optScroll.jump(0.0f); optSeed = true; break;
        case Scr::Credits:  creditsScroll.jump(0.0f); break;
        default: break;
    }
}

void GameWidget::goBack() {
    if (scr == Scr::HowTo || scr == Scr::Credits) {
        go(prevScr == Scr::Options ? Scr::Options : Scr::Menu);
    } else if (scr == Scr::LanLobby) {
        leaveLanFully();
        go(Scr::Menu);
    } else if (scr == Scr::Profile) {
        commitProfile();
        go(Scr::Menu);
    } else {
        go(Scr::Menu);
    }
}

void GameWidget::handleBack() {
    if (hasModal) {
        runModalBtn(0);
        return;
    }
    switch (scr) {
        case Scr::Loading:
        case Scr::Dying:
            break;
        case Scr::Countdown:
            if (isLanMatch) showLeaveMatchModal();
            break;
        case Scr::LevelEnd:
            go(Scr::Levels);
            break;
        case Scr::Menu:
            if (backExitArmed > 0.0f) close();
            else { backExitArmed = 2.0f; toast(QStringLiteral("PRESS ESC/BACK AGAIN TO EXIT")); }
            break;
        case Scr::LanLobby:
            leaveLanFully();
            go(Scr::Menu);
            break;
        case Scr::Ready:
            go(playMode == 1 ? Scr::Levels : Scr::Menu);
            break;
        case Scr::Play:
            if (isLanMatch) showLeaveMatchModal();
            else pauseGame();
            break;
        case Scr::Pause:
            startCountdown();
            break;
        case Scr::NameEntry:
            commitName();
            break;
        case Scr::Profile:
            commitProfile();
            go(Scr::Menu);
            break;
        case Scr::GameOver:
            if (isLanMatch) {
                isLanMatch = false;
                go(Scr::LanLobby);
            } else {
                go(Scr::Menu);
            }
            break;
        default:
            goBack();
            break;
    }
}

void GameWidget::showModal(const QString& title, const QStringList& lines,
                           std::function<void(QPainter&, float, float, float)> art,
                           const QList<MBtn>& btns, quint32 tint) {
    modal.title = title;
    modal.lines = lines;
    modal.art = std::move(art);
    modal.btns = btns;
    modal.tint = tint;
    hasModal = true;
    modalT = 0.0f;
}

void GameWidget::runModalBtn(int idx) {
    if (!hasModal || idx < 0 || idx >= modal.btns.size()) return;
    auto act = modal.btns[idx].action;
    hasModal = false;
    if (act) act();
}

void GameWidget::burst(QVector<Particle>& pool, int& nextIdx, float x, float y, int n,
                       quint32 col, float speed, float size, float grav) {
    PartPool& pp = (&pool == &worldParts.ps) ? worldParts : uiParts;
    Q_UNUSED(nextIdx);
    for (int i = 0; i < n; ++i) {
        const float a = (static_cast<float>(i) / n) * kTwoPi;
        const float sp = speed * rndF(0.4f, 1.0f);
        pp.spawn(x, y, std::cos(a) * sp, std::sin(a) * sp, rndF(0.35f, 0.6f), col, size, 0, grav);
    }
}

void GameWidget::spawnTrail(PartPool& pool, int trail, float x, float y, float u, float vxBack) {
    switch (trail) {
        case 1: {
            const int r = rndInt(0, 2);
            const quint32 col = (r == 0) ? 0xFFFFFFFFu : (r == 1 ? 0xFFFFF080u : 0xFFF8D030u);
            pool.spawn(x + rndF(-4.0f, 2.0f) * u, y + rndF(-6.0f, 6.0f) * u,
                       vxBack * 0.4f + rndF(-20.0f, 0.0f) * u, rndF(-22.0f, 22.0f) * u,
                       0.55f, col, rndF(2.0f, 3.5f) * u);
            break;
        }
        case 2:
            for (int i = 0; i < 2; ++i) {
                const int r = rndInt(0, 2);
                const quint32 col = (r == 0) ? 0xFFFF4020u : (r == 1 ? 0xFFFF9020u : 0xFFFFE050u);
                pool.spawn(x + rndF(-3.0f, 3.0f) * u, y + rndF(-3.0f, 4.0f) * u,
                           vxBack * 0.5f - 18.0f * u, rndF(-28.0f, -6.0f) * u,
                           0.5f, col, rndF(3.0f, 5.5f) * u);
            }
            break;
        case 3:
            for (int i = 0; i < 6; ++i) {
                pool.spawn(x, y + (i - 2.5f) * 3.4f * u, vxBack, 0.0f, 0.5f, kRainbow[i], 4.4f * u);
            }
            break;
        case 4:
            pool.spawn(x, y + rndF(-4.0f, 6.0f) * u, vxBack * 0.5f - 10.0f * u,
                       rndF(-38.0f, -16.0f) * u, 0.9f, 0xCC8AE8FFu, rndF(2.5f, 5.0f) * u, 1);
            break;
        case 5:
            pool.spawn(x, y, vxBack * 0.5f - 8.0f * u, rndF(-34.0f, -14.0f) * u,
                       0.9f, 0xFFF84878u, 0.75f * u, 2);
            break;
        default: break;
    }
}

void GameWidget::updateTrailWorld(float dt, float speed) {
    if (sv.trail == 0) return;
    trailT -= dt;
    if (trailT <= 0.0f) {
        trailT = 0.035f;
        spawnTrail(worldParts, sv.trail, birdX - 14.0f, birdY + 2.0f, 1.0f, -speed);
    }
}

void GameWidget::updateUiTrail(int trail, float x, float y, float u, float vxBack) {
    if (trail == 0) return;
    uiTrailT -= lastDt;
    if (uiTrailT <= 0.0f) {
        uiTrailT = 0.035f;
        spawnTrail(uiParts, trail, x, y, u, vxBack);
    }
}

void GameWidget::spawnFloatingEmoji(int kind) {
    const QRectF& r = content;
    const int count = rndInt(1, 2);
    for (int n = 0; n < count; ++n) {
        FloatingEmoji fe;
        fe.kind = kind;
        fe.x = sv.leftHand ? static_cast<float>(r.left()) + dp(rndF(16.0f, 46.0f))
                           : static_cast<float>(r.right()) - dp(rndF(16.0f, 46.0f));
        fe.y = static_cast<float>(r.bottom()) - dp(rndF(6.0f, 26.0f));
        fe.life = rndF(2.6f, 3.4f);
        fe.maxLife = fe.life;
        fe.size = dp(rndF(18.0f, 26.0f));
        fe.vy = -dp(rndF(90.0f, 135.0f));
        fe.vx = (sv.leftHand ? 1.0f : -1.0f) * dp(rndF(3.0f, 12.0f));
        fe.wobbleFreq = rndF(2.5f, 4.5f);
        fe.wobbleAmp = dp(rndF(8.0f, 16.0f));
        fe.birthT = t;
        floatingEmojis.append(fe);
    }
    while (floatingEmojis.size() > 24 && floatingEmojis.size() > 30) {
        floatingEmojis.removeFirst();
    }
}

void GameWidget::drawFloatingEmojis(QPainter& p) {
    if (floatingEmojis.isEmpty()) return;
    for (const FloatingEmoji& fe : floatingEmojis) {
        const float elapsed = fe.maxLife - fe.life;
        const float scale = std::clamp(elapsed / 0.22f, 0.0f, 1.0f);
        const float alpha = std::clamp(fe.life / 1.1f, 0.0f, 1.0f);
        const float wobble = std::sin((t - fe.birthT) * fe.wobbleFreq) * fe.wobbleAmp;
        drawEmoji(p, fe.kind, fe.x + wobble, fe.y, fe.size * scale, alpha);
    }
}

// ============================================================================== Gameplay

float GameWidget::hitHalfFor(int skin) const {
    return (7.0f + Sprites::skin(skin).size * 0.7f) * pc.birdSizeScale;
}

float GameWidget::pipeSpeed() const {
    const auto& sk = Sprites::skin(sv.bird);
    return (pc.pipeSpeed + (sk.speed - 7) * 2.0f + std::min(score, 50) * (playMode == 1 ? 0.25f : 0.45f)) * weather.speedMul();
}

void GameWidget::buildPlayConfig(int kind) {
    pc = cfg;
    if (kind == 0) {
        diffAdjust(sv.diff);
        runMove = 0.0f; runGoal = 0;
        coinChance = (sv.diff == 2) ? 80 : 65;
    } else if (kind == 1) {
        const auto& d = Levels::def(curLevel);
        pc.applyPreset(0);
        pc.pipeGap = d.gap;
        pc.pipeSpeed = d.speed;
        pc.pipeSpacing = d.spacing;
        runMove = d.move;
        runGoal = d.goal;
        coinChance = d.coin;
    } else {
        diffAdjust(cfg.mpDiff);
        runMove = 0.0f; runGoal = 0; coinChance = 65;
    }
}

void GameWidget::diffAdjust(int d) {
    const int i = std::clamp(d, 0, 2);
    pc.pipeGap = std::max(62.0f, pc.pipeGap + (kDiffGap[i] - 88.0f));
    pc.pipeSpeed = std::max(70.0f, pc.pipeSpeed + (kDiffSpeed[i] - 120.0f));
    pc.pipeSpacing = std::max(120.0f, pc.pipeSpacing + (kDiffSpacing[i] - 160.0f));
}

void GameWidget::startLevel(int i) {
    curLevel = std::clamp(i, 0, Levels::COUNT - 1);
    playMode = 1;
    startRun();
}

void GameWidget::startRun() {
    isLanMatch = false;
    buildPlayConfig(playMode == 1 ? 1 : 0);
    worldStage = (playMode == 1) ? Levels::def(curLevel).stage : sv.stage;
    birds.clear();
    BirdPlayer p1;
    p1.id = 0; p1.skin = sv.bird; p1.hat = sv.hat; p1.trail = sv.trail;
    p1.x = birdX; p1.y = 118.0f; p1.lives = 1; p1.alive = true; p1.name = QStringLiteral("P1");
    birds.append(p1);

    pipes.clear(); coinsL.clear(); orbs.clear(); worldParts.clear();
    score = 0; runCoins = 0; prevBest = sv.best; newBest = false; bestBannerT = 0.0f;
    birdY = 118.0f; birdVy = 0.0f; birdAngle = 0.0f; landed = false; landT = 0.0f;
    shake = 0.0f; flash = 0.0f; highlightRank = -1; lastGapY = 130.0f;
    shieldOn = false; slowT = 0.0f; magnetT = 0.0f; invulnT = 0.0f;
    combo = 0; popT = 0.0f; playT = 0.0f;
    resetWeather();
    nextPipeId = 1; nextCoinId = 1;
    lvlCoinSpawn = 0; lvlCoinTaken = 0; levelWon = false; lvlStarsGot = 0; lvlReward = 0;
    sv.stagesPlayed |= (1u << worldStage);
    spawnPipe(worldW + 110.0f);
    go(Scr::Ready);
    checkTrophies();
    saveAll();
}

void GameWidget::spawnPipe(float x) {
    const float gap = pc.pipeGap;
    const float lo = gap * 0.5f + 34.0f + runMove;
    const float hi = std::max(lo + 1.0f, Stages::GROUND_Y - 34.0f - gap * 0.5f - runMove);
    const float gy = pipes.isEmpty()
        ? std::clamp(rndF(110.0f, 150.0f), lo, hi)
        : std::clamp(lastGapY + rndF(-48.0f, 48.0f), lo, hi);
    lastGapY = gy;

    Pipe pp;
    pp.x = x; pp.gapY = gy; pp.id = nextPipeId++; pp.baseY = gy;
    pp.phase = rndF(0.0f, 6.2f); pp.fake = fakeRoll();
    pipes.append(pp);

    if (rndInt(0, 99) < coinChance) {
        CoinItem cn;
        cn.x = x + Stages::PIPE_W * 0.5f;
        cn.y = gy;
        cn.id = nextCoinId++;
        coinsL.append(cn);
        if (playMode == 1 && runGoal > 0 && pp.id <= runGoal) ++lvlCoinSpawn;
    }
    if (!isLanMatch && pipes.size() >= 3 && rndInt(0, 99) < 15) {
        orbs.append({x - pc.pipeSpacing * 0.5f + Stages::PIPE_W * 0.5f, rndF(80.0f, 150.0f), rndInt(0, 2)});
    }
}

void GameWidget::flap() {
    const auto& sk = Sprites::skin(sv.bird);
    birdVy = -(pc.flapStrength + (sk.flight - 7) * 4.5f);
    wingBoost = 22.0f;
    for (int i = 0; i < 3; ++i) {
        worldParts.spawn(birdX - 8.0f, birdY + 4.0f, rndF(-40.0f, 10.0f), rndF(-30.0f, 20.0f), 0.35f, 0xFFFFFFFFu, 2.4f);
    }
    sv.flaps++;
    audio.play(AudioEngine::Flap);
    haptic(5);
    if (sv.flaps == 1) checkTrophies();
}

void GameWidget::stepPlay(float h) {
    const float grav = pc.gravity * weather.gravMul();
    const float maxFall = pc.maxFallSpeed;
    const float sp = pipeSpeed() * (slowT > 0.0f ? 0.6f : 1.0f);
    scroll += sp * h;
    playT += h;
    if (invulnT > 0.0f) invulnT -= h;
    if (slowT > 0.0f) slowT -= h;
    if (magnetT > 0.0f) magnetT -= h;

    for (Pipe& p : pipes) p.x -= sp * h;
    for (CoinItem& cn : coinsL) cn.x -= sp * h;
    for (Orb& o : orbs) o.x -= sp * h;
    if (runMove > 0.0f) {
        for (Pipe& p : pipes) p.gapY = p.baseY + std::sin(playT * 1.7f + p.phase) * runMove;
    }
    const float spacing = pc.pipeSpacing;
    if (pipes.isEmpty() || pipes.last().x <= worldW + 40.0f - spacing) spawnPipe(worldW + 40.0f);
    while (!pipes.isEmpty() && pipes.first().x < -Stages::PIPE_W - 6.0f) pipes.removeFirst();
    while (!coinsL.isEmpty() && coinsL.first().x < -20.0f) coinsL.removeFirst();
    while (!orbs.isEmpty() && orbs.first().x < -20.0f) orbs.removeFirst();

    const float hb = hitHalf();
    const float hx = hb + 2.0f;
    const float gap = pc.pipeGap;

    birdVy = std::min(maxFall, birdVy + grav * h);
    birdY += birdVy * h;
    birdAngle = std::clamp(birdVy * 0.16f, -28.0f, 70.0f);
    bool hit = false;
    if (birdY - hb < 0.0f) { birdY = hb; if (birdVy < 0.0f) birdVy = 0.0f; }
    if (birdY + hb >= Stages::GROUND_Y) { birdY = Stages::GROUND_Y - hb; hit = true; }

    for (Pipe& pp : pipes) {
        if (!pp.scored && pp.x + Stages::PIPE_W * 0.5f < birdX) {
            pp.scored = true;
            ++score;
            ++sv.pipes;
            scorePop = 1.0f;
            if (playMode == 0) {
                if (score > sv.best) sv.best = score;
                if (score > sv.stageBest[sv.stage]) sv.stageBest[sv.stage] = score;
                if (sv.diff == 2 && score > sv.hardBest) sv.hardBest = score;
                if (prevBest >= 3 && score == prevBest + 1) { bestBannerT = 1.8f; newBest = true; haptic(25); }
            }
            audio.play(AudioEngine::Score);
            if (std::abs(birdY - pp.gapY) < gap * 0.16f) {
                ++combo;
                const int bonus = (combo >= 3) ? 2 : 1;
                sv.coins += bonus; sv.coinsCollected += bonus; runCoins += bonus;
                popText = (combo >= 2) ? QStringLiteral("PERFECT x%1").arg(combo) : QStringLiteral("PERFECT!");
                popT = 1.1f;
                for (int i = 0; i < 6; ++i) {
                    worldParts.spawn(birdX, birdY, rndF(-60.0f, 60.0f), rndF(-60.0f, 30.0f), 0.5f, 0xFFFFF080u, 2.6f, 0, 120.0f);
                }
            } else {
                combo = 0;
                if (std::abs(birdY - pp.gapY) > gap * 0.5f - hb - 3.0f) {
                    ++sv.coins; ++sv.coinsCollected; ++runCoins;
                    popText = QStringLiteral("CLOSE CALL +1");
                    popT = 1.1f;
                }
            }
            if (score == 10 || score == 15 || score == 100) checkTrophies();
            if (runGoal > 0 && score >= runGoal) { levelComplete(); return; }
        }
        if (birdX + hx > pp.x + 2.0f && birdX - hx < pp.x + Stages::PIPE_W - 2.0f && pipeSolid(pp, birdX)) {
            if (birdY - hb < pp.gapY - gap * 0.5f || birdY + hb > pp.gapY + gap * 0.5f) hit = true;
        }
    }

    for (CoinItem& cn : coinsL) {
        if (cn.taken) continue;
        if (magnetT > 0.0f) {
            const float dx = birdX - cn.x, dy = birdY - cn.y;
            const float d = std::sqrt(dx * dx + dy * dy);
            if (d < 95.0f && d > 1.0f) {
                cn.x += dx / d * 230.0f * h;
                cn.y += dy / d * 230.0f * h;
            }
        }
        if (std::abs(cn.x - birdX) < hx + 6.5f && std::abs(cn.y - birdY) < hb + 7.0f) {
            cn.taken = true;
            const int v = (playMode == 1) ? 1 : kDiffCoin[sv.diff];
            sv.coins += v; sv.coinsCollected += v; runCoins += v;
            ++lvlCoinTaken;
            audio.play(AudioEngine::Coin);
            haptic(10);
            burst(worldParts.ps, worldParts.next, cn.x, cn.y, 9, 0xFFFFE050u, 80.0f, 2.6f, 120.0f);
            if (sv.coinsCollected >= 100) checkTrophies();
        }
    }

    for (int oi = 0; oi < orbs.size();) {
        const Orb& o = orbs[oi];
        if (std::abs(o.x - birdX) < hx + 9.0f && std::abs(o.y - birdY) < hb + 9.0f) {
            if (o.kind == 0) { shieldOn = true; toast(QStringLiteral("SHIELD!"), QStringLiteral("SURVIVES ONE HIT"), 1); }
            else if (o.kind == 1) { slowT = 5.0f; toast(QStringLiteral("SLOW-MO!"), QStringLiteral("PIPES SLOW DOWN FOR 5s"), 1); }
            else { magnetT = 7.0f; toast(QStringLiteral("MAGNET!"), QStringLiteral("COINS FLY TO YOU FOR 7s"), 1); }
            audio.play(AudioEngine::Confirm);
            haptic(15);
            burst(worldParts.ps, worldParts.next, o.x, o.y, 12, 0xFFFFFFFFu, 110.0f, 2.6f, 80.0f);
            orbs.removeAt(oi);
        } else {
            ++oi;
        }
    }

    if (hit) {
        if (invulnT > 0.0f) {
            if (birdY + hb >= Stages::GROUND_Y - 0.01f) { birdY = Stages::GROUND_Y - hb - 1.0f; birdVy = -150.0f; }
        } else if (shieldOn) {
            shieldOn = false;
            invulnT = 1.0f;
            birdVy = -170.0f;
            if (birdY + hb >= Stages::GROUND_Y - 0.5f) birdY = Stages::GROUND_Y - hb - 1.0f;
            burst(worldParts.ps, worldParts.next, birdX, birdY, 16, 0xFF60E0FFu, 150.0f);
            audio.play(AudioEngine::Hit);
            haptic(25);
            shake = 0.25f; flash = 0.25f;
            toast(QStringLiteral("SHIELD BROKEN!"), QString(), 2);
        } else {
            crash();
        }
    }
}

void GameWidget::levelComplete() {
    levelWon = true;
    const float frac = (lvlCoinSpawn > 0) ? (static_cast<float>(lvlCoinTaken) / lvlCoinSpawn) : 1.0f;
    lvlStarsGot = (frac >= 0.85f) ? 3 : (frac >= 0.5f ? 2 : 1);
    const int prev = sv.lvlStars[curLevel];
    lvlReward = (prev == 0 ? 20 + 10 * curLevel : 5) + (lvlStarsGot > prev ? 5 * (lvlStarsGot - prev) : 0);
    if (lvlStarsGot > prev) sv.lvlStars[curLevel] = lvlStarsGot;
    sv.coins += lvlReward;
    if (lvlStarsGot == 3 && prev < 3) { ++sv.gems; toast(QStringLiteral("3 STARS!"), QStringLiteral("+1 GEM"), 1); }
    ++sv.games;
    audio.play(AudioEngine::Trophy);
    haptic(60);
    flash = 0.5f;
    burst(worldParts.ps, worldParts.next, birdX, birdY, 24, 0xFFFFE050u, 180.0f);
    burst(worldParts.ps, worldParts.next, birdX, birdY, 24, 0xFF60E0FFu, 140.0f);
    burst(worldParts.ps, worldParts.next, birdX, birdY, 24, 0xFFFF70B0u, 110.0f);
    checkTrophies();
    saveAll();
    go(Scr::LevelEnd);
}

void GameWidget::crash() {
    audio.play(AudioEngine::Hit);
    haptic(45);
    shake = 0.55f; flash = 0.8f;
    ++sv.crashes; ++sv.games;
    if (playMode == 0) {
        if (score > sv.best) sv.best = score;
        if (score >= prevBest + 1 && prevBest >= 0 && score > 0) newBest = true;
    }
    burst(worldParts.ps, worldParts.next, birdX, birdY, 18, 0xFFFFF080u, 150.0f);
    birdVy = (birdY + hitHalf() < Stages::GROUND_Y - 2.0f) ? -110.0f : 0.0f;
    go(Scr::Dying);
    checkTrophies();
    saveAll();
}

void GameWidget::stepDying(float h) {
    birdVy = std::min(MAX_FALL * 1.4f, birdVy + GRAVITY * h);
    birdY += birdVy * h;
    birdAngle = std::min(90.0f, birdAngle + 420.0f * h);
    const float hb = hitHalf();
    if (!landed && birdY + hb >= Stages::GROUND_Y) {
        birdY = Stages::GROUND_Y - hb;
        landed = true; landT = 0.0f;
        audio.play(AudioEngine::Die);
        shake = std::max(shake, 0.3f);
        burst(worldParts.ps, worldParts.next, birdX, Stages::GROUND_Y - 2.0f, 10, 0xFFE8D8A0u, 90.0f);
    }
    if (landed) {
        landT += h;
        if (landT > 0.9f) finishRun();
    } else if (screenT > 2.5f) {
        finishRun();
    }
}

void GameWidget::finishRun() {
    if (scr != Scr::Dying) return;
    if (playMode == 1) {
        levelWon = false;
        go(Scr::LevelEnd);
        saveAll();
        return;
    }
    if (score > sv.best) sv.best = score;
    checkTrophies();
    if (score > 0 && score > sv.scores[9]) {
        int r = 0;
        while (r < 10 && score <= sv.scores[r]) ++r;
        for (int i = 9; i > r; --i) {
            sv.names[i] = sv.names[i - 1];
            sv.scores[i] = sv.scores[i - 1];
        }
        sv.names[r] = playerName();
        sv.scores[r] = score;
        highlightRank = r;
        go(Scr::GameOver);
        audio.play(AudioEngine::Trophy);
    } else {
        go(Scr::GameOver);
    }
    saveAll();
}

void GameWidget::checkDailyGift() {
    const qint64 day = QDateTime::currentMSecsSinceEpoch() / 86400000LL;
    if (sv.lastGiftDay == day) return;
    sv.giftStreak = (sv.lastGiftDay == day - 1) ? std::min(sv.giftStreak + 1, 7) : 1;
    sv.lastGiftDay = day;
    const int reward = 10 + 5 * sv.giftStreak;
    sv.coins += reward;
    const int gemR = (sv.giftStreak >= 7) ? 3 : 1;
    sv.gems += gemR;
    saveAll();
    showModal(
        QStringLiteral("DAILY GIFT!"),
        {
            QStringLiteral("DAY %1 STREAK").arg(sv.giftStreak),
            QStringLiteral("+%1 COINS").arg(reward),
            QStringLiteral("+%1 %2").arg(gemR).arg(gemR == 1 ? QStringLiteral("GEM") : QStringLiteral("GEMS")),
            QStringLiteral("COME BACK TOMORROW FOR MORE!")
        },
        [this](QPainter& p, float cx, float cy, float size) {
            Sprites::drawCoin(p, cx, cy, static_cast<int>(t * 8.0f), size / 15.0f, 1.0f);
        },
        {{QStringLiteral("COLLECT"), Styles::GREEN, nullptr}},
        Pal::GOLD
    );
}

int GameWidget::totalStars() const {
    int n = 0;
    for (int i = 0; i < 10; ++i) n += sv.lvlStars[i];
    return n;
}

bool GameWidget::levelUnlocked(int i) const {
    return i <= 0 || sv.lvlStars[i - 1] > 0;
}

void GameWidget::showLevelModal(int i) {
    const auto& d = Levels::def(i);
    const int st = sv.lvlStars[i];
    showModal(
        QStringLiteral("LEVEL %1  %2").arg(i + 1).arg(QString::fromLatin1(d.name)),
        {
            QStringLiteral("GOAL: PASS %1 PIPES").arg(d.goal),
            QStringLiteral("MAP: %1  -  %2").arg(Stages::get(d.stage).name, Levels::rating(i)),
            (d.move > 0.0f) ? QStringLiteral("WOBBLING PIPES!") : QStringLiteral("STEADY PIPES."),
            QStringLiteral("COLLECT COINS FOR EXTRA STARS.")
        },
        [this, st](QPainter& p, float cx, float cy, float size) {
            for (int s = 0; s < 3; ++s) {
                ui.icon(p, Ic::STAR, cx + (s - 1) * size * 0.62f, cy + (s == 1 ? size * 0.08f : 0.0f),
                        size * 0.55f, s < st ? Pal::GOLD : 0xFF3A4688u);
            }
        },
        {
            {QStringLiteral("BACK"), Styles::GRAY, nullptr},
            {QStringLiteral("PLAY"), Styles::GREEN, [this, i]() { startLevel(i); }}
        },
        Levels::ratingColor(i)
    );
}

void GameWidget::commitName() {
    const QString nm = QString::fromLatin1(initials, 3);
    for (int i = 9; i > nameRank; --i) {
        sv.names[i] = sv.names[i - 1];
        sv.scores[i] = sv.scores[i - 1];
    }
    sv.names[nameRank] = nm;
    sv.scores[nameRank] = score;
    sv.lastName = nm;
    highlightRank = nameRank;
    go(Scr::GameOver);
    audio.play(AudioEngine::Confirm);
    saveAll();
}

void GameWidget::pauseGame() {
    if (scr != Scr::Play) return;
    audio.play(AudioEngine::Select);
    go(Scr::Pause);
}

void GameWidget::startCountdown() {
    go(Scr::Countdown);
    cdT = 3.0f;
    cdLast = 4;
}

// ============================================================================== Trophies & Shop

int GameWidget::levelsCleared() const {
    int n = 0;
    for (int i = 0; i < 10; ++i) if (sv.lvlStars[i] > 0) ++n;
    return n;
}

int GameWidget::trophyProgress(int i) const {
    switch (i) {
        case 0: return static_cast<int>(std::min<qint64>(sv.flaps, 1000000LL));
        case 1:
        case 2: return sv.best;
        case 3: return sv.coinsCollected;
        case 4: return popcount(sv.ownedHats & ~1u);
        case 5: return popcount(sv.stagesPlayed & 7u);
        case 6: return sv.hardBest;
        case 7: return sv.bought;
        case 8: return sv.games;
        case 9: return (sv.hat > 0 && sv.trail > 0) ? 1 : 0;
        default: return levelsCleared();
    }
}

bool GameWidget::trophyEarned(int i) const {
    return ((sv.trophyMask >> i) & 1u) == 1u;
}

void GameWidget::checkTrophies() {
    bool any = false;
    for (int i = 0; i < 11; ++i) {
        if (trophyEarned(i)) continue;
        if (trophyProgress(i) >= kTrophies[i].target) {
            sv.trophyMask |= (1u << i);
            sv.coins += kTrophies[i].reward;
            ++sv.gems;
            toast(QString::fromLatin1(kTrophies[i].name),
                  QStringLiteral("TROPHY UNLOCKED  +%1 COINS  +1 GEM").arg(kTrophies[i].reward), 3);
            any = true;
        }
    }
    if (any) {
        audio.play(AudioEngine::Trophy);
        haptic(40);
        saveAll();
    }
}

int GameWidget::medalFor(int sc) const {
    if (sc >= 40) return 0;
    if (sc >= 20) return 1;
    if (sc >= 10) return 2;
    return -1;
}

int GameWidget::itemCount(int tab) const {
    if (tab == 0) return Sprites::birdCount();
    if (tab == 1) return Sprites::hatCount();
    return Sprites::trailCount();
}

QString GameWidget::itemName(int tab, int i) const {
    if (tab == 0) return QString::fromLatin1(Sprites::skin(i).name);
    if (tab == 1) return Sprites::hatName(i);
    return Sprites::trailName(i);
}

int GameWidget::itemPrice(int tab, int i) const {
    if (tab == 0) return Sprites::skin(i).price;
    if (tab == 1) return Sprites::hatPrice(i);
    return Sprites::trailPrice(i);
}

QString GameWidget::itemBlurb(int tab, int i) const {
    if (tab == 0) return QString::fromLatin1(Sprites::skin(i).blurb);
    if (tab == 1) return Sprites::hatBlurb(i);
    return Sprites::trailBlurb(i);
}

bool GameWidget::isOwned(int tab, int i) const {
    if (tab == 0) return ((sv.ownedBirds >> i) & 1u) == 1u;
    if (tab == 1) return i == 0 || ((sv.ownedHats >> i) & 1u) == 1u;
    return i == 0 || ((sv.ownedTrails >> i) & 1u) == 1u;
}

bool GameWidget::isEquipped(int tab, int i) const {
    if (tab == 0) return sv.bird == i;
    if (tab == 1) return sv.hat == i;
    return sv.trail == i;
}

void GameWidget::equip(int tab, int i) {
    if (tab == 0) sv.bird = i;
    else if (tab == 1) sv.hat = i;
    else sv.trail = i;
    audio.play(AudioEngine::Confirm);
    haptic(15);
    toast(QStringLiteral("EQUIPPED"), itemName(tab, i), 1);
    checkTrophies();
    saveAll();
}

void GameWidget::askBuy(int tab, int i) {
    const int price = itemPrice(tab, i);
    const QString name = itemName(tab, i);
    showModal(
        QStringLiteral("BUY %1?").arg(name),
        {
            QStringLiteral("PRICE  %1 COINS").arg(price),
            QStringLiteral("YOU HAVE  %1").arg(sv.coins),
            QStringLiteral("LEFT AFTER  %1").arg(sv.coins - price)
        },
        itemArt(tab, i),
        {
            {QStringLiteral("CANCEL"), Styles::GRAY, nullptr},
            {QStringLiteral("BUY  %1").arg(price), Styles::YELLOW, [this, tab, i]() { doBuy(tab, i); }}
        }
    );
}

void GameWidget::doBuy(int tab, int i) {
    const int price = itemPrice(tab, i);
    if (sv.coins < price) {
        toast(QStringLiteral("NOT ENOUGH COINS"), QString(), 2);
        audio.play(AudioEngine::Denied);
        return;
    }
    sv.coins -= price;
    if (tab == 0) sv.ownedBirds |= (1u << i);
    else if (tab == 1) sv.ownedHats |= (1u << i);
    else sv.ownedTrails |= (1u << i);
    ++sv.bought;
    audio.play(AudioEngine::Buy);
    haptic(30);
    burstPreview = 1.0f;
    saveAll();
    const QString name = itemName(tab, i);
    showModal(
        QStringLiteral("PURCHASED!"),
        {QStringLiteral("%1 IS NOW YOURS").arg(name), QStringLiteral("WEAR IT RIGHT AWAY?")},
        itemArt(tab, i),
        {
            {QStringLiteral("LATER"), Styles::GRAY, nullptr},
            {QStringLiteral("EQUIP NOW"), Styles::GREEN, [this, tab, i]() { equip(tab, i); }}
        },
        Pal::GREEN
    );
    checkTrophies();
}

bool GameWidget::shopHasDeal() const {
    for (int tab = 0; tab < 3; ++tab) {
        for (int i = 0; i < itemCount(tab); ++i) {
            if (!isOwned(tab, i) && itemPrice(tab, i) <= sv.coins) return true;
        }
    }
    return false;
}

std::function<void(QPainter&, float, float, float)> GameWidget::itemArt(int tab, int i) {
    return [this, tab, i](QPainter& p, float cx, float cy, float size) {
        if (tab == 0) {
            Sprites::drawBird(p, i, sv.hat, cx, cy, Sprites::wingSeq(static_cast<int>(t * 9.0f)), 0.0f, size / 14.0f, 1.0f);
        } else if (tab == 1) {
            Sprites::drawBird(p, sv.bird, i, cx, cy + size * 0.12f, Sprites::wingSeq(static_cast<int>(t * 9.0f)), 0.0f, size / 14.0f, 1.0f);
        } else {
            drawTrailIcon(p, i, cx, cy, size * 0.9f);
        }
    };
}

// ============================================================================== Profile & Weather & Gems

QString GameWidget::playerName() const {
    return sv.playerName.isEmpty() ? QStringLiteral("BIRD") : sv.playerName;
}

QString GameWidget::genName() {
    for (int i = 0; i < 30; ++i) {
        const QString n = QStringLiteral("%1 %2").arg(kNameAdj[rndInt(0, 19)], kNameBird[rndInt(0, 19)]);
        if (n.size() <= 10) return n;
    }
    return QStringLiteral("WILD OWL");
}

QString GameWidget::uniqueFor(int pid, const QString& want) {
    QSet<QString> taken;
    taken.insert(playerName().toUpper());
    for (auto it = peerProfiles.constBegin(); it != peerProfiles.constEnd(); ++it) {
        if (it.key() != pid) taken.insert(it.value().name.toUpper());
    }
    QString n = want.trimmed().toUpper().left(10);
    if (n.isEmpty() || taken.contains(n)) {
        int tries = 0;
        n = genName();
        while (taken.contains(n) && tries < 60) { n = genName(); ++tries; }
        if (taken.contains(n)) n = QStringLiteral("BIRD %1").arg(rndInt(10, 99));
    }
    return n;
}

QString GameWidget::ordinal(int n) const {
    if (n == 1) return QStringLiteral("1ST");
    if (n == 2) return QStringLiteral("2ND");
    if (n == 3) return QStringLiteral("3RD");
    return QStringLiteral("%1TH").arg(n);
}

QString GameWidget::playerTitle() const {
    if (sv.best >= 100) return QStringLiteral("FLAPPY LEGEND");
    if (sv.best >= 50) return QStringLiteral("PIPE MASTER");
    if (sv.best >= 25) return QStringLiteral("SKY RUNNER");
    if (sv.best >= 10) return QStringLiteral("FLEDGLING");
    return QStringLiteral("FRESH EGG");
}

void GameWidget::commitProfile() {
    sv.playerName = sv.playerName.trimmed();
    if (sv.playerName.isEmpty()) sv.playerName = genName();
    sessionName.clear();
    saveAll();
    if (lanNetwork.isHost) sendRoster();
    else if (lanNetwork.isConnected) sendMyProfile();
}

void GameWidget::typeKey(QChar ch) {
    if (sv.playerName.size() >= 10) return;
    if (ch == QLatin1Char(' ') && (sv.playerName.isEmpty() || sv.playerName.endsWith(QLatin1Char(' ')))) return;
    sv.playerName.append(ch);
}

void GameWidget::setupWeather() {
    weather.onBegin = [this](int kind, int dir, float dur) {
        if (lanNetwork.isHost && isLanMatch) {
            QJsonObject m;
            m.insert(QStringLiteral("type"), QStringLiteral("wx"));
            m.insert(QStringLiteral("k"), kind);
            m.insert(QStringLiteral("d"), dir);
            m.insert(QStringLiteral("n"), static_cast<double>(dur));
            lanNetwork.sendMessage(m);
        }
        if (kind == Weather::RAIN) {
            toast(QStringLiteral("RAIN!"), QStringLiteral("BIRD GETS HEAVY - MORE GRAVITY"), 2);
        } else if (kind == Weather::WIND) {
            toast(QStringLiteral("HIGH WIND!"),
                  dir > 0 ? QStringLiteral("BLOWING >>  YOU SLOW DOWN") : QStringLiteral("BLOWING <<  YOU SLOW DOWN"), 2);
        } else if (kind == Weather::STORM) {
            toast(QStringLiteral("THUNDERSTORM!"), QStringLiteral("HEAVY RAIN + WIND + LIGHTNING"), 2);
        }
    };
    weather.onStrike = [this](float x) {
        if (lanNetwork.isHost && isLanMatch) {
            QJsonObject m;
            m.insert(QStringLiteral("type"), QStringLiteral("bolt"));
            m.insert(QStringLiteral("x"), static_cast<double>(x));
            lanNetwork.sendMessage(m);
        }
    };
    weather.onThunder = [this]() {
        if (sv.wxSound) audio.play(AudioEngine::Thunder);
        if (sv.shake) shake = std::max(shake, 0.28f);
        haptic(40);
    };
}

void GameWidget::resetWeather() {
    lastWasFake = false;
    weather.reset(pc.weather >= 2 ? rndF(8.0f, 14.0f) : rndF(16.0f, 26.0f));
}

int GameWidget::weatherMode() const {
    if (isLanMatch) return pc.weather;
    if (playMode == 1) return (curLevel < 2) ? 0 : std::min(pc.weather, 1);
    return pc.weather;
}

bool GameWidget::pipeSolid(const Pipe& p, float bx) const {
    return !p.fake || p.x < bx + FAKE_TRIGGER;
}

bool GameWidget::fakeRoll() {
    bool f = false;
    if (pc.fakePipes == 1 && !lastWasFake) {
        const bool lvl = (playMode == 1 && !isLanMatch);
        const bool start = lvl ? (curLevel >= 3 && nextPipeId > 4) : (nextPipeId > 6);
        const int pct = lvl ? 14 : ((!isLanMatch && sv.diff == 2) ? 24 : 18);
        if (start && rndInt(0, 99) < pct) f = true;
    }
    lastWasFake = f;
    return f;
}

void GameWidget::updateFakePipes() {
    const float bx = isLanMatch ? MP_X : birdX;
    for (Pipe& p : pipes) {
        if (p.fake && !p.popped && p.x < bx + FAKE_TRIGGER) {
            p.popped = true;
            const float g = pc.pipeGap;
            burst(worldParts.ps, worldParts.next, p.x + Stages::PIPE_W * 0.5f, p.gapY - g * 0.5f, 8, 0xFFFFFFFFu, 90.0f, 2.4f, 40.0f);
            burst(worldParts.ps, worldParts.next, p.x + Stages::PIPE_W * 0.5f, p.gapY + g * 0.5f, 8, 0xFFFFFFFFu, 90.0f, 2.4f, 40.0f);
            audio.play(AudioEngine::Denied);
            shake = std::max(shake, 0.12f);
        }
    }
}

void GameWidget::openGemShop() {
    const int pack = GEM_PRICE * 5 - 40;
    showModal(
        QStringLiteral("GEM SHOP"),
        {
            QStringLiteral("1 GEM = %1 COINS").arg(GEM_PRICE),
            QStringLiteral("PACK OF 5 = %1 COINS").arg(pack),
            QStringLiteral("YOU HAVE %1 COINS AND %2 GEMS").arg(sv.coins).arg(sv.gems),
            QStringLiteral("A REVIVE COSTS %1 GEMS").arg(REVIVE_COST)
        },
        [this](QPainter& p, float cx, float cy, float size) {
            Gem::draw(p, cx, cy, size * 0.42f, t);
        },
        {
            {QStringLiteral("CLOSE"), Styles::GRAY, nullptr},
            {QStringLiteral("BUY 1"), Styles::BLUE, [this]() { buyGems(1); }},
            {QStringLiteral("BUY 5"), Styles::YELLOW, [this]() { buyGems(5); }}
        },
        0xFF30C8F8u
    );
}

void GameWidget::buyGems(int n) {
    const int price = (n >= 5) ? (GEM_PRICE * 5 - 40) : (GEM_PRICE * n);
    if (sv.coins < price) {
        toast(QStringLiteral("NOT ENOUGH COINS"), QStringLiteral("NEED %1").arg(price), 2);
        audio.play(AudioEngine::Denied);
        openGemShop();
        return;
    }
    sv.coins -= price;
    sv.gems += n;
    audio.play(AudioEngine::Buy);
    toast(QStringLiteral("+%1 GEMS").arg(n), QStringLiteral("-%1 COINS").arg(price), 1);
    saveAll();
    openGemShop();
}

void GameWidget::awardMatchGems(int winner) {
    const int g = (pc.mpMatchType == 1) ? (teamScore >= 10 ? 1 : 0) : (winner == myPid() ? 2 : 0);
    if (g > 0) {
        sv.gems += g;
        toast(QStringLiteral("+%1 GEM%2").arg(g).arg(g > 1 ? QStringLiteral("S") : QString()),
              pc.mpMatchType == 1 ? QStringLiteral("TEAM REWARD") : QStringLiteral("MATCH WON!"), 1);
    }
}

bool GameWidget::reviveMe(bool autoRev) {
    BirdPlayer* me = localBird();
    if (!me || !isLanMatch || me->alive || scr != Scr::Play) return false;
    if (revivesUsed >= REVIVE_MAX) {
        if (!autoRev) toast(QStringLiteral("NO REVIVES LEFT"), QStringLiteral("MAX %1 PER MATCH").arg(REVIVE_MAX), 2);
        audio.play(AudioEngine::Denied);
        return false;
    }
    if (sv.gems < REVIVE_COST) {
        if (!autoRev) { toast(QStringLiteral("NOT ENOUGH GEMS"), QStringLiteral("NEED %1").arg(REVIVE_COST), 2); openGemShop(); }
        audio.play(AudioEngine::Denied);
        return false;
    }
    sv.gems -= REVIVE_COST;
    ++revivesUsed;
    me->alive = true;
    me->lives = 1;
    me->invulnTimer = 3.0f + pc.respawnInvulnSec;
    me->vy = 0.0f; me->angle = 0.0f;
    const float gy = std::clamp(deathY, 24.0f, Stages::GROUND_Y - 50.0f);
    me->y = gy; me->targetY = gy;
    respawnT = 3.0f;
    me->deadAt = 0.0f;
    autoRevT = 0.0f;
    burst(worldParts.ps, worldParts.next, me->x, me->y, 18, 0xFF60E8FFu, 150.0f);
    burst(worldParts.ps, worldParts.next, me->x, me->y, 12, 0xFFFFFFFFu, 90.0f);
    audio.play(AudioEngine::Trophy);
    haptic(30);
    toast(QStringLiteral("REVIVED!"), QStringLiteral("-%1 GEMS").arg(REVIVE_COST), 1);
    saveAll();
    sendMyBird();
    return true;
}

// ============================================================================== Per-frame update

void GameWidget::update(float dt) {
    t += dt;
    screenT += dt;
    if (shake > 0.0f) shake = std::max(0.0f, shake - dt * 1.6f);
    if (flash > 0.0f) flash = std::max(0.0f, flash - dt * 3.0f);
    if (scorePop > 0.0f) scorePop = std::max(0.0f, scorePop - dt * 5.0f);
    if (shopShake > 0.0f) shopShake = std::max(0.0f, shopShake - dt * 3.0f);
    if (bestBannerT > 0.0f) bestBannerT -= dt;
    if (popT > 0.0f) popT -= dt;
    if (rmBy >= 0) {
        rmT -= dt;
        if (rmT <= 0.0f) {
            if (lanNetwork.isHost) rematchCancel(QStringLiteral("REMATCH TIMED OUT"));
            else rmClear();
        }
    }
    if (backExitArmed > 0.0f) backExitArmed -= dt;
    for (BirdPlayer& b : birds) if (b.emoteT > 0.0f) b.emoteT -= dt;
    for (int i = 0; i < floatingEmojis.size();) {
        FloatingEmoji& fe = floatingEmojis[i];
        fe.life -= dt;
        if (fe.life <= 0.0f) {
            floatingEmojis.removeAt(i);
        } else {
            fe.y += fe.vy * dt;
            fe.x += fe.vx * dt;
            ++i;
        }
    }
    updateToast(dt);
    if (hasModal) modalT += dt;
    fpsAcc += dt; ++fpsCnt;
    if (fpsAcc >= 0.5f) {
        fpsShow = static_cast<int>(std::lround(fpsCnt / fpsAcc));
        fpsAcc = 0.0f; fpsCnt = 0;
    }
    if (backReq) { backReq = false; handleBack(); }
    wingT += dt * (9.0f + wingBoost);
    wingBoost = std::max(0.0f, wingBoost - dt * 70.0f);

    switch (scr) {
        case Scr::Loading:
            loadT += dt;
            if (loadT >= LOADING_SECONDS && assetProgress >= 1.0f) {
                go(Scr::Menu);
                hasToast = false;
                checkDailyGift();
            }
            break;
        case Scr::Ready:
            scroll += 40.0f * dt;
            birdY = 118.0f + std::sin(t * 6.0f) * 7.0f;
            birdAngle = 0.0f;
            updateTrailWorld(dt, 40.0f);
            if (ui.pressedNow && !hasModal && !readyBtnRect().contains(ui.downX, ui.downY)) {
                go(Scr::Play);
                flap();
            }
            break;
        case Scr::Play:
            if (isLanMatch) {
                updateMpPlay(dt);
            } else {
                float rem = dt;
                while (rem > 0.0f && scr == Scr::Play) {
                    const float h = std::min(rem, 1.0f / 120.0f);
                    stepPlay(h);
                    rem -= h;
                }
                if (scr == Scr::Play) {
                    updateTrailWorld(dt, pipeSpeed());
                    if (!hasModal) {
                        int n = extraFlaps;
                        if (ui.pressedNow && !pauseBtnRect().contains(ui.downX, ui.downY)) ++n;
                        for (int i = 0; i < n; ++i) flap();
                    }
                }
            }
            extraFlaps = 0;
            break;
        case Scr::Dying: {
            float rem = dt;
            while (rem > 0.0f && scr == Scr::Dying) {
                const float h = std::min(rem, 1.0f / 120.0f);
                stepDying(h);
                rem -= h;
            }
            break;
        }
        case Scr::Countdown: {
            cdT -= dt;
            const int n = static_cast<int>(std::ceil(cdT));
            if (n != cdLast && n > 0) {
                cdLast = n;
                audio.play(AudioEngine::Select);
                haptic(10);
            }
            if (isLanMatch) {
                mpHover(dt);
                scroll += 40.0f * dt;
                if (lanNetwork.isHost) {
                    lanSnapshotTimer += dt;
                    if (lanSnapshotTimer >= 0.1f) {
                        lanSnapshotTimer = 0.0f;
                        broadcastLanState(1);
                    }
                }
            }
            if (cdT <= 0.0f) {
                go(Scr::Play);
                if (isLanMatch) {
                    if (BirdPlayer* me = localBird()) me->vy = -140.0f;
                } else {
                    birdVy = -140.0f;
                }
                audio.play(AudioEngine::Confirm);
            }
            break;
        }
        case Scr::GameOver:
            if (isLanMatch && lanNetwork.isHost) {
                lanSnapshotTimer += dt;
                if (lanSnapshotTimer >= 0.1f) {
                    lanSnapshotTimer = 0.0f;
                    broadcastLanState(3);
                }
            }
            break;
        case Scr::Pause:
        case Scr::NameEntry:
        case Scr::LevelEnd:
        case Scr::LanLobby:
            break;
        default:
            scroll += 40.0f * dt;
            break;
    }

    if (emoteCd > 0.0f) emoteCd -= dt;
    if (scr == Scr::Play) updateFakePipes();
    if (scr != Scr::Pause && scr != Scr::Countdown) {
        weather.update(dt, scr == Scr::Play, weatherMode(), !isLanMatch || lanNetwork.isHost);
    }
    worldParts.update(dt);
    uiParts.update(dt);
    extraFlaps = 0;
}

// ============================================================================== Rendering infra

void GameWidget::layout() {
    const float ml = std::max(insL, dp(6.0f)) + dp(14.0f);
    const float mr = std::max(insR, dp(6.0f)) + dp(14.0f);
    const float mt = std::max(insT, dp(4.0f)) + dp(8.0f);
    const float mb = std::max(insB, dp(4.0f)) + dp(8.0f);
    content = QRectF(ml, mt, W - ml - mr, H - mt - mb);
}

void GameWidget::buildOverlays() {
    const float w = static_cast<float>(W);
    const float h = static_cast<float>(H);

    QLinearGradient bgGrad(0, 0, 0, h);
    bgGrad.setColorAt(0.0, argbCol(0xFF0C1448u));
    bgGrad.setColorAt(1.0, argbCol(0xFF050820u));
    bgGradBrush = QBrush(bgGrad);

    const int cell = std::max(8, static_cast<int>(std::lround(dp(28.0f))));
    QImage tile(cell, cell, QImage::Format_ARGB32_Premultiplied);
    tile.fill(Qt::transparent);
    const QRgb linePx = qPremultiply(Pal::GRID);
    for (int i = 0; i < cell; ++i) {
        tile.setPixel(i, 0, linePx);
        tile.setPixel(0, i, linePx);
        if (cell > 12) {
            tile.setPixel(i, 1, linePx);
            tile.setPixel(1, i, linePx);
        }
    }
    bgGridBrush = QBrush(QPixmap::fromImage(tile));

    const int lp = std::max(2, static_cast<int>(std::lround(k)));
    for (int lvl = 1; lvl <= 2; ++lvl) {
        const int a = (lvl == 1) ? 24 : 44;
        QImage st(1, lp, QImage::Format_ARGB32_Premultiplied);
        st.fill(Qt::transparent);
        st.setPixel(0, lp - 1, qPremultiply(QColor(0, 0, 0, a).rgba()));
        scanBrush[lvl] = QBrush(QPixmap::fromImage(st));

        const int va = (lvl == 1) ? 90 : 160;
        QRadialGradient vg(w * 0.5f, h * 0.5f, std::max(w, h) * 0.78f);
        vg.setColorAt(0.0, QColor(0, 0, 0, 0));
        vg.setColorAt(0.55, QColor(0, 0, 0, 0));
        vg.setColorAt(1.0, QColor(0, 0, 0, va));
        vigBrush[lvl] = QBrush(vg);
    }

    barH = h * 0.35f;
    QLinearGradient bgBar(0, 0, 0, barH);
    bgBar.setColorAt(0.0, QColor(255, 255, 255, 0));
    bgBar.setColorAt(0.5, QColor(255, 255, 255, 15));
    bgBar.setColorAt(1.0, QColor(255, 255, 255, 0));
    barBrush = QBrush(bgBar);

    cornerPath = QPainterPath();
    cornerPath.setFillRule(Qt::OddEvenFill);
    cornerPath.addRect(0, 0, w, h);
    cornerPath.addRoundedRect(QRectF(0, 0, w, h), dp(20.0f), dp(20.0f));

    const int gs = std::max(2, static_cast<int>(std::ceil(k)));
    QImage gt(gs, gs, QImage::Format_ARGB32_Premultiplied);
    gt.fill(Qt::transparent);
    const QRgb gc = qPremultiply(QColor(0, 0, 0, 34).rgba());
    for (int i = 0; i < gs; ++i) {
        gt.setPixel(gs - 1, i, gc);
        gt.setPixel(i, gs - 1, gc);
    }
    pixGridBrush = QBrush(QPixmap::fromImage(gt));
    pixGridBrush.setTransform(QTransform::fromScale(k / gs, k / gs));

    overlaysReady = true;
}

void GameWidget::drawGridBackdrop(QPainter& p) {
    p.fillRect(0, 0, W, H, bgGradBrush);
    const float cell = std::max(8.0f, dp(28.0f));
    const float o = std::fmod(t * 14.0f, cell);
    QBrush br = bgGridBrush;
    br.setTransform(QTransform::fromTranslate(o, o));
    p.fillRect(0, 0, W, H, br);
}

void GameWidget::drawCrt(QPainter& p) {
    const int lvl = sv.crt;
    if (lvl > 0) {
        p.fillRect(0, 0, W, H, scanBrush[lvl]);
        p.fillRect(0, 0, W, H, vigBrush[lvl]);
        if (lvl == 2) {
            const float by = std::fmod(t * 90.0f, H + barH) - barH;
            p.save();
            p.translate(0, by);
            p.fillRect(QRectF(0, 0, W, barH), barBrush);
            p.restore();
            p.fillPath(cornerPath, Qt::black);
        }
    }
    if (sv.grid) p.fillRect(0, 0, W, H, pixGridBrush);
}

void GameWidget::drawParts(QPainter& p, const PartPool& pool, float dev) {
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    for (const Particle& pt : pool.ps) {
        if (!pt.alive) continue;
        const float a = std::clamp(pt.life / pt.max, 0.0f, 1.0f);
        if (pt.kind == 0) {
            const float hs = pt.size * (0.5f + 0.5f * a);
            p.fillRect(QRectF(pt.x - hs, pt.y - hs, hs * 2.0f, hs * 2.0f), argbCol(withAlpha(pt.col, a)));
        } else if (pt.kind == 1) {
            p.setBrush(Qt::NoBrush);
            p.setPen(QPen(argbCol(withAlpha(pt.col, a)), std::max(0.8f, pt.size * 0.22f)));
            const float rad = pt.size * (1.4f - 0.4f * a);
            p.drawEllipse(QPointF(pt.x, pt.y), rad, rad);
        } else {
            Sprites::drawHeart(p, pt.x, pt.y, pt.size, dev, static_cast<int>(255 * a));
        }
    }
    p.restore();
}

int GameWidget::wingFrame() const {
    return Sprites::wingSeq(static_cast<int>(wingT));
}

void GameWidget::drawOrb(QPainter& p, const Orb& o) {
    const float bob = std::sin(t * 3.0f + o.x * 0.05f) * 2.5f;
    const float cy = o.y + bob;
    const quint32 col = (o.kind == 0) ? 0xFF30D8FFu : (o.kind == 1 ? 0xFFA060F0u : 0xFFF8B020u);
    const float pulse = 1.0f + 0.08f * std::sin(t * 6.0f);

    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(Qt::NoPen);
    p.setBrush(argbCol(withAlpha(col, 0.28f)));
    p.drawEllipse(QPointF(o.x, cy), 14.0f * pulse, 14.0f * pulse);
    p.setBrush(argbCol(col));
    p.drawEllipse(QPointF(o.x, cy), 9.0f, 9.0f);

    if (o.kind == 0) {
        QPainterPath path;
        path.moveTo(o.x - 4.5f, cy - 4.0f);
        path.lineTo(o.x + 4.5f, cy - 4.0f);
        path.lineTo(o.x + 4.5f, cy + 0.5f);
        path.lineTo(o.x, cy + 5.0f);
        path.lineTo(o.x - 4.5f, cy + 0.5f);
        path.closeSubpath();
        p.fillPath(path, Qt::white);
    } else if (o.kind == 1) {
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(Qt::white, 1.4f));
        p.drawEllipse(QPointF(o.x, cy), 5.0f, 5.0f);
        p.drawLine(QPointF(o.x, cy), QPointF(o.x, cy - 3.2f));
        p.drawLine(QPointF(o.x, cy), QPointF(o.x + 2.6f, cy + 1.0f));
    } else {
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(Qt::white, 2.2f));
        p.drawArc(QRectF(o.x - 4.5f, cy - 5.0f, 9.0f, 9.5f), 0, -180 * 16);
        p.drawLine(QPointF(o.x - 4.5f, cy - 4.0f), QPointF(o.x - 4.5f, cy));
        p.drawLine(QPointF(o.x + 4.5f, cy - 4.0f), QPointF(o.x + 4.5f, cy));
    }
    p.restore();
}

void GameWidget::drawWorld(QPainter& p, bool withPipes, bool withBird) {
    p.save();
    if (shake > 0.0f && sv.shake) {
        p.translate(std::sin(t * 90.0f) * shake * dp(7.0f), std::cos(t * 77.0f) * shake * dp(5.0f));
    }
    p.scale(k, k);
    Stages::drawScene(p, worldStage, worldW, scroll, t);
    weather.drawBack(p, worldW, Stages::WORLD_H, t);

    if (withPipes) {
        const float gap = pc.pipeGap;
        const float refX = isLanMatch ? MP_X : birdX;
        for (const Pipe& pp : pipes) {
            const float sx = std::round(pp.x * k) / k;
            if (pp.fake && pp.x >= refX + FAKE_TRIGGER) {
                const bool near = pp.x < refX + FAKE_TRIGGER + 18.0f;
                const int ga = (near && (static_cast<int>(t * 24.0f) % 2 == 0)) ? 215 : FAKE_ALPHA;
                const int pw = static_cast<int>(std::ceil(Stages::PIPE_W * k));
                const int ph = static_cast<int>(std::ceil(Stages::GROUND_Y * k));
                if (pipeScratch.width() != pw || pipeScratch.height() != ph) {
                    pipeScratch = QPixmap(std::max(1, pw), std::max(1, ph));
                }
                pipeScratch.fill(Qt::transparent);
                {
                    QPainter sp(&pipeScratch);
                    sp.scale(k, k);
                    Stages::drawPipe(sp, worldStage, 0.0f, pp.gapY - gap * 0.5f, pp.gapY + gap * 0.5f);
                }
                p.save();
                p.setOpacity(ga / 255.0);
                p.drawPixmap(QRectF(sx, 0.0f, Stages::PIPE_W, Stages::GROUND_Y), pipeScratch, pipeScratch.rect());
                p.restore();
            } else {
                Stages::drawPipe(p, worldStage, sx, pp.gapY - gap * 0.5f, pp.gapY + gap * 0.5f);
            }
        }
        for (const CoinItem& cn : coinsL) {
            if (!cn.taken) Sprites::drawCoin(p, cn.x, cn.y, static_cast<int>(t * 8.0f), COIN_UNIT, k);
        }
        for (const Orb& o : orbs) drawOrb(p, o);
    }

    Stages::drawGround(p, worldStage, worldW, scroll);
    drawParts(p, worldParts, k);

    if (withBird) {
        if (isLanMatch && !birds.isEmpty()) {
            drawMpBirds(p);
        } else {
            const int a = (invulnT > 0.0f && (static_cast<int>(t * 14.0f) % 2 == 0)) ? 120 : 255;
            Sprites::drawBird(p, sv.bird, sv.hat, birdX, birdY, wingFrame(), birdAngle, BIRD_UNIT * pc.birdSizeScale, k, a);
            if (shieldOn && scr != Scr::Dying) {
                p.save();
                p.setRenderHint(QPainter::Antialiasing, true);
                p.setPen(Qt::NoPen);
                p.setBrush(argbCol(0x3030D8FFu));
                p.drawEllipse(QPointF(birdX, birdY), 19.0f, 19.0f);
                p.setBrush(Qt::NoBrush);
                p.setPen(QPen(argbCol(withAlpha(0xFF60E8FFu, 0.6f + 0.4f * std::sin(t * 8.0f))), 1.6f));
                p.drawEllipse(QPointF(birdX, birdY), 19.0f, 19.0f);
                p.restore();
            }
        }
    }
    p.restore();
    if (withBird && isLanMatch) drawMpLabels(p);
    weather.drawFront(p, static_cast<float>(W), static_cast<float>(H), Stages::GROUND_Y * k, ui.d, t, sv.flashFx, sv.wxFx);
}

void GameWidget::drawWeatherBadge(QPainter& p) {
    const QString txt = weather.badge();
    if (txt.isEmpty()) return;
    const QRectF& r = content;
    const int s = ui.ts(8.0f);
    const float h = dp(24.0f);
    const float w = PixelFont::width(txt, s) + dp(40.0f);
    const float right = static_cast<float>(r.right()) - dp(37.0f) - dp(8.0f);
    const QRectF pr = rc(right - w, static_cast<float>(r.top()) + dp(6.0f), right, static_cast<float>(r.top()) + dp(6.0f) + h);
    const quint32 col = (weather.kind == Weather::RAIN) ? 0xFF60A8FFu : (weather.kind == Weather::WIND ? 0xFFB8E8FFu : 0xFFFFE860u);
    ui.panel(p, pr, h * 0.5f, 0xDD0A1030u, col, dp(1.6f));
    drawWxIcon(p, weather.kind, static_cast<float>(pr.left()) + dp(15.0f), static_cast<float>(pr.center().y()), dp(6.5f), col);
    PixelFont::draw(p, txt, static_cast<float>(pr.left()) + dp(28.0f), static_cast<float>(pr.center().y()) - 3.5f * s, s, Pal::WHITE, PixelFont::LEFT, false);
}

void GameWidget::drawWxIcon(QPainter& p, int kind, float cx, float cy, float s, quint32 col) {
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    if (kind == Weather::WIND) {
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(argbCol(col), s * 0.22f, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(cx - s, cy - s * 0.4f), QPointF(cx + s * 0.7f, cy - s * 0.4f));
        p.drawLine(QPointF(cx - s * 0.6f, cy + s * 0.35f), QPointF(cx + s, cy + s * 0.35f));
        p.restore();
        return;
    }
    p.setPen(Qt::NoPen);
    p.setBrush(argbCol(col));
    p.drawEllipse(QPointF(cx - s * 0.45f, cy - s * 0.3f), s * 0.5f, s * 0.5f);
    p.drawEllipse(QPointF(cx + s * 0.25f, cy - s * 0.45f), s * 0.62f, s * 0.62f);
    p.drawEllipse(QPointF(cx + s * 0.75f, cy - s * 0.2f), s * 0.42f, s * 0.42f);
    p.drawRect(QRectF(cx - s * 0.9f, cy - s * 0.25f, s * 2.0f, s * 0.4f));
    if (kind == Weather::STORM) {
        QPainterPath path;
        path.moveTo(cx + s * 0.2f, cy + s * 0.05f);
        path.lineTo(cx - s * 0.3f, cy + s * 0.65f);
        path.lineTo(cx + s * 0.05f, cy + s * 0.65f);
        path.lineTo(cx - s * 0.15f, cy + s * 1.1f);
        path.lineTo(cx + s * 0.5f, cy + s * 0.4f);
        path.lineTo(cx + s * 0.15f, cy + s * 0.4f);
        path.closeSubpath();
        p.fillPath(path, argbCol(0xFFFFE040u));
    } else {
        const QColor rcCol = argbCol(0xFF60A8FFu);
        p.fillRect(QRectF(cx - s * 0.6f, cy + s * 0.4f, s * 0.2f, s * 0.5f), rcCol);
        p.fillRect(QRectF(cx - s * 0.1f, cy + s * 0.4f, s * 0.2f, s * 0.5f), rcCol);
        p.fillRect(QRectF(cx + s * 0.4f, cy + s * 0.4f, s * 0.2f, s * 0.5f), rcCol);
    }
    p.restore();
}

void GameWidget::drawEmoji(QPainter& p, int kind, float cx, float cy, float r, float alpha) {
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    const QColor ink = argbCol(withAlpha(0xFF3A2200u, alpha));
    if (kind == 4) {
        QPainterPath path;
        path.moveTo(cx, cy + 0.8f * r);
        path.cubicTo(cx - 1.5f * r, cy - 0.1f * r, cx - 0.8f * r, cy - 1.0f * r, cx, cy - 0.35f * r);
        path.cubicTo(cx + 0.8f * r, cy - 1.0f * r, cx + 1.5f * r, cy - 0.1f * r, cx, cy + 0.8f * r);
        path.closeSubpath();
        p.fillPath(path, argbCol(withAlpha(0xFFE8284Au, alpha)));
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(argbCol(withAlpha(0xFF8A0F25u, alpha)), r * 0.12f));
        p.drawPath(path);
        p.setPen(Qt::NoPen);
        p.setBrush(argbCol(withAlpha(0x66FFFFFFu, alpha)));
        p.drawEllipse(QPointF(cx - 0.45f * r, cy - 0.3f * r), r * 0.17f, r * 0.17f);
        p.restore();
        return;
    }

    p.setPen(Qt::NoPen);
    p.setBrush(argbCol(withAlpha(kind == 3 ? 0xFFFF6A3Cu : 0xFFFFCC33u, alpha)));
    p.drawEllipse(QPointF(cx, cy), r, r);
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(argbCol(withAlpha(kind == 3 ? 0xFF8A2A10u : 0xFF9A6A00u, alpha)), r * 0.1f));
    p.drawEllipse(QPointF(cx, cy), r, r);

    if (kind == 0) {
        p.setPen(QPen(ink, r * 0.14f, Qt::SolidLine, Qt::RoundCap));
        p.drawArc(QRectF(cx - 0.62f * r, cy - 0.45f * r, 0.48f * r, 0.43f * r), -200 * 16, -140 * 16);
        p.drawArc(QRectF(cx + 0.14f * r, cy - 0.45f * r, 0.48f * r, 0.43f * r), -200 * 16, -140 * 16);
        p.setPen(Qt::NoPen);
        p.setBrush(ink);
        p.drawChord(QRectF(cx - 0.55f * r, cy - 0.05f * r, 1.1f * r, 0.8f * r), 0, -180 * 16);
        p.fillRect(QRectF(cx - 0.4f * r, cy + 0.07f * r, 0.8f * r, 0.13f * r), argbCol(withAlpha(0xFFFFFFFFu, alpha)));
        p.setBrush(argbCol(withAlpha(0xFF50B8FFu, alpha)));
        p.drawEllipse(QPointF(cx - 0.9f * r, cy - 0.05f * r), r * 0.13f, r * 0.13f);
        p.drawEllipse(QPointF(cx + 0.9f * r, cy - 0.05f * r), r * 0.13f, r * 0.13f);
    } else if (kind == 1) {
        p.setPen(Qt::NoPen);
        p.setBrush(argbCol(withAlpha(0xFFFFFFFFu, alpha)));
        p.drawEllipse(QPointF(cx - 0.36f * r, cy - 0.2f * r), r * 0.25f, r * 0.25f);
        p.drawEllipse(QPointF(cx + 0.36f * r, cy - 0.2f * r), r * 0.25f, r * 0.25f);
        p.setBrush(ink);
        p.drawEllipse(QPointF(cx - 0.36f * r, cy - 0.18f * r), r * 0.11f, r * 0.11f);
        p.drawEllipse(QPointF(cx + 0.36f * r, cy - 0.18f * r), r * 0.11f, r * 0.11f);
        p.drawEllipse(QRectF(cx - 0.2f * r, cy + 0.2f * r, 0.4f * r, 0.52f * r));
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(ink, r * 0.11f, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(cx - 0.62f * r, cy - 0.62f * r), QPointF(cx - 0.12f * r, cy - 0.66f * r));
        p.drawLine(QPointF(cx + 0.12f * r, cy - 0.66f * r), QPointF(cx + 0.62f * r, cy - 0.62f * r));
    } else if (kind == 2) {
        p.setPen(Qt::NoPen);
        p.setBrush(argbCol(withAlpha(0xFF151515u, alpha)));
        p.drawRoundedRect(QRectF(cx - 0.8f * r, cy - 0.38f * r, 0.74f * r, 0.48f * r), r * 0.18f, r * 0.18f);
        p.drawRoundedRect(QRectF(cx + 0.06f * r, cy - 0.38f * r, 0.74f * r, 0.48f * r), r * 0.18f, r * 0.18f);
        p.drawRect(QRectF(cx - 0.1f * r, cy - 0.3f * r, 0.2f * r, 0.1f * r));
        p.fillRect(QRectF(cx - 0.66f * r, cy - 0.3f * r, 0.26f * r, 0.08f * r), argbCol(withAlpha(0x66FFFFFFu, alpha)));
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(ink, r * 0.14f, Qt::SolidLine, Qt::RoundCap));
        p.drawArc(QRectF(cx - 0.5f * r, cy, r, 0.65f * r), -20 * 16, -140 * 16);
    } else {
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(ink, r * 0.16f, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(cx - 0.7f * r, cy - 0.62f * r), QPointF(cx - 0.1f * r, cy - 0.3f * r));
        p.drawLine(QPointF(cx + 0.7f * r, cy - 0.62f * r), QPointF(cx + 0.1f * r, cy - 0.3f * r));
        p.setPen(Qt::NoPen);
        p.setBrush(ink);
        p.drawEllipse(QPointF(cx - 0.38f * r, cy - 0.1f * r), r * 0.13f, r * 0.13f);
        p.drawEllipse(QPointF(cx + 0.38f * r, cy - 0.1f * r), r * 0.13f, r * 0.13f);
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(ink, r * 0.14f, Qt::SolidLine, Qt::RoundCap));
        p.drawArc(QRectF(cx - 0.45f * r, cy + 0.32f * r, 0.9f * r, 0.63f * r), -200 * 16, -140 * 16);
    }
    p.restore();
}

QRectF GameWidget::pauseBtnRect() const {
    const QRectF& r = content;
    const float s = dp(37.0f);
    return QRectF(r.right() - s, r.top(), s, s);
}

QRectF GameWidget::readyBtnRect() const {
    return pauseBtnRect();
}

float GameWidget::panelW() const {
    return std::min(dp(214.0f), W * 0.36f);
}

QRectF GameWidget::emoteArea() const {
    if (!sv.showEmotes) return QRectF();
    const QRectF& r = content;
    const float pw = panelW();
    const float left = sv.leftHand ? static_cast<float>(r.left()) : (static_cast<float>(r.right()) - pw);
    return QRectF(left, r.bottom() - dp(34.0f), pw, dp(34.0f));
}

QRectF GameWidget::specCardRect() const {
    const QRectF& r = content;
    const float pw = panelW();
    const float left = sv.leftHand ? static_cast<float>(r.left()) : (static_cast<float>(r.right()) - pw);
    const float bottom = sv.showEmotes ? (static_cast<float>(r.bottom()) - dp(34.0f) - dp(6.0f)) : static_cast<float>(r.bottom());
    return QRectF(left, bottom - dp(152.0f), pw, dp(152.0f));
}

void GameWidget::drawVignette(QPainter& p, float a) {
    if (a <= 0.01f) return;
    if (specVigW != W || specVigH != H) {
        specVigW = W; specVigH = H;
        const float rad = std::sqrt(static_cast<float>(W) * W + static_cast<float>(H) * H) * 0.5f;
        QRadialGradient rg(W * 0.5f, H * 0.5f, rad);
        rg.setColorAt(0.0, QColor(0, 0, 0, 0));
        rg.setColorAt(0.42, QColor(0, 0, 0, 0));
        rg.setColorAt(1.0, QColor(0, 0, 0, 0xD8));
        specVigBrush = QBrush(rg);
    }
    p.save();
    p.setOpacity(std::clamp(a, 0.0f, 1.0f));
    p.fillRect(0, 0, W, H, specVigBrush);
    p.restore();
}

void GameWidget::drawHud(QPainter& p, int button) {
    const QRectF& r = content;
    const float hudCw = coinPill(p, static_cast<float>(r.left()), static_cast<float>(r.top()), dp(27.0f), false);
    gemPill(p, static_cast<float>(r.left()) + hudCw + dp(6.0f), static_cast<float>(r.top()), dp(27.0f), false, false);

    float ly = static_cast<float>(r.top()) + dp(42.0f);
    if (isLanMatch) {
        for (const BirdPlayer& b : birds) {
            const quint32 col = playerColor(b.id);
            const QString statusStr = b.alive
                ? QStringLiteral("%1: %2 [%3L]").arg(b.name).arg(b.score).arg(b.lives)
                : QStringLiteral("%1: OUT").arg(b.name);
            PixelFont::draw(p, statusStr, static_cast<float>(r.left()) + dp(4.0f), ly, ui.ts(8.0f), b.alive ? col : Pal::DIM, PixelFont::LEFT);
            ly += dp(14.0f);
        }
    } else {
        const QString line = (playMode == 1) ? QStringLiteral("LEVEL %1").arg(curLevel + 1) : QStringLiteral("BEST %1").arg(sv.best);
        PixelFont::draw(p, line, static_cast<float>(r.left()) + dp(4.0f), ly, ui.ts(9.0f), Pal::WHITE, PixelFont::LEFT);
        ly += dp(16.0f);
        if (shieldOn) { PixelFont::draw(p, QStringLiteral("SHIELD"), static_cast<float>(r.left()) + dp(4.0f), ly, ui.ts(8.0f), 0xFF60E8FFu, PixelFont::LEFT); ly += dp(13.0f); }
        if (slowT > 0.0f) { PixelFont::draw(p, QStringLiteral("SLOW-MO %1").arg(static_cast<int>(std::ceil(slowT))), static_cast<float>(r.left()) + dp(4.0f), ly, ui.ts(8.0f), 0xFFC090FFu, PixelFont::LEFT); ly += dp(13.0f); }
        if (magnetT > 0.0f) { PixelFont::draw(p, QStringLiteral("MAGNET %1").arg(static_cast<int>(std::ceil(magnetT))), static_cast<float>(r.left()) + dp(4.0f), ly, ui.ts(8.0f), Pal::ORANGE, PixelFont::LEFT); ly += dp(13.0f); }
    }

    const BirdPlayer* mePtr = localBird();
    const bool isSpectating = isLanMatch && mePtr && !mePtr->alive;
    QString s;
    if (isLanMatch && pc.mpMatchType == 1) s = QString::number(teamScore);
    else if (isLanMatch) {
        const BirdPlayer* sp = isSpectating ? specTarget() : mePtr;
        s = QString::number(sp ? sp->score : 0);
    } else {
        s = QString::number(score);
    }

    const int sc = ui.ts(36.0f);
    const float sy = static_cast<float>(r.top()) + dp(2.0f);
    p.save();
    const float pop = 1.0f + 0.3f * scorePop;
    p.translate(W * 0.5f, sy + 3.5f * sc);
    p.scale(pop, pop);
    p.translate(-W * 0.5f, -(sy + 3.5f * sc));
    PixelFont::drawOutlined(p, s, W * 0.5f, sy, sc, Pal::WHITE, 0xFF201830u);
    p.restore();

    const float belowScore = sy + 7.0f * sc + dp(8.0f);
    if (isLanMatch && pc.winRule == 2) {
        const int tl = std::max(0, static_cast<int>(std::ceil(mpTimeLeft)));
        const QString tTxt = QStringLiteral("%1:%2").arg(tl / 60).arg(tl % 60, 2, 10, QLatin1Char('0'));
        PixelFont::drawOutlined(p, tTxt, W * 0.5f, belowScore, ui.ts(13.0f), tl <= 10 ? Pal::RED : Pal::CYAN, 0xFF081030u);
    }
    if (playMode == 1 && !isLanMatch && runGoal > 0) {
        const float bw = dp(150.0f);
        ui.progress(p, rc(W * 0.5f - bw * 0.5f, belowScore, W * 0.5f + bw * 0.5f, belowScore + dp(12.0f)),
                    static_cast<float>(score) / runGoal, Pal::GREEN);
        PixelFont::draw(p, QStringLiteral("%1/%2").arg(score).arg(runGoal), W * 0.5f, belowScore + dp(16.0f), ui.ts(8.0f), Pal::WHITE, PixelFont::CENTER, true);
    } else if (bestBannerT > 0.0f && (static_cast<int>(t * 6.0f) % 2 == 0 || bestBannerT > 1.2f)) {
        PixelFont::drawOutlined(p, QStringLiteral("NEW BEST!"), W * 0.5f, belowScore, ui.ts(13.0f), Pal::GOLD, 0xFF402800u);
    }

    if (popT > 0.0f && !isLanMatch) {
        const float a = std::clamp(popT / 1.1f, 0.0f, 1.0f);
        PixelFont::drawOutlined(p, popText, W * 0.5f, H * 0.34f - (1.0f - a) * dp(18.0f), ui.ts(12.0f),
                                withAlpha(Pal::YELLOW, a), withAlpha(0xFF402800u, a));
    }

    if (isLanMatch) {
        const bool spectating = mePtr && !mePtr->alive && scr == Scr::Play;
        drawVignette(p, ui.animTo(ID_VIG, spectating ? 1.0f : 0.0f, 4.0f));
        if (spectating) drawSpectatePanel(p, specTarget());
    }

    if (weather.kind != Weather::CLEAR && (scr == Scr::Play || scr == Scr::Dying)) drawWeatherBadge(p);

    if (button == 1) {
        if (ui.iconButton(p, ID_PAUSE, pauseBtnRect(), Ic::PAUSE, Styles::BLUE)) {
            if (isLanMatch) showLeaveMatchModal();
            else pauseGame();
        }
    } else if (button == 2) {
        if (ui.iconButton(p, ID_READY, readyBtnRect(), Ic::HOME, Styles::BLUE)) {
            go(playMode == 1 ? Scr::Levels : Scr::Menu);
        }
    }

    if (isLanMatch && (scr == Scr::Play || scr == Scr::Countdown)) drawEmotes(p);
    if (sv.fps) {
        PixelFont::draw(p, QStringLiteral("%1 FPS").arg(fpsShow), static_cast<float>(r.left()) + dp(4.0f),
                        static_cast<float>(r.bottom()) - dp(12.0f), ui.ts(8.0f), Pal::GREEN, PixelFont::LEFT);
    }
}

// ============================================================================== Shared widgets

float GameWidget::coinPill(QPainter& p, float x, float y, float h, bool alignRight) {
    const QString s = QString::number(sv.coins);
    const int sc = ui.ts(12.0f);
    const float tw = static_cast<float>(PixelFont::width(s, sc));
    const float w = h + tw + dp(16.0f);
    const float left = alignRight ? (x - w) : x;
    const QRectF r(left, y, w, h);
    ui.panel(p, r, h * 0.5f, 0xDD0A1030u, 0xFFF8C830u, dp(2.0f));
    Sprites::drawCoin(p, left + h * 0.52f, y + h * 0.5f, static_cast<int>(t * 8.0f), h * 0.66f / 15.0f, 1.0f);
    PixelFont::draw(p, s, left + h + (w - h) * 0.5f - dp(2.0f), y + h * 0.5f - 3.5f * sc, sc, Pal::GOLD);
    return w;
}

float GameWidget::gemPill(QPainter& p, float x, float y, float h, bool alignRight, bool tappable) {
    const QString s = QString::number(sv.gems);
    const int sc = ui.ts(12.0f);
    const float tw = static_cast<float>(PixelFont::width(s, sc));
    const float w = h + tw + dp(16.0f);
    const float left = alignRight ? (x - w) : x;
    const QRectF r(left, y, w, h);
    if (tappable && ui.logic(ID_GEMPILL, r)) {
        if (ui.onClick) ui.onClick(AudioEngine::Select);
        openGemShop();
    }
    ui.panel(p, r, h * 0.5f, 0xDD0A1030u, 0xFF30C8F8u, dp(2.0f));
    Gem::draw(p, left + h * 0.5f, y + h * 0.5f, h * 0.30f, t);
    PixelFont::draw(p, s, left + h + (w - h) * 0.5f - dp(2.0f), y + h * 0.5f - 3.5f * sc, sc, Pal::CYAN);
    return w;
}

float GameWidget::header(QPainter& p, const QString& title, bool coins) {
    const QRectF& r = content;
    const float bs = dp(37.0f);
    if (ui.iconButton(p, ID_BACK, rc(static_cast<float>(r.left()), static_cast<float>(r.top()),
                                      static_cast<float>(r.left()) + bs, static_cast<float>(r.top()) + bs),
                      Ic::BACK, Styles::BLUE)) {
        goBack();
    }
    const int sc = ui.ts(17.0f);
    PixelFont::drawGradient(p, title, W * 0.5f, static_cast<float>(r.top()) + (bs - 7.0f * sc) * 0.5f - dp(2.0f),
                            sc, kLogoTop, kLogoBot, kLogoLine);
    if (coins) {
        const float cw = coinPill(p, static_cast<float>(r.right()), static_cast<float>(r.top()) + (bs - dp(27.0f)) * 0.5f, dp(27.0f), true);
        gemPill(p, static_cast<float>(r.right()) - cw - dp(8.0f), static_cast<float>(r.top()) + (bs - dp(27.0f)) * 0.5f, dp(27.0f), true, true);
    }
    return static_cast<float>(r.top()) + bs + dp(12.0f);
}

void GameWidget::drawBrackets(QPainter& p, const QRectF& r, quint32 color, float pulse) {
    const float o = dp(3.0f) + pulse * dp(2.0f);
    const float len = dp(12.0f), th = dp(3.0f);
    const QColor col = argbCol(color);
    const float l = static_cast<float>(r.left()) - o;
    const float tp = static_cast<float>(r.top()) - o;
    const float rr = static_cast<float>(r.right()) + o;
    const float b = static_cast<float>(r.bottom()) + o;
    p.fillRect(QRectF(l, tp, len, th), col); p.fillRect(QRectF(l, tp, th, len), col);
    p.fillRect(QRectF(rr - len, tp, len, th), col); p.fillRect(QRectF(rr - th, tp, th, len), col);
    p.fillRect(QRectF(l, b - th, len, th), col); p.fillRect(QRectF(l, b - len, th, len), col);
    p.fillRect(QRectF(rr - len, b - th, len, th), col); p.fillRect(QRectF(rr - th, b - len, th, len), col);
}

void GameWidget::noIcon(QPainter& p, float cx, float cy, float size) {
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(argbCol(Pal::DIM), size * 0.1f));
    p.drawEllipse(QPointF(cx, cy), size * 0.36f, size * 0.36f);
    p.drawLine(QPointF(cx - size * 0.25f, cy + size * 0.25f), QPointF(cx + size * 0.25f, cy - size * 0.25f));
    p.restore();
}

void GameWidget::drawTrailIcon(QPainter& p, int trail, float cx, float cy, float size) {
    const float u = size / 10.0f;
    if (trail == 0) {
        noIcon(p, cx, cy, size);
    } else if (trail == 1) {
        static constexpr float xs[3] = {-2.6f, 1.8f, -0.2f};
        static constexpr float ys[3] = {-1.5f, -2.8f, 2.4f};
        static constexpr float ss[3] = {1.6f, 1.1f, 2.0f};
        for (int i = 0; i < 3; ++i) {
            const QColor c = argbCol(i == 1 ? 0xFFFFF080u : 0xFFFFFFFFu);
            const float x = cx + xs[i] * u, y = cy + ys[i] * u, s = ss[i] * u;
            p.fillRect(QRectF(x - s, y - s * 0.3f, s * 2.0f, s * 0.6f), c);
            p.fillRect(QRectF(x - s * 0.3f, y - s, s * 0.6f, s * 2.0f), c);
        }
    } else if (trail == 2) {
        p.fillRect(QRectF(cx - 3.0f * u, cy - 0.5f * u, 6.0f * u, 4.0f * u), argbCol(0xFFFF4020u));
        p.fillRect(QRectF(cx - 2.0f * u, cy - 2.5f * u, 4.0f * u, 6.0f * u), argbCol(0xFFFF9020u));
        p.fillRect(QRectF(cx - 1.0f * u, cy - 4.5f * u, 2.0f * u, 8.0f * u), argbCol(0xFFFFE050u));
    } else if (trail == 3) {
        for (int i = 0; i < 6; ++i) {
            const float wob = (i % 2 == 0) ? 0.0f : u * 0.6f;
            p.fillRect(QRectF(cx - 4.5f * u + wob, cy - 3.0f * u + i * u, 9.0f * u, u), argbCol(kRainbow[i]));
        }
    } else if (trail == 4) {
        p.save();
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(argbCol(0xFF8AE8FFu), u * 0.5f));
        p.drawEllipse(QPointF(cx - 2.2f * u, cy + 1.6f * u), 2.4f * u, 2.4f * u);
        p.drawEllipse(QPointF(cx + 2.4f * u, cy - 0.6f * u), 1.7f * u, 1.7f * u);
        p.drawEllipse(QPointF(cx - 0.4f * u, cy - 3.0f * u), 1.1f * u, 1.1f * u);
        p.restore();
    } else {
        Sprites::drawHeart(p, cx, cy, size / 8.0f, 1.0f);
    }
}

void GameWidget::drawItemIcon(QPainter& p, int tab, int i, float cx, float cy, float size, bool dim) {
    const int a = dim ? 130 : 255;
    if (tab == 0) Sprites::drawBird(p, i, 0, cx, cy, 1, 0.0f, size / 15.0f, 1.0f, a);
    else if (tab == 1) {
        if (i == 0) noIcon(p, cx, cy, size);
        else Sprites::drawHatIcon(p, i, cx, cy, size * 0.8f, 1.0f, a);
    } else {
        drawTrailIcon(p, i, cx, cy, size);
    }
}

void GameWidget::drawModal(QPainter& p) {
    if (!hasModal) return;
    const float a = Ease::outCubic(modalT / 0.2f);
    p.fillRect(0, 0, W, H, QColor(0, 0, 12, static_cast<int>(a * 175)));

    const float pw = std::min(dp(400.0f), W * 0.88f);
    const float pad = dp(18.0f);
    const int tsT = ui.ts(15.0f), tsB = ui.ts(10.0f);
    QStringList lines;
    for (const QString& l : modal.lines) lines.append(PixelFont::wrap(l, tsB, pw - pad * 2.0f));
    const float artH = modal.art ? dp(72.0f) : 0.0f;
    const float lineH = 7.0f * tsB + dp(9.0f);
    const float btnH = dp(43.0f);
    const float ph = pad + artH + (artH > 0.0f ? dp(6.0f) : 0.0f) + 7.0f * tsT + dp(14.0f)
                   + lines.size() * lineH + dp(10.0f) + btnH + pad;
    const float cx = W * 0.5f, cy = H * 0.5f;
    const float sc = 0.8f + 0.2f * Ease::outBack(modalT / 0.28f);

    p.save();
    p.translate(cx, cy);
    p.scale(sc, sc);
    p.translate(-cx, -cy);
    const QRectF pr(cx - pw * 0.5f, cy - ph * 0.5f, pw, ph);
    ui.glass(p, pr, dp(18.0f), 0xF40D1446u, modal.tint);
    float y = static_cast<float>(pr.top()) + pad;
    if (modal.art) {
        modal.art(p, cx, y + artH * 0.5f, artH * 0.8f);
        y += artH + dp(6.0f);
    }
    const int ts2 = PixelFont::fit(modal.title, pw - pad * 2.0f, tsT);
    PixelFont::drawGradient(p, modal.title, cx, y, ts2, kLogoTop, kLogoBot, kLogoLine);
    y += 7.0f * ts2 + dp(14.0f);
    for (const QString& l : lines) {
        PixelFont::draw(p, l, cx, y, tsB, Pal::WHITE);
        y += lineH;
    }
    y += dp(10.0f);

    const int n = modal.btns.size();
    const float gap = dp(10.0f);
    const float bw = (pw - pad * 2.0f - gap * (n - 1)) / std::max(1, n);
    const bool wasBlocked = ui.blocked;
    ui.blocked = modalT < 0.28f;
    for (int i = 0; i < n; ++i) {
        const QRectF br(pr.left() + pad + i * (bw + gap), y, bw, btnH);
        if (ui.button(p, ID_MODAL + i, br, modal.btns[i].label, modal.btns[i].style, -1, true,
                      (i == n - 1) ? AudioEngine::Confirm : AudioEngine::Select)) {
            runModalBtn(i);
            break;
        }
    }
    ui.blocked = wasBlocked;
    p.restore();
}

void GameWidget::drawToast(QPainter& p) {
    if (!hasToast) return;
    const float inA = Ease::outBack(toastT / 0.3f);
    const float outA = std::clamp((2.6f - toastT) / 0.25f, 0.0f, 1.0f);
    const float kk = std::min(inA, outA);
    const int sc = ui.ts(10.0f), sc2 = ui.ts(8.0f);
    const bool hasSub = !toastCur.sub.isEmpty();
    const float tw = static_cast<float>(std::max(PixelFont::width(toastCur.msg, sc),
                                                 hasSub ? PixelFont::width(toastCur.sub, sc2) : 0));
    const float w = std::min(W * 0.9f, tw + dp(78.0f));
    const float h = hasSub ? dp(56.0f) : dp(42.0f);
    const float x = W * 0.5f - w * 0.5f;
    const float y = -h + (h + std::max(insT, dp(6.0f)) + dp(8.0f)) * kk;
    const QRectF r(x, y, w, h);
    const quint32 border = (toastCur.kind == 1) ? Pal::GREEN : (toastCur.kind == 2 ? Pal::RED : (toastCur.kind == 3 ? Pal::GOLD : Pal::BLUE));
    const quint32 fill = (toastCur.kind == 3) ? 0xF2302000u : (toastCur.kind == 2 ? 0xF2300A0Au : 0xF20A1438u);
    ui.panel(p, r, dp(12.0f), fill, border, dp(2.0f));
    const float ix = x + dp(26.0f);
    const float cy = static_cast<float>(r.center().y());
    if (toastCur.kind == 3) Sprites::drawTrophy(p, ix, cy, dp(26.0f), 0, 1.0f);
    else if (toastCur.kind == 1) ui.icon(p, Ic::CHECK, ix, cy, dp(22.0f), Pal::GREEN);
    else if (toastCur.kind == 2) ui.icon(p, Ic::CLOSE, ix, cy, dp(22.0f), Pal::RED);
    else ui.icon(p, Ic::STAR, ix, cy, dp(22.0f), Pal::BLUE);

    const float tx = x + dp(48.0f) + (w - dp(48.0f)) * 0.5f - dp(4.0f);
    if (hasSub) {
        PixelFont::draw(p, toastCur.msg, tx, y + dp(11.0f), sc, toastCur.kind == 3 ? Pal::GOLD : Pal::WHITE);
        PixelFont::draw(p, toastCur.sub, tx, y + dp(11.0f) + 7.0f * sc + dp(6.0f), sc2, Pal::GRAY);
    } else {
        PixelFont::draw(p, toastCur.msg, tx, y + h * 0.5f - 3.5f * sc, sc, Pal::WHITE);
    }
}

void GameWidget::render(QPainter& p) {
    if (!overlaysReady) buildOverlays();
    ui.dt = lastDt;
    ui.time = t;
    ui.sliderLockPrev = ui.sliderLock;
    ui.sliderLock = false;
    ui.blocked = hasModal;
    ui.hasClip = false;
    layout();

    p.fillRect(0, 0, W, H, Qt::black);

    const float e = Ease::outCubic(screenT / 0.28f);
    const bool slide = (scr != Scr::Loading && scr != Scr::Play && scr != Scr::Dying && scr != Scr::Ready && scr != Scr::Countdown);
    p.save();
    if (slide && e < 1.0f) p.translate(0.0f, (1.0f - e) * dp(18.0f));

    switch (scr) {
        case Scr::Loading:   drawLoading(p); break;
        case Scr::Menu:      drawMenu(p); break;
        case Scr::Shop:      drawShop(p); break;
        case Scr::Stages:    drawStages(p); break;
        case Scr::Stats:     drawStats(p); break;
        case Scr::Scores:    drawScores(p); break;
        case Scr::Options:   drawOptions(p); break;
        case Scr::HowTo:     drawHowTo(p); break;
        case Scr::Credits:   drawCredits(p); break;
        case Scr::Ready:     drawReady(p); break;
        case Scr::Play:      drawWorld(p, true, true); drawHud(p, 1); break;
        case Scr::Dying:     drawWorld(p, true, true); drawHud(p, 0); break;
        case Scr::Pause:     drawPause(p); break;
        case Scr::Countdown: drawCountdown(p); break;
        case Scr::NameEntry: drawNameEntry(p); break;
        case Scr::GameOver:  drawGameOver(p); break;
        case Scr::LanLobby:  drawLanLobby(p); break;
        case Scr::Levels:    drawLevels(p); break;
        case Scr::LevelEnd:  drawLevelEnd(p); break;
        case Scr::Profile:   drawProfile(p); break;
    }
    p.restore();

    if (slide && e < 1.0f) p.fillRect(0, 0, W, H, QColor(0, 0, 10, static_cast<int>((1.0f - e) * 150)));
    if (flash > 0.0f) p.fillRect(0, 0, W, H, QColor(255, 255, 255, static_cast<int>(std::clamp(flash, 0.0f, 1.0f) * 150)));
    drawFloatingEmojis(p);
    if (hasModal) drawModal(p);
    drawToast(p);
    drawCrt(p);
}
