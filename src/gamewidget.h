#pragma once

#include <QBrush>
#include <QElapsedTimer>
#include <QHash>
#include <QImage>
#include <QJsonObject>
#include <QList>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QRectF>
#include <QSettings>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QVector>
#include <QWidget>
#include <deque>
#include <functional>

#include "audio.h"
#include "gamesettings.h"
#include "lannetwork.h"
#include "ui.h"
#include "weather.h"

class QKeyEvent;
class QMouseEvent;
class QPaintEvent;
class QResizeEvent;
class QTouchEvent;
class QWheelEvent;
class QCloseEvent;

class GameWidget : public QWidget {
    Q_OBJECT
public:
    explicit GameWidget(QWidget* parent = nullptr);
    ~GameWidget() override;

    void onAppPause();
    void onAppResume();

protected:
    void paintEvent(QPaintEvent*) override;
    void resizeEvent(QResizeEvent*) override;
    void mousePressEvent(QMouseEvent*) override;
    void mouseMoveEvent(QMouseEvent*) override;
    void mouseReleaseEvent(QMouseEvent*) override;
    void wheelEvent(QWheelEvent*) override;
    bool event(QEvent* e) override;
    void keyPressEvent(QKeyEvent*) override;
    void closeEvent(QCloseEvent*) override;

private slots:
    void tick();

private:
    enum class Scr {
        Loading, Menu, Shop, Stages, Stats, Scores, Options, HowTo, Credits,
        Ready, Play, Dying, Pause, Countdown, NameEntry, GameOver, LanLobby, Levels, LevelEnd, Profile
    };

    struct BirdPlayer {
        int id = 0;
        float x = 96.0f, y = 120.0f, vy = 0.0f, angle = 0.0f;
        float wingT = 0.0f, wingBoost = 0.0f;
        int score = 0, lives = 1, skin = 0, hat = 0, trail = 0;
        bool alive = true;
        float invulnTimer = 0.0f, trailTimer = 0.0f;
        QString name;
        float prevX = 96.0f, prevY = 120.0f, targetX = 96.0f, targetY = 120.0f, targetAngle = 0.0f;
        float interpT = 1.0f;
        int fl = 0, lastFl = 0;
        QString emote;
        float emoteT = 0.0f;
        int coins = 0;
        float deadAt = 0.0f;
    };

    struct Pipe {
        float x = 0.0f, gapY = 120.0f, baseY = 120.0f, phase = 0.0f;
        bool scored = false, fake = false, popped = false;
        int scoredMask = 0, id = 0;
    };

    struct CoinItem {
        float x = 0.0f, y = 0.0f;
        bool taken = false;
        int id = 0;
    };

    struct Orb {
        float x = 0.0f, y = 0.0f;
        int kind = 0;  // 0 shield, 1 slow-mo, 2 magnet
    };

    struct PeerProfile {
        int skin = 0, hat = 0;
        QString name;
        float ww = 480.0f;
    };

    struct RosterEntry {
        int id = 0;
        QString name;
        int skin = 0, hat = 0;
    };

    struct Particle {
        bool alive = false;
        float x = 0.0f, y = 0.0f, vx = 0.0f, vy = 0.0f;
        float life = 0.0f, max = 1.0f, size = 2.0f, grav = 0.0f;
        quint32 col = 0;
        int kind = 0;
    };

    struct PartPool {
        QVector<Particle> ps;
        int next = 0;
        explicit PartPool(int n) : ps(n) {}
        void spawn(float x, float y, float vx, float vy, float life, quint32 col, float size, int kind = 0, float grav = 0.0f);
        void update(float dt);
        void clear();
    };

    struct Save {
        int coins = 60;
        qint64 flaps = 0;
        int crashes = 0, games = 0;
        qint64 pipes = 0;
        int coinsCollected = 0, best = 0, hardBest = 0, bought = 0;
        int stageBest[3] = {0, 0, 0};
        int bird = 0, hat = 0, trail = 0, stage = 0, diff = 1;
        bool sfxOn = true, musicOn = true;
        float sfxVol = 1.0f, musicVol = 0.7f;
        bool haptics = true, shake = true, fps = false;
        int crt = 0;
        bool grid = false;
        float specAlpha = 0.22f;
        int gems = 5;
        bool leftHand = false, showEmotes = true, autoRevive = false;
        bool flashFx = true;
        int wxFx = 2;
        bool wxSound = true;
        quint32 ownedBirds = 1, ownedHats = 1, ownedTrails = 1;
        quint32 stagesPlayed = 0, trophyMask = 0;
        QString names[10];
        int scores[10]{};
        QString lastName = QStringLiteral("AAA");
        QString playerName;
        int playerTag = 0;
        int lvlStars[10]{};
        qint64 lastGiftDay = 0;
        int giftStreak = 0;
    };

    struct TrophyDef {
        const char* name;
        const char* desc;
        int reward;
        int target;
    };

    struct MBtn {
        QString label;
        BtnStyle style;
        std::function<void()> action;
    };

    struct Modal {
        QString title;
        QStringList lines;
        std::function<void(QPainter&, float, float, float)> art;
        QList<MBtn> btns;
        quint32 tint = Pal::YELLOW;
    };

    struct Toast {
        QString msg;
        QString sub;
        int kind = 0;
    };

    struct FloatingEmoji {
        int kind = 0;
        float x = 0.0f, y = 0.0f, vx = 0.0f, vy = 0.0f;
        float life = 0.0f, maxLife = 1.0f, size = 20.0f;
        float wobbleFreq = 3.0f, wobbleAmp = 10.0f, birthT = 0.0f;
    };

    // Widget IDs (matching Kotlin IDs)
    static constexpr int ID_BACK = 1;
    static constexpr int ID_PLAY = 2;
    static constexpr int ID_GEAR = 3;
    static constexpr int ID_HELP = 4;
    static constexpr int ID_SND = 5;
    static constexpr int ID_TILE = 6;
    static constexpr int ID_INFO = 12;
    static constexpr int ID_SHOP_TAB = 20;
    static constexpr int ID_SHOP_ACT = 30;
    static constexpr int ID_STG_DIFF = 40;
    static constexpr int ID_STG_PLAY = 44;
    static constexpr int ID_STG_CARD = 50;
    static constexpr int ID_STATS_TAB = 60;
    static constexpr int ID_SHOP_CARD = 100;
    static constexpr int ID_OPT = 200;
    static constexpr int ID_MODAL = 400;
    static constexpr int ID_PAUSE = 500;
    static constexpr int ID_PM = 510;
    static constexpr int ID_GO = 530;
    static constexpr int ID_NAME = 540;
    static constexpr int ID_HOW = 560;
    static constexpr int ID_READY = 570;
    static constexpr int ID_LAN_BTN = 700;
    static constexpr int ID_LAN_TAB = 702;
    static constexpr int ID_LAN_START = 705;
    static constexpr int ID_LAN_CONN = 706;
    static constexpr int ID_LAN_DISC = 707;
    static constexpr int ID_LAN_KEYPAD = 730;
    static constexpr int ID_LB = 1100;
    static constexpr int ID_LVL = 1200;
    static constexpr int ID_LVL_END = 1230;
    static constexpr int ID_LAN_HOSTROW = 1260;
    static constexpr int ID_EMOTE = 1280;
    static constexpr int ID_LAN_RETRY = 1290;
    static constexpr int ID_MENU_LEVELS = 1295;
    static constexpr int ID_LAN_BKSP = 1297;
    static constexpr int ID_RM = 1300;
    static constexpr int ID_SPEC_PREV = 1350;
    static constexpr int ID_SPEC_NEXT = 1351;
    static constexpr int ID_AUTOREV = 1352;
    static constexpr int ID_REVIVE = 1353;
    static constexpr int ID_GEMPILL = 1354;
    static constexpr int ID_OPT_TAB = 1420;
    static constexpr int ID_KEY = 1500;
    static constexpr int ID_NAME_DICE = 1541;
    static constexpr int ID_PROFILE_BTN = 1542;
    static constexpr int ID_VIG = 1550;

    static constexpr float LOADING_SECONDS = 5.0f;
    static constexpr float GRAVITY = 560.0f;
    static constexpr float MAX_FALL = 285.0f;
    static constexpr float BIRD_UNIT = 2.0f;
    static constexpr float COIN_UNIT = 0.8f;
    static constexpr float FAKE_TRIGGER = 84.0f;
    static constexpr int   FAKE_ALPHA = 175;
    static constexpr float MP_TIME = 60.0f;
    static constexpr int   REVIVE_COST = 3;
    static constexpr int   REVIVE_MAX = 2;
    static constexpr int   GEM_PRICE = 80;
    static constexpr float MP_X = 96.0f;

    // Lifecycle & update
    void update(float dt);
    void updateMetrics();
    void loadSave();
    void saveAll();
    void resetSave();
    void applyAudio();
    void haptic(int ms);
    void setupWeather();

    // Helpers
    float dp(float v) const { return ui.dp(v); }
    int rndInt(int a, int b);
    float rndF(float a, float b);
    static quint32 withAlpha(quint32 c, float a);
    static QColor argbCol(quint32 c);
    QRectF rc(float l, float t0, float r, float b) const { return QRectF(l, t0, r - l, b - t0); }
    void toast(const QString& msg, const QString& sub = QString(), int kind = 0);
    void updateToast(float dt);
    void go(Scr s);
    void goBack();
    void handleBack();
    void showModal(const QString& title, const QStringList& lines,
                   std::function<void(QPainter&, float, float, float)> art,
                   const QList<MBtn>& btns, quint32 tint = Pal::YELLOW);
    void runModalBtn(int idx);
    void burst(QVector<Particle>& pool, int& nextIdx, float x, float y, int n, quint32 col,
               float speed, float size = 3.0f, float grav = 220.0f);
    void spawnTrail(PartPool& pool, int trail, float x, float y, float u, float vxBack);
    void updateTrailWorld(float dt, float speed);
    void updateUiTrail(int trail, float x, float y, float u, float vxBack);
    void spawnFloatingEmoji(int kind);
    void drawFloatingEmojis(QPainter& p);

    // Gameplay rules
    float hitHalfFor(int skin) const;
    float hitHalf() const { return hitHalfFor(sv.bird); }
    float pipeSpeed() const;
    void buildPlayConfig(int kind);
    void diffAdjust(int d);
    void startLevel(int i);
    void startRun();
    void spawnPipe(float x);
    void flap();
    void stepPlay(float h);
    void levelComplete();
    void crash();
    void stepDying(float h);
    void finishRun();
    void checkDailyGift();
    int totalStars() const;
    bool levelUnlocked(int i) const;
    void showLevelModal(int i);
    void commitName();
    void pauseGame();
    void startCountdown();
    int trophyProgress(int i) const;
    int levelsCleared() const;
    bool trophyEarned(int i) const;
    void checkTrophies();
    int medalFor(int sc) const;

    // Shop rules
    int itemCount(int tab) const;
    QString itemName(int tab, int i) const;
    int itemPrice(int tab, int i) const;
    QString itemBlurb(int tab, int i) const;
    bool isOwned(int tab, int i) const;
    bool isEquipped(int tab, int i) const;
    void equip(int tab, int i);
    void askBuy(int tab, int i);
    void doBuy(int tab, int i);
    bool shopHasDeal() const;
    std::function<void(QPainter&, float, float, float)> itemArt(int tab, int i);

    // Profile & Weather
    QString playerName() const;
    QString genName();
    QString uniqueFor(int pid, const QString& want);
    QString ordinal(int n) const;
    QString playerTitle() const;
    void commitProfile();
    void typeKey(QChar ch);
    void resetWeather();
    int weatherMode() const;
    bool pipeSolid(const Pipe& p, float bx) const;
    bool fakeRoll();
    void updateFakePipes();

    // Gems & revive
    void openGemShop();
    void buyGems(int n);
    void awardMatchGems(int winner);
    bool reviveMe(bool autoRev);

    // Rendering infra & shared widgets
    void layout();
    void buildOverlays();
    void drawGridBackdrop(QPainter& p);
    void drawCrt(QPainter& p);
    void drawParts(QPainter& p, const PartPool& pool, float dev);
    int wingFrame() const;
    void drawOrb(QPainter& p, const Orb& o);
    void drawWorld(QPainter& p, bool withPipes, bool withBird);
    void drawWeatherBadge(QPainter& p);
    void drawWxIcon(QPainter& p, int kind, float cx, float cy, float s, quint32 col);
    void drawEmoji(QPainter& p, int kind, float cx, float cy, float r, float alpha = 1.0f);
    QRectF pauseBtnRect() const;
    QRectF readyBtnRect() const;
    float panelW() const;
    QRectF emoteArea() const;
    QRectF specCardRect() const;
    void drawVignette(QPainter& p, float a);
    void drawHud(QPainter& p, int button);
    float coinPill(QPainter& p, float x, float y, float h, bool alignRight);
    float gemPill(QPainter& p, float x, float y, float h, bool alignRight, bool tappable);
    float header(QPainter& p, const QString& title, bool coins = true);
    void drawBrackets(QPainter& p, const QRectF& r, quint32 color, float pulse);
    void noIcon(QPainter& p, float cx, float cy, float size);
    void drawTrailIcon(QPainter& p, int trail, float cx, float cy, float size);
    void drawItemIcon(QPainter& p, int tab, int i, float cx, float cy, float size, bool dim);
    void drawModal(QPainter& p);
    void drawToast(QPainter& p);
    void render(QPainter& p);

    // Screens (src/gamewidget_screens.cpp)
    void drawLoading(QPainter& p);
    bool tile(QPainter& p, int id, const QRectF& r, Ic ic, const QString& label, const BtnStyle& st, bool badge);
    void drawMenu(QPainter& p);
    void drawShop(QPainter& p);
    void drawShopPreview(QPainter& p, const QRectF& pv);
    void drawShopAction(QPainter& p, const QRectF& act);
    void drawShopGrid(QPainter& p, const QRectF& right);
    void drawShopCard(QPainter& p, int i, const QRectF& r);
    void drawStages(QPainter& p);
    void drawStageCard(QPainter& p, int i, const QRectF& card, float dist, float spacing);
    void drawStats(QPainter& p);
    void drawStatTiles(QPainter& p, const QRectF& view);
    void drawTrophyList(QPainter& p, const QRectF& view);
    void drawScores(QPainter& p);
    void drawOptions(QPainter& p);
    void drawHowTo(QPainter& p);
    void drawHowDemo(QPainter& p, int page, const QRectF& demo);
    void drawCredits(QPainter& p);
    void drawReady(QPainter& p);
    void drawCountdown(QPainter& p);
    void drawPause(QPainter& p);
    void drawNameEntry(QPainter& p);
    void drawGameOver(QPainter& p);
    void drawJungle(QPainter& p, float off);
    void drawLevels(QPainter& p);
    void drawLevelEnd(QPainter& p);
    void drawProfile(QPainter& p);

    // LAN Multiplayer (src/gamewidget_lan.cpp)
    int myPid() const;
    BirdPlayer* birdById(int id);
    const BirdPlayer* birdById(int id) const;
    BirdPlayer* localBird();
    quint32 playerColor(int id) const;
    void handleNetworkMessages();
    void sendMyProfile();
    void sendRoster();
    void sendLanInit();
    static double r1(float v);
    void broadcastLanState(int phase);
    void applyLanState(const QJsonObject& msg);
    void syncPipes(const QJsonArray& arr);
    void syncCoins(const QJsonArray& arr);
    void sendMyBird();
    void sendEmote(int i);
    void resetMpBird(BirdPlayer& b);
    void resetMpWorld();
    void startMpCountdown();
    void startLanMatch();
    void mpHover(float dt);
    void mpWorldStep(float h);
    void mpFlap(BirdPlayer& b);
    void stepMpLocal(float h);
    void updateMpPlay(float dt);
    void mpCheckEnd();
    void endMpMatch(int winner);
    void finishMpLocal();
    QString nameOf(int id) const;
    void rmClear();
    void sendRmAck();
    void requestRematch();
    void hostBeginRematch(int by);
    void hostRematchAnswer(int pid, bool ok);
    void hostCheckRematch();
    void rematchCancel(const QString& why);
    void rematchAnswer(bool ok);
    void drawRematchPanel(QPainter& p);
    QList<BirdPlayer*> rankedBirds();
    BirdPlayer* specTarget();
    int specPos(const BirdPlayer* sp) const;
    void drawMpBirds(QPainter& p);
    void drawMpLabels(QPainter& p);
    void drawSpectatePanel(QPainter& p, BirdPlayer* sp);
    void drawEmotes(QPainter& p);
    void lobbyEnter();
    void startHosting();
    void startBrowsing();
    void leaveLanFully();
    void showLeaveMatchModal();
    void joinByCode(const QString& code);
    QStringList lobbyLines(const GameConfig& x) const;
    void drawCinemaBackdrop(QPainter& p, const QRectF& a);
    void drawHeadGear(QPainter& p, int kind, float cx, float cy, float px);
    void drawPopcorn(QPainter& p, float cx, float top, float w, float h);
    void drawSeat(QPainter& p, int idx, float cx, float top, float w, float h, float tagW, float tagH,
                  const RosterEntry* e, bool broken, int youId);
    void drawTheater(QPainter& p, const QRectF& a, int seats, int youId);
    void drawCinemaPanel(QPainter& p, const QRectF& r, int seats, int youId, const QString& code);
    void drawPlayerRoster(QPainter& p, const QRectF& rightR, float reserveBottom = -1.0f);
    void drawLanLobby(QPainter& p);
    void drawHostLobby(QPainter& p, const QRectF& leftR, const QRectF& centerR, const QRectF& rightR);
    void drawJoinLobby(QPainter& p, const QRectF& leftR, const QRectF& rightR);
    void drawClientLobby(QPainter& p, const QRectF& leftR, const QRectF& centerR, const QRectF& rightR);
    void drawMpGameOver(QPainter& p);

    // State
    QSettings prefs;
    Ui ui;
    AudioEngine audio;
    Save sv;
    Weather weather;
    LanNetwork lanNetwork;

    QTimer frameTimer;
    QElapsedTimer clock;
    qint64 lastNs = 0;

    Scr scr = Scr::Loading;
    Scr prevScr = Scr::Menu;
    float screenT = 0.0f;
    float t = 0.0f;
    float lastDt = 0.016f;
    float scroll = 0.0f;

    int W = 960, H = 540;
    float insL = 0.0f, insT = 0.0f, insR = 0.0f, insB = 0.0f;
    float k = 2.0f;
    float worldW = 480.0f;
    QRectF content;

    QPixmap splash;
    float assetProgress = 0.0f;
    float loadT = 0.0f;
    bool loadStarted = false;

    int extraFlaps = 0;
    bool backReq = false;
    float backExitArmed = 0.0f;

    QVector<Pipe> pipes;
    QVector<CoinItem> coinsL;
    QVector<Orb> orbs;
    PartPool worldParts{220};
    PartPool uiParts{120};
    float birdY = 120.0f, birdVy = 0.0f, birdAngle = 0.0f, birdX = 96.0f;
    float wingT = 0.0f, wingBoost = 0.0f;
    int score = 0, prevBest = 0, runCoins = 0;
    float lastGapY = 120.0f;
    bool landed = false;
    float landT = 0.0f, shake = 0.0f, flash = 0.0f, scorePop = 0.0f, trailT = 0.0f;
    int nameRank = -1, highlightRank = -1;
    char initials[3] = {'A', 'A', 'A'};
    int namePos = 0;
    bool newBest = false;
    float cdT = 0.0f;
    int cdLast = 4;
    float bestBannerT = 0.0f;

    GameConfig cfg, pc, remoteCfg;
    QVector<BirdPlayer> birds;
    QHash<int, PeerProfile> peerProfiles;
    QVector<RosterEntry> mpRoster;
    int rosterMax = 2;
    bool isLanMatch = false;
    int lanWinner = -1, teamScore = 0;
    float lanSnapshotTimer = 0.0f, mpBirdTimer = 0.0f, mpSpeed = 120.0f, mpSpawnW = 480.0f;
    int mpStage = 0, lanTab = 0;
    QString hostErr, joinCode, joinInfo;
    bool codeAutoTried = false;
    Scroller lanHostScroll{false};

    int playMode = 0, curLevel = 0, worldStage = 0, runGoal = 0, coinChance = 65;
    float runMove = 0.0f, playT = 0.0f;
    int nextPipeId = 1, nextCoinId = 1;
    bool shieldOn = false;
    float slowT = 0.0f, magnetT = 0.0f, invulnT = 0.0f;
    int combo = 0;
    QString popText;
    float popT = 0.0f;
    int lvlCoinSpawn = 0, lvlCoinTaken = 0;
    bool levelWon = false;
    int lvlStarsGot = 0, lvlReward = 0;
    Scroller lvlScroll{true};
    bool jumpLevels = false;

    bool hasModal = false;
    Modal modal;
    float modalT = 0.0f;
    std::deque<Toast> toasts;
    bool hasToast = false;
    Toast toastCur;
    float toastT = 0.0f;

    int shopTab = 0;
    int pvSel[3] = {0, 0, 0};
    float shopShake = 0.0f;
    float burstPreview = 0.0f;
    int statsTab = 0;
    float fpsAcc = 0.0f;
    int fpsCnt = 0, fpsShow = 0;
    quint32 rngState = 1u;

    Scroller shopScroll{false};
    Scroller stageScroll{true, 1.0f};
    Scroller statsScroll{false};
    Scroller scoresScroll{false};
    Scroller optScroll{false};
    Scroller howScroll{true, 1.0f};
    Scroller creditsScroll{false};
    int howPage = 0;
    bool jumpStage = false, jumpHow = false;

    int specIdx = 0;
    bool lastWasFake = false;
    float mpTimeLeft = MP_TIME;
    QString sessionName;
    int revivesUsed = 0;
    float autoRevT = 0.0f, emoteCd = 0.0f;
    int optTab = 0;
    bool optSeed = true, sliderTouched = false;
    float respawnT = 0.0f, deathY = 112.0f;
    float uiTrailT = 0.0f;

    // Rematch
    int rmBy = -1, rmN = 0, rmNeed = 2;
    float rmT = 0.0f, rmSlide = 0.0f;
    bool rmMine = false;
    QSet<int> rmAccepted;

    // Cinema lobby anim
    float seatPop[8]{};
    bool seatWas[8]{};
    int nameTs = 4;

    // Floating emojis
    QVector<FloatingEmoji> floatingEmojis;

    // Overlays cache
    bool overlaysReady = false;
    QBrush bgGradBrush;
    QBrush bgGridBrush;
    QBrush scanBrush[3];
    QBrush vigBrush[3];
    QBrush barBrush;
    float barH = 100.0f;
    QPainterPath cornerPath;
    QBrush pixGridBrush;
    QBrush specVigBrush;
    int specVigW = 0, specVigH = 0;
    QBrush jungleGradBrush;
    int jungleGradH = 0;
    QPixmap pipeScratch;
};
