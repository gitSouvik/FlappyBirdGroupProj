#include "gamewidget.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QPainterPath>
#include <QPen>
#include <algorithm>
#include <cmath>

#include "gem.h"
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

struct SeatTone {
    quint32 main, light, dark, line;
};

constexpr SeatTone kToneOk     {0xFFB3182Fu, 0xFFD8304Cu, 0xFF7A0F22u, 0xFF3A0610u};
constexpr SeatTone kToneEmpty  {0xFF5E1426u, 0xFF76213Bu, 0xFF430C1Bu, 0xFF230610u};
constexpr SeatTone kToneBroken {0xFF4B3B40u, 0xFF5F4C52u, 0xFF352A2Eu, 0xFF1C1517u};
constexpr quint32 kCYellow = 0xFFFFD23Fu;
constexpr quint32 kCInk    = 0xFF2A1A00u;

float backOut(float x) {
    const float k = std::clamp(x, 0.0f, 1.0f) - 1.0f;
    return 1.0f + 2.7f * k * k * k + 1.7f * k * k;
}

int glassesKind(int id) { return (id * 3 + 1) % 4; }
bool hasPopcorn(int id) { return (id % 3) != 1; }

}  // namespace

// ============================================================================== Player helpers

int GameWidget::myPid() const {
    return lanNetwork.isHost ? 0 : lanNetwork.localPlayerId;
}

GameWidget::BirdPlayer* GameWidget::birdById(int id) {
    for (BirdPlayer& b : birds) if (b.id == id) return &b;
    return nullptr;
}

const GameWidget::BirdPlayer* GameWidget::birdById(int id) const {
    for (const BirdPlayer& b : birds) if (b.id == id) return &b;
    return nullptr;
}

GameWidget::BirdPlayer* GameWidget::localBird() {
    return birdById(myPid());
}

quint32 GameWidget::playerColor(int id) const {
    if (id == 0) return Pal::GREEN;
    if (id == 1) return Pal::CYAN;
    if (id == 2) return Pal::GOLD;
    return Pal::RED;
}

// ============================================================================== Network message handling

void GameWidget::handleNetworkMessages() {
    const QList<QJsonObject> msgs = lanNetwork.pollMessages();
    for (const QJsonObject& msg : msgs) {
        const QString type = msg.value(QStringLiteral("type")).toString();
        if (type == QLatin1String("_joined")) {
            const int id = msg.value(QStringLiteral("_peerId")).toInt(-1);
            toast(QStringLiteral("PLAYER %1 JOINED").arg(id + 1), QString(), 1);
            audio.play(AudioEngine::Select);
            sendRoster();
        } else if (type == QLatin1String("_left")) {
            const int id = msg.value(QStringLiteral("_peerId")).toInt(-1);
            peerProfiles.remove(id);
            if (isLanMatch) {
                if (BirdPlayer* b = birdById(id)) {
                    if (b->alive) burst(worldParts.ps, worldParts.next, b->x, b->y, 14, 0xFFFFF080u, 140.0f);
                    b->alive = false;
                    b->lives = 0;
                    b->deadAt = t;
                }
            }
            toast(QStringLiteral("PLAYER %1 LEFT").arg(id + 1), QString(), 2);
            sendRoster();
            if (rmBy >= 0) {
                if (rmBy == id) rematchCancel(QStringLiteral("%1 LEFT").arg(nameOf(id)));
                else hostCheckRematch();
            }
        } else if (type == QLatin1String("_lost")) {
            const QString why = msg.value(QStringLiteral("reason")).toString(QStringLiteral("CONNECTION LOST"));
            isLanMatch = false;
            rmClear();
            mpRoster.clear();
            birds.clear();
            toast(why, lanNetwork.lastError.left(48), 2);
            if (scr != Scr::LanLobby && scr != Scr::Menu) go(Scr::LanLobby);
            else if (scr == Scr::LanLobby && lanTab == 1) startBrowsing();
        } else if (type == QLatin1String("welcome")) {
            if (!lanNetwork.isHost) {
                toast(QStringLiteral("JOINED AS PLAYER %1").arg(lanNetwork.localPlayerId + 1), QString(), 1);
                sendMyProfile();
            }
        } else if (type == QLatin1String("profile")) {
            if (lanNetwork.isHost) {
                const int pid = msg.value(QStringLiteral("_peerId")).toInt(-1);
                if (pid >= 1) {
                    const QString want = msg.value(QStringLiteral("name")).toString();
                    const QString nm = uniqueFor(pid, want);
                    PeerProfile prof;
                    prof.skin = msg.value(QStringLiteral("skin")).toInt(0);
                    prof.hat = msg.value(QStringLiteral("hat")).toInt(0);
                    prof.name = nm;
                    prof.ww = static_cast<float>(msg.value(QStringLiteral("ww")).toDouble(480.0));
                    peerProfiles.insert(pid, prof);
                    if (nm != want.trimmed().toUpper().left(10)) {
                        QJsonObject rn;
                        rn.insert(QStringLiteral("type"), QStringLiteral("rename"));
                        rn.insert(QStringLiteral("name"), nm);
                        lanNetwork.sendMessageToPeer(pid, rn);
                    }
                    sendRoster();
                }
            }
        } else if (type == QLatin1String("roster")) {
            if (!lanNetwork.isHost) {
                mpRoster.clear();
                const QJsonArray arr = msg.value(QStringLiteral("p")).toArray();
                for (const QJsonValue& v : arr) {
                    const QJsonObject o = v.toObject();
                    mpRoster.append({
                        o.value(QStringLiteral("id")).toInt(),
                        o.value(QStringLiteral("n")).toString(QStringLiteral("P")),
                        o.value(QStringLiteral("s")).toInt(),
                        o.value(QStringLiteral("h")).toInt()
                    });
                }
                if (msg.contains(QStringLiteral("cfg"))) {
                    remoteCfg.fromJson(msg.value(QStringLiteral("cfg")).toObject());
                }
                rosterMax = remoteCfg.mpPlayerCount;
            }
        } else if (type == QLatin1String("lan_init")) {
            if (!lanNetwork.isHost) {
                if (msg.contains(QStringLiteral("cfg"))) {
                    pc.fromJson(msg.value(QStringLiteral("cfg")).toObject());
                }
                mpStage = pc.mpStage;
                worldStage = mpStage;
                mpSpawnW = static_cast<float>(msg.value(QStringLiteral("ww")).toDouble(worldW));
                birds.clear();
                const int myId = lanNetwork.localPlayerId;
                const QJsonArray arr = msg.value(QStringLiteral("birds")).toArray();
                for (int i = 0; i < arr.size(); ++i) {
                    const QJsonObject o = arr[i].toObject();
                    const int id = o.value(QStringLiteral("id")).toInt(i);
                    BirdPlayer b;
                    b.id = id;
                    b.skin = (id == myId) ? sv.bird : o.value(QStringLiteral("skin")).toInt(0);
                    b.hat = (id == myId) ? sv.hat : o.value(QStringLiteral("hat")).toInt(0);
                    b.trail = (id == myId) ? sv.trail : 0;
                    b.name = o.value(QStringLiteral("name")).toString(QStringLiteral("P%1").arg(id + 1));
                    b.lives = pc.livesPerPlayer;
                    resetMpBird(b);
                    birds.append(b);
                }
                resetMpWorld();
                rmClear();
                isLanMatch = true;
                playMode = 0;
                audio.play(AudioEngine::Confirm);
                startMpCountdown();
            }
        } else if (type == QLatin1String("bird")) {
            if (lanNetwork.isHost && isLanMatch) {
                if (BirdPlayer* b = birdById(msg.value(QStringLiteral("_peerId")).toInt(-1))) {
                    b->targetY = static_cast<float>(msg.value(QStringLiteral("y")).toDouble(b->targetY));
                    b->vy = static_cast<float>(msg.value(QStringLiteral("vy")).toDouble(b->vy));
                    b->angle = static_cast<float>(msg.value(QStringLiteral("a")).toDouble(b->angle));
                    b->score = msg.value(QStringLiteral("sc")).toInt(b->score);
                    b->coins = msg.value(QStringLiteral("co")).toInt(b->coins);
                    b->lives = msg.value(QStringLiteral("lv")).toInt(b->lives);
                    const bool al = msg.value(QStringLiteral("al")).toInt(1) == 1;
                    if (b->alive && !al) {
                        burst(worldParts.ps, worldParts.next, b->x, b->targetY, 14, 0xFFFFF080u, 140.0f);
                        audio.play(AudioEngine::Hit);
                        b->deadAt = t;
                    }
                    b->alive = al;
                    b->invulnTimer = static_cast<float>(msg.value(QStringLiteral("inv")).toDouble(0.0));
                    const int fl = msg.value(QStringLiteral("fl")).toInt(b->lastFl);
                    if (fl != b->lastFl) { b->lastFl = fl; b->wingBoost = 22.0f; }
                }
            }
        } else if (type == QLatin1String("state")) {
            if (!lanNetwork.isHost && isLanMatch) applyLanState(msg);
        } else if (type == QLatin1String("rename")) {
            if (!lanNetwork.isHost) {
                sessionName = msg.value(QStringLiteral("name")).toString().left(10);
                if (!sessionName.isEmpty()) {
                    toast(QStringLiteral("NAME ALREADY TAKEN"), QStringLiteral("YOU ARE NOW %1").arg(sessionName), 1);
                }
            }
        } else if (type == QLatin1String("wx")) {
            if (!lanNetwork.isHost && isLanMatch) {
                weather.begin(msg.value(QStringLiteral("k")).toInt(0),
                              msg.value(QStringLiteral("d")).toInt(1),
                              static_cast<float>(msg.value(QStringLiteral("n")).toDouble(12.0)));
            }
        } else if (type == QLatin1String("bolt")) {
            if (!lanNetwork.isHost && isLanMatch) {
                weather.strike(static_cast<float>(msg.value(QStringLiteral("x")).toDouble(0.5)));
            }
        } else if (type == QLatin1String("coin")) {
            if (lanNetwork.isHost) {
                const int id = msg.value(QStringLiteral("id")).toInt(-1);
                for (CoinItem& cn : coinsL) if (cn.id == id) cn.taken = true;
            }
        } else if (type == QLatin1String("emote")) {
            const int id = msg.value(QStringLiteral("id")).toInt(-1);
            bool ok = false;
            const int idx = msg.value(QStringLiteral("e")).toString().toInt(&ok);
            if (id != myPid() && ok && idx >= 0 && idx < 5) spawnFloatingEmoji(idx);
            if (lanNetwork.isHost) lanNetwork.sendMessage(msg);
        } else if (type == QLatin1String("rematch_req")) {
            if (lanNetwork.isHost) {
                const int pid = msg.value(QStringLiteral("_peerId")).toInt(-1);
                if (pid >= 1) {
                    if (scr == Scr::GameOver && isLanMatch) hostBeginRematch(pid);
                    else toast(QStringLiteral("%1 WANTS A REMATCH").arg(nameOf(pid)), QStringLiteral("START A NEW MATCH FROM THE LOBBY"), 1);
                }
            } else {
                const int id = msg.value(QStringLiteral("id")).toInt(-1);
                if (id >= 0) {
                    rmBy = id; rmT = 10.0f; rmMine = (id == myPid()); rmN = 1; rmNeed = std::max(2, static_cast<int>(birds.size()));
                    if (id != myPid()) audio.play(AudioEngine::Select);
                }
            }
        } else if (type == QLatin1String("rematch_resp")) {
            if (lanNetwork.isHost) {
                hostRematchAnswer(msg.value(QStringLiteral("_peerId")).toInt(-1), msg.value(QStringLiteral("ok")).toInt(0) == 1);
            }
        } else if (type == QLatin1String("rematch_ack")) {
            if (!lanNetwork.isHost) {
                rmN = msg.value(QStringLiteral("n")).toInt(rmN);
                rmNeed = msg.value(QStringLiteral("need")).toInt(rmNeed);
            }
        } else if (type == QLatin1String("rematch_cancel")) {
            if (!lanNetwork.isHost) {
                toast(msg.value(QStringLiteral("why")).toString(QStringLiteral("REMATCH CANCELLED")), QString(), 2);
                rmClear();
            }
        } else if (type == QLatin1String("input")) {
            if (lanNetwork.isHost && msg.value(QStringLiteral("action")).toString() == QLatin1String("restart")) {
                toast(QStringLiteral("PLAYER %1 WANTS A REMATCH").arg(msg.value(QStringLiteral("_peerId")).toInt(1) + 1), QString(), 1);
            }
        } else if (type == QLatin1String("reject")) {
            toast(msg.value(QStringLiteral("reason")).toString(QStringLiteral("HOST REJECTED")), QString(), 2);
            lanNetwork.disconnectAll();
            mpRoster.clear();
            if (lanTab == 1) lanNetwork.startListen();
        }
    }
}

void GameWidget::sendMyProfile() {
    QJsonObject prof;
    prof.insert(QStringLiteral("type"), QStringLiteral("profile"));
    prof.insert(QStringLiteral("skin"), sv.bird);
    prof.insert(QStringLiteral("hat"), sv.hat);
    prof.insert(QStringLiteral("name"), sessionName.isEmpty() ? playerName() : sessionName);
    prof.insert(QStringLiteral("ww"), static_cast<double>(worldW));
    lanNetwork.sendMessage(prof);
}

void GameWidget::sendRoster() {
    if (!lanNetwork.isHost) return;
    mpRoster.clear();
    mpRoster.append({0, playerName(), sv.bird, sv.hat});
    for (int pid : lanNetwork.connectedPeerIds()) {
        if (peerProfiles.contains(pid)) {
            const PeerProfile& p = peerProfiles[pid];
            mpRoster.append({pid, p.name, p.skin, p.hat});
        } else {
            mpRoster.append({pid, QStringLiteral("P%1").arg(pid + 1), 0, 0});
        }
    }
    rosterMax = cfg.mpPlayerCount;
    lanNetwork.updateBeacon(playerName(), lanNetwork.peerCount() + 1);

    QJsonObject m;
    m.insert(QStringLiteral("type"), QStringLiteral("roster"));
    QJsonArray arr;
    for (const RosterEntry& e : mpRoster) {
        QJsonObject o;
        o.insert(QStringLiteral("id"), e.id);
        o.insert(QStringLiteral("n"), e.name);
        o.insert(QStringLiteral("s"), e.skin);
        o.insert(QStringLiteral("h"), e.hat);
        arr.append(o);
    }
    m.insert(QStringLiteral("p"), arr);
    m.insert(QStringLiteral("cfg"), cfg.toJson());
    lanNetwork.sendMessage(m);
}

void GameWidget::sendLanInit() {
    QJsonObject init;
    init.insert(QStringLiteral("type"), QStringLiteral("lan_init"));
    init.insert(QStringLiteral("cfg"), pc.toJson());
    init.insert(QStringLiteral("ww"), static_cast<double>(mpSpawnW));
    QJsonArray arr;
    for (const BirdPlayer& b : birds) {
        QJsonObject o;
        o.insert(QStringLiteral("id"), b.id);
        o.insert(QStringLiteral("skin"), b.skin);
        o.insert(QStringLiteral("hat"), b.hat);
        o.insert(QStringLiteral("name"), b.name);
        arr.append(o);
    }
    init.insert(QStringLiteral("birds"), arr);
    lanNetwork.sendMessage(init);
}

double GameWidget::r1(float v) {
    return std::round(v * 10.0f) / 10.0;
}

void GameWidget::broadcastLanState(int phase) {
    if (!lanNetwork.isHost || !isLanMatch) return;
    QJsonObject m;
    m.insert(QStringLiteral("type"), QStringLiteral("state"));
    m.insert(QStringLiteral("ph"), phase);
    m.insert(QStringLiteral("sp"), static_cast<double>(mpSpeed));
    m.insert(QStringLiteral("ts"), teamScore);
    m.insert(QStringLiteral("w"), lanWinner);
    m.insert(QStringLiteral("tm"), static_cast<double>(mpTimeLeft));

    QJsonArray bArr;
    for (const BirdPlayer& b : birds) {
        QJsonArray a;
        a.append(b.id);
        a.append(r1(b.id == 0 ? b.y : b.targetY));
        a.append(r1(b.vy));
        a.append(r1(b.angle));
        a.append(b.score);
        a.append(b.lives);
        a.append(b.alive ? 1 : 0);
        a.append(r1(b.invulnTimer));
        a.append(b.fl);
        a.append(b.coins);
        bArr.append(a);
    }
    m.insert(QStringLiteral("b"), bArr);

    QJsonArray pa;
    for (const Pipe& p : pipes) {
        pa.append(p.id); pa.append(r1(p.x)); pa.append(r1(p.gapY)); pa.append(p.fake ? 1 : 0);
    }
    m.insert(QStringLiteral("p"), pa);

    QJsonArray ca;
    for (const CoinItem& cn : coinsL) {
        ca.append(cn.id); ca.append(r1(cn.x)); ca.append(r1(cn.y)); ca.append(cn.taken ? 1 : 0);
    }
    m.insert(QStringLiteral("c"), ca);
    lanNetwork.sendMessage(m, phase == 1);
}

void GameWidget::applyLanState(const QJsonObject& msg) {
    mpSpeed = static_cast<float>(msg.value(QStringLiteral("sp")).toDouble(mpSpeed));
    teamScore = msg.value(QStringLiteral("ts")).toInt(teamScore);
    mpTimeLeft = static_cast<float>(msg.value(QStringLiteral("tm")).toDouble(mpTimeLeft));
    const int myId = lanNetwork.localPlayerId;

    const QJsonArray bArr = msg.value(QStringLiteral("b")).toArray();
    for (const QJsonValue& v : bArr) {
        const QJsonArray a = v.toArray();
        if (a.size() < 9) continue;
        const int id = a[0].toInt();
        if (id == myId) continue;
        BirdPlayer* b = birdById(id);
        if (!b) continue;
        b->targetY = static_cast<float>(a[1].toDouble());
        b->vy = static_cast<float>(a[2].toDouble());
        b->angle = static_cast<float>(a[3].toDouble());
        b->score = a[4].toInt();
        b->lives = a[5].toInt();
        const bool al = a[6].toInt() == 1;
        if (b->alive && !al) {
            burst(worldParts.ps, worldParts.next, b->x, b->y, 14, 0xFFFFF080u, 140.0f);
            audio.play(AudioEngine::Hit);
        }
        b->alive = al;
        b->invulnTimer = static_cast<float>(a[7].toDouble());
        const int fl = a[8].toInt();
        if (a.size() >= 10) b->coins = a[9].toInt(b->coins);
        if (fl != b->lastFl) { b->lastFl = fl; b->wingBoost = 22.0f; }
    }
    if (msg.contains(QStringLiteral("p"))) syncPipes(msg.value(QStringLiteral("p")).toArray());
    if (msg.contains(QStringLiteral("c"))) syncCoins(msg.value(QStringLiteral("c")).toArray());
    if (msg.value(QStringLiteral("ph")).toInt(1) == 3 && scr != Scr::GameOver) {
        lanWinner = msg.value(QStringLiteral("w")).toInt(-1);
        finishMpLocal();
    }
}

void GameWidget::syncPipes(const QJsonArray& arr) {
    QVector<int> seen;
    for (int i = 0; i + 3 < arr.size(); i += 4) {
        const int id = arr[i].toInt();
        const float x = static_cast<float>(arr[i + 1].toDouble());
        const float gy = static_cast<float>(arr[i + 2].toDouble());
        const bool fk = arr[i + 3].toInt() == 1;
        seen.append(id);
        Pipe* found = nullptr;
        for (Pipe& p : pipes) if (p.id == id) { found = &p; break; }
        if (!found) {
            Pipe np;
            np.x = x; np.gapY = gy; np.id = id; np.baseY = gy; np.fake = fk;
            pipes.append(np);
        } else {
            const float e = x - found->x;
            found->x = (std::abs(e) > 14.0f) ? x : (found->x + e * 0.25f);
            found->gapY = gy;
            found->fake = fk;
        }
    }
    for (int j = 0; j < pipes.size();) {
        if (seen.contains(pipes[j].id)) ++j;
        else pipes.removeAt(j);
    }
}

void GameWidget::syncCoins(const QJsonArray& arr) {
    QVector<int> seen;
    for (int i = 0; i + 3 < arr.size(); i += 4) {
        const int id = arr[i].toInt();
        const float x = static_cast<float>(arr[i + 1].toDouble());
        const float y = static_cast<float>(arr[i + 2].toDouble());
        const bool tk = arr[i + 3].toInt() == 1;
        seen.append(id);
        CoinItem* found = nullptr;
        for (CoinItem& cn : coinsL) if (cn.id == id) { found = &cn; break; }
        if (!found) {
            CoinItem nc;
            nc.x = x; nc.y = y; nc.id = id; nc.taken = tk;
            coinsL.append(nc);
        } else {
            const float e = x - found->x;
            found->x = (std::abs(e) > 14.0f) ? x : (found->x + e * 0.25f);
            found->y = y;
            if (tk) found->taken = true;
        }
    }
    for (int j = 0; j < coinsL.size();) {
        if (seen.contains(coinsL[j].id)) ++j;
        else coinsL.removeAt(j);
    }
}

void GameWidget::sendMyBird() {
    if (lanNetwork.isHost) return;
    const BirdPlayer* b = localBird();
    if (!b) return;
    QJsonObject m;
    m.insert(QStringLiteral("type"), QStringLiteral("bird"));
    m.insert(QStringLiteral("y"), r1(b->y));
    m.insert(QStringLiteral("vy"), r1(b->vy));
    m.insert(QStringLiteral("a"), r1(b->angle));
    m.insert(QStringLiteral("sc"), b->score);
    m.insert(QStringLiteral("lv"), b->lives);
    m.insert(QStringLiteral("co"), b->coins);
    m.insert(QStringLiteral("al"), b->alive ? 1 : 0);
    m.insert(QStringLiteral("inv"), r1(b->invulnTimer));
    m.insert(QStringLiteral("fl"), b->fl);
    lanNetwork.sendMessage(m, true);
}

void GameWidget::sendEmote(int i) {
    if (emoteCd > 0.0f) return;
    emoteCd = 0.3f;
    const QString txt = QString::number(std::clamp(i, 0, 4));
    if (BirdPlayer* me = localBird()) { me->emote = txt; me->emoteT = 2.2f; }
    spawnFloatingEmoji(i);
    QJsonObject m;
    m.insert(QStringLiteral("type"), QStringLiteral("emote"));
    m.insert(QStringLiteral("id"), myPid());
    m.insert(QStringLiteral("e"), txt);
    lanNetwork.sendMessage(m);
}

// ============================================================================== Match lifecycle & physics

void GameWidget::resetMpBird(BirdPlayer& b) {
    b.x = MP_X; b.y = 112.0f; b.vy = 0.0f; b.angle = 0.0f;
    b.targetY = 112.0f; b.score = 0; b.coins = 0; b.alive = true; b.invulnTimer = 0.0f;
    b.fl = 0; b.lastFl = 0; b.wingBoost = 0.0f; b.emote.clear(); b.emoteT = 0.0f; b.deadAt = 0.0f;
}

void GameWidget::resetMpWorld() {
    revivesUsed = 0; autoRevT = 0.0f;
    mpTimeLeft = MP_TIME;
    respawnT = 0.0f;
    resetWeather();
    pipes.clear(); coinsL.clear(); orbs.clear(); worldParts.clear();
    score = 0; teamScore = 0; lanWinner = -1;
    nextPipeId = 1; nextCoinId = 1;
    mpSpeed = pc.pipeSpeed; scroll = 0.0f;
    mpBirdTimer = 0.0f; lanSnapshotTimer = 0.0f;
    shake = 0.0f; flash = 0.0f; lastGapY = 130.0f;
    coinChance = 65; runMove = 0.0f; runGoal = 0;
}

void GameWidget::startMpCountdown() {
    go(Scr::Countdown);
    cdT = 3.0f;
    cdLast = 4;
}

void GameWidget::startLanMatch() {
    if (!lanNetwork.isHost) return;
    const QList<int> ids = lanNetwork.connectedPeerIds();
    if (ids.isEmpty()) {
        toast(QStringLiteral("NEED 2 PLAYERS"), QStringLiteral("WAIT FOR A FRIEND TO JOIN"), 2);
        return;
    }
    buildPlayConfig(2);
    mpStage = pc.mpStage;
    worldStage = mpStage;
    playMode = 0;
    isLanMatch = true;
    birds.clear();

    BirdPlayer me;
    me.id = 0; me.skin = sv.bird; me.hat = sv.hat; me.trail = sv.trail;
    me.name = playerName();
    me.lives = pc.livesPerPlayer;
    resetMpBird(me);
    birds.append(me);

    mpSpawnW = worldW;
    for (int pid : ids) {
        BirdPlayer b;
        b.id = pid;
        if (peerProfiles.contains(pid)) {
            const PeerProfile& prof = peerProfiles[pid];
            b.skin = prof.skin;
            b.hat = prof.hat;
            b.name = prof.name;
            mpSpawnW = std::max(mpSpawnW, prof.ww);
        } else {
            b.name = QStringLiteral("P%1").arg(pid + 1);
        }
        b.lives = pc.livesPerPlayer;
        resetMpBird(b);
        birds.append(b);
    }
    resetMpWorld();
    spawnPipe(mpSpawnW + 110.0f);
    sendLanInit();
    audio.play(AudioEngine::Confirm);
    startMpCountdown();
}

void GameWidget::mpHover(float dt) {
    for (BirdPlayer& b : birds) {
        b.x = MP_X;
        b.y = 112.0f + std::sin(t * 5.0f + b.id * 1.3f) * 5.0f;
        b.targetY = b.y;
        b.vy = 0.0f; b.angle = 0.0f;
        b.wingT += dt * 9.0f;
    }
}

void GameWidget::mpWorldStep(float h) {
    int top = 0;
    for (const BirdPlayer& b : birds) top = std::max(top, b.score);
    const float sp = (pc.pipeSpeed + std::min(top, 40) * 0.4f) * weather.speedMul();
    mpSpeed = sp;
    scroll += sp * h;
    for (Pipe& p : pipes) p.x -= sp * h;
    for (CoinItem& cn : coinsL) cn.x -= sp * h;
    if (pipes.isEmpty() || pipes.last().x <= mpSpawnW + 40.0f - pc.pipeSpacing) spawnPipe(mpSpawnW + 40.0f);
    while (!pipes.isEmpty() && pipes.first().x < -Stages::PIPE_W - 6.0f) pipes.removeFirst();
    while (!coinsL.isEmpty() && coinsL.first().x < -20.0f) coinsL.removeFirst();
}

void GameWidget::mpFlap(BirdPlayer& b) {
    const auto& sk = Sprites::skin(b.skin);
    b.vy = -(pc.flapStrength + (sk.flight - 7) * 4.5f);
    b.wingBoost = 22.0f;
    b.fl++;
    for (int i = 0; i < 3; ++i) {
        worldParts.spawn(b.x - 8.0f, b.y + 4.0f, rndF(-40.0f, 10.0f), rndF(-30.0f, 20.0f), 0.35f, 0xFFFFFFFFu, 2.4f);
    }
    sv.flaps++;
    audio.play(AudioEngine::Flap);
    haptic(5);
}

void GameWidget::stepMpLocal(float h) {
    BirdPlayer* b = localBird();
    if (!b || !b->alive) return;
    const float hb = hitHalfFor(b->skin);
    const float hx = hb + 2.0f;
    if (b->invulnTimer > 0.0f) b->invulnTimer -= h;
    if (respawnT > 0.0f) {
        respawnT -= h;
        b->vy = 0.0f; b->angle = 0.0f;
        for (Pipe& pp : pipes) if (!pp.scored && pp.x + Stages::PIPE_W * 0.5f < b->x) pp.scored = true;
        if (respawnT <= 0.0f) {
            respawnT = 0.0f;
            b->vy = -pc.flapStrength * 0.8f;
            audio.play(AudioEngine::Confirm);
        }
        return;
    }
    b->vy = std::min(pc.maxFallSpeed, b->vy + pc.gravity * weather.gravMul() * h);
    b->y += b->vy * h;
    b->angle = std::clamp(b->vy * 0.16f, -28.0f, 70.0f);
    bool hit = false;
    if (b->y - hb < 0.0f) { b->y = hb; if (b->vy < 0.0f) b->vy = 0.0f; }
    if (b->y + hb >= Stages::GROUND_Y) { b->y = Stages::GROUND_Y - hb; hit = true; }
    const float gap = pc.pipeGap;
    for (Pipe& pp : pipes) {
        if (!pp.scored && pp.x + Stages::PIPE_W * 0.5f < b->x) {
            pp.scored = true;
            ++b->score;
            scorePop = 1.0f;
            audio.play(AudioEngine::Score);
        }
        if (b->x + hx > pp.x + 2.0f && b->x - hx < pp.x + Stages::PIPE_W - 2.0f && pipeSolid(pp, b->x)) {
            if (b->y - hb < pp.gapY - gap * 0.5f || b->y + hb > pp.gapY + gap * 0.5f) hit = true;
        }
    }
    for (CoinItem& cn : coinsL) {
        if (!cn.taken && std::abs(cn.x - b->x) < hx + 6.5f && std::abs(cn.y - b->y) < hb + 7.0f) {
            cn.taken = true;
            ++sv.coins; ++sv.coinsCollected; ++b->coins;
            audio.play(AudioEngine::Coin);
            burst(worldParts.ps, worldParts.next, cn.x, cn.y, 9, 0xFFFFE050u, 80.0f, 2.6f, 120.0f);
            if (!lanNetwork.isHost) {
                QJsonObject m;
                m.insert(QStringLiteral("type"), QStringLiteral("coin"));
                m.insert(QStringLiteral("id"), cn.id);
                lanNetwork.sendMessage(m);
            }
        }
    }
    if (hit && b->invulnTimer <= 0.0f) {
        --b->lives;
        burst(worldParts.ps, worldParts.next, b->x, b->y, 16, 0xFFFFF080u, 140.0f);
        audio.play(AudioEngine::Hit);
        haptic(30);
        shake = 0.35f;
        if (b->lives > 0) {
            b->invulnTimer = 3.0f + pc.respawnInvulnSec;
            b->y = std::clamp(b->y, 24.0f, Stages::GROUND_Y - 50.0f);
            b->vy = 0.0f;
            respawnT = 3.0f;
        } else {
            deathY = b->y;
            b->alive = false;
            b->deadAt = t;
            specIdx = 0;
            toast(QStringLiteral("YOU ARE OUT!"), QStringLiteral("WATCH THE OTHERS - TAP TO SWITCH"), 2);
        }
    }
}

void GameWidget::updateMpPlay(float dt) {
    const bool host = lanNetwork.isHost;
    BirdPlayer* me = localBird();
    if (!hasModal && me && !me->alive && ui.pressedNow &&
        !pauseBtnRect().contains(ui.downX, ui.downY) && !emoteArea().contains(ui.downX, ui.downY) &&
        !specCardRect().contains(ui.downX, ui.downY)) {
        int aliveCount = 0;
        for (const BirdPlayer& b : birds) if (b.alive) ++aliveCount;
        if (aliveCount > 1) ++specIdx;
    }
    if (!hasModal && me && me->alive && respawnT <= 0.0f) {
        int n = extraFlaps;
        if (ui.pressedNow && !pauseBtnRect().contains(ui.downX, ui.downY) && !emoteArea().contains(ui.downX, ui.downY)) ++n;
        for (int i = 0; i < n; ++i) mpFlap(*me);
    }
    if (me && !me->alive && !hasModal) {
        if (sv.autoRevive && revivesUsed < REVIVE_MAX && sv.gems >= REVIVE_COST) {
            if (autoRevT <= 0.0f) autoRevT = 2.5f;
            autoRevT -= dt;
            if (autoRevT <= 0.0f) { autoRevT = 0.0f; reviveMe(true); }
        } else {
            autoRevT = 0.0f;
        }
    } else {
        autoRevT = 0.0f;
    }

    float rem = dt;
    while (rem > 0.0f && scr == Scr::Play) {
        const float h = std::min(rem, 1.0f / 120.0f);
        if (host) mpWorldStep(h);
        stepMpLocal(h);
        rem -= h;
    }
    if (scr != Scr::Play) return;
    if (!host) {
        scroll += mpSpeed * dt;
        for (Pipe& p : pipes) p.x -= mpSpeed * dt;
        for (CoinItem& cn : coinsL) cn.x -= mpSpeed * dt;
    }
    const float sm = std::min(1.0f, dt * 18.0f);
    for (BirdPlayer& b : birds) {
        b.wingT += dt * (9.0f + b.wingBoost);
        b.wingBoost = std::max(0.0f, b.wingBoost - dt * 70.0f);
        if (&b == me) continue;
        b.x = MP_X;
        b.y += (b.targetY - b.y) * sm;
    }
    if (me) { birdX = me->x; birdY = me->y; updateTrailWorld(dt, mpSpeed); }
    mpBirdTimer += dt;
    if (mpBirdTimer >= 0.033f) { mpBirdTimer = 0.0f; sendMyBird(); }
    if (host) {
        if (pc.winRule == 2) mpTimeLeft -= dt;
        mpCheckEnd();
        if (scr == Scr::Play) {
            lanSnapshotTimer += dt;
            if (lanSnapshotTimer >= 0.033f) { lanSnapshotTimer = 0.0f; broadcastLanState(1); }
        }
    }
}

void GameWidget::mpCheckEnd() {
    if (scr != Scr::Play) return;
    int topId = -1, top = -1, topCoins = -1;
    bool tie = false;
    int alive = 0, lastAlive = -1, sum = 0;
    for (const BirdPlayer& b : birds) {
        sum += b.score;
        if (b.score > top || (b.score == top && b.coins > topCoins)) {
            top = b.score; topCoins = b.coins; topId = b.id; tie = false;
        } else if (b.score == top && b.coins == topCoins) {
            tie = true;
        }
        if (b.alive) { ++alive; lastAlive = b.id; }
    }
    teamScore = sum;
    if (pc.mpMatchType == 0) {
        if (pc.mpTargetScore > 0 && top >= pc.mpTargetScore) { endMpMatch(topId); return; }
        if (pc.winRule == 2 && mpTimeLeft <= 0.0f) { endMpMatch(tie ? -1 : topId); return; }
        if (pc.winRule == 1 && birds.size() > 1 && alive <= 1) {
            endMpMatch(alive == 1 ? lastAlive : (tie ? -1 : topId));
            return;
        }
        if (alive == 0) {
            int w = -1, bs = -1, bc = -1;
            float bd = -1.0f;
            for (const BirdPlayer& b : birds) {
                if (b.score > bs || (b.score == bs && (b.coins > bc || (b.coins == bc && b.deadAt > bd)))) {
                    bs = b.score; bc = b.coins; bd = b.deadAt; w = b.id;
                }
            }
            endMpMatch(w);
        }
    } else {
        if (pc.mpTargetScore > 0 && sum >= pc.mpTargetScore) { endMpMatch(-1); return; }
        if (pc.winRule == 2 && mpTimeLeft <= 0.0f) { endMpMatch(-1); return; }
        if (alive == 0) endMpMatch(-1);
    }
}

void GameWidget::endMpMatch(int winner) {
    lanWinner = winner;
    awardMatchGems(winner);
    ++sv.games;
    audio.play(winner == myPid() ? AudioEngine::Trophy : AudioEngine::Hit);
    saveAll();
    go(Scr::GameOver);
    broadcastLanState(3);
}

void GameWidget::finishMpLocal() {
    awardMatchGems(lanWinner);
    ++sv.games;
    audio.play(lanWinner == myPid() ? AudioEngine::Trophy : AudioEngine::Hit);
    saveAll();
    go(Scr::GameOver);
}

// ============================================================================== Rematch

QString GameWidget::nameOf(int id) const {
    const BirdPlayer* b = birdById(id);
    return b ? b->name : QStringLiteral("PLAYER %1").arg(id + 1);
}

void GameWidget::rmClear() {
    rmBy = -1; rmT = 0.0f; rmMine = false; rmN = 0; rmAccepted.clear();
}

void GameWidget::sendRmAck() {
    QJsonObject m;
    m.insert(QStringLiteral("type"), QStringLiteral("rematch_ack"));
    m.insert(QStringLiteral("n"), rmN);
    m.insert(QStringLiteral("need"), rmNeed);
    lanNetwork.sendMessage(m);
}

void GameWidget::requestRematch() {
    if (rmBy >= 0 || !isLanMatch) return;
    if (lanNetwork.isHost) {
        hostBeginRematch(0);
    } else {
        QJsonObject m;
        m.insert(QStringLiteral("type"), QStringLiteral("rematch_req"));
        lanNetwork.sendMessage(m);
        rmBy = myPid(); rmT = 10.0f; rmMine = true; rmN = 1; rmNeed = std::max(2, static_cast<int>(birds.size()));
    }
}

void GameWidget::hostBeginRematch(int by) {
    if (!lanNetwork.isHost || rmBy >= 0) return;
    rmBy = by; rmT = 10.0f;
    rmAccepted.clear(); rmAccepted.insert(by);
    rmMine = (by == 0);
    QJsonObject m;
    m.insert(QStringLiteral("type"), QStringLiteral("rematch_req"));
    m.insert(QStringLiteral("id"), by);
    lanNetwork.sendMessage(m);
    if (by != 0) {
        toast(QStringLiteral("%1 WANTS A REMATCH").arg(nameOf(by)), QStringLiteral("ACCEPT IT ABOVE"), 1);
        audio.play(AudioEngine::Select);
    }
    hostCheckRematch();
}

void GameWidget::hostRematchAnswer(int pid, bool ok) {
    if (rmBy < 0 || pid < 0) return;
    if (!ok) { rematchCancel(QStringLiteral("%1 DECLINED").arg(nameOf(pid))); return; }
    rmAccepted.insert(pid);
    hostCheckRematch();
}

void GameWidget::hostCheckRematch() {
    rmN = rmAccepted.size();
    rmNeed = lanNetwork.peerCount() + 1;
    sendRmAck();
    if (rmN >= rmNeed) {
        rmClear();
        startLanMatch();
    }
}

void GameWidget::rematchCancel(const QString& why) {
    QJsonObject m;
    m.insert(QStringLiteral("type"), QStringLiteral("rematch_cancel"));
    m.insert(QStringLiteral("why"), why);
    lanNetwork.sendMessage(m);
    toast(why, QString(), 2);
    rmClear();
}

void GameWidget::rematchAnswer(bool ok) {
    if (rmBy < 0 || rmMine) return;
    rmMine = true;
    if (lanNetwork.isHost) {
        if (ok) { rmAccepted.insert(0); hostCheckRematch(); }
        else rematchCancel(QStringLiteral("HOST DECLINED"));
    } else {
        QJsonObject m;
        m.insert(QStringLiteral("type"), QStringLiteral("rematch_resp"));
        m.insert(QStringLiteral("ok"), ok ? 1 : 0);
        lanNetwork.sendMessage(m);
        if (!ok) rmClear();
    }
}

void GameWidget::drawRematchPanel(QPainter& p) {
    const bool show = (rmBy >= 0 && rmBy != myPid() && !rmMine);
    rmSlide += ((show ? 1.0f : 0.0f) - rmSlide) * std::min(1.0f, lastDt * 9.0f);
    if (rmSlide < 0.02f) return;
    const float e = Ease::outCubic(rmSlide);
    const float w = std::min(dp(260.0f), W * 0.85f);
    const float h = dp(136.0f);
    const float top = -h + (h + std::max(insT, dp(14.0f))) * e;
    const QRectF r(W * 0.5f - w * 0.5f, top, w, h);
    ui.glass(p, r, dp(14.0f), Pal::PANEL, Pal::GOLD);
    PixelFont::draw(p, QStringLiteral("REMATCH?"), static_cast<float>(r.center().x()), static_cast<float>(r.top()) + dp(8.0f), ui.ts(12.0f), Pal::GOLD);
    const QString who = QStringLiteral("%1 WANTS TO PLAY AGAIN").arg(nameOf(rmBy));
    PixelFont::draw(p, who, static_cast<float>(r.center().x()), static_cast<float>(r.top()) + dp(30.0f),
                    PixelFont::fit(who, w - dp(16.0f), ui.ts(8.0f)), Pal::WHITE);
    ui.progress(p, rc(static_cast<float>(r.left()) + dp(12.0f), static_cast<float>(r.top()) + dp(48.0f),
                      static_cast<float>(r.right()) - dp(12.0f), static_cast<float>(r.top()) + dp(58.0f)),
                std::clamp(rmT / 10.0f, 0.0f, 1.0f), rmT < 3.0f ? Pal::RED : Pal::YELLOW);
    PixelFont::draw(p, QStringLiteral("%1S").arg(static_cast<int>(std::ceil(rmT))), static_cast<float>(r.center().x()),
                    static_cast<float>(r.top()) + dp(62.0f), ui.ts(9.0f), Pal::GRAY);
    const float bw = (w - dp(36.0f)) * 0.5f;
    const float by = static_cast<float>(r.bottom()) - dp(46.0f);
    if (ui.button(p, ID_RM, rc(static_cast<float>(r.left()) + dp(12.0f), by, static_cast<float>(r.left()) + dp(12.0f) + bw, by + dp(36.0f)),
                  QStringLiteral("ACCEPT"), Styles::GREEN, static_cast<int>(Ic::CHECK), true, AudioEngine::Confirm)) {
        rematchAnswer(true);
    }
    if (ui.button(p, ID_RM + 1, rc(static_cast<float>(r.right()) - dp(12.0f) - bw, by, static_cast<float>(r.right()) - dp(12.0f), by + dp(36.0f)),
                  QStringLiteral("NO"), Styles::RED, static_cast<int>(Ic::CLOSE))) {
        rematchAnswer(false);
    }
}

// ============================================================================== Spectating & MP HUD

QList<GameWidget::BirdPlayer*> GameWidget::rankedBirds() {
    QList<BirdPlayer*> list;
    for (BirdPlayer& b : birds) list.append(&b);
    std::sort(list.begin(), list.end(), [](const BirdPlayer* a, const BirdPlayer* b) {
        if (a->score != b->score) return a->score > b->score;
        return a->coins > b->coins;
    });
    return list;
}

GameWidget::BirdPlayer* GameWidget::specTarget() {
    int n = 0;
    for (const BirdPlayer& b : birds) if (b.alive) ++n;
    if (n == 0) return nullptr;
    int q = ((specIdx % n) + n) % n;
    for (BirdPlayer& b : birds) {
        if (b.alive) { if (q == 0) return &b; --q; }
    }
    return nullptr;
}

int GameWidget::specPos(const BirdPlayer* sp) const {
    int n = 0;
    for (const BirdPlayer& b : birds) {
        if (!b.alive) continue;
        if (&b == sp) return n;
        ++n;
    }
    return 0;
}

void GameWidget::drawMpBirds(QPainter& p) {
    const int myId = myPid();
    const float sz = BIRD_UNIT * pc.birdSizeScale;
    const BirdPlayer* me = birdById(myId);
    const bool isSpectating = isLanMatch && me && !me->alive;
    const BirdPlayer* target = isSpectating ? specTarget() : nullptr;
    const int fadeAlpha = std::clamp(static_cast<int>(sv.specAlpha * 255.0f), 8, 255);

    for (const BirdPlayer& b : birds) {
        if (b.id == myId || !b.alive) continue;
        const int a = isSpectating
            ? ((target && b.id == target->id) ? 255 : fadeAlpha)
            : ((b.invulnTimer > 0.0f && (static_cast<int>(t * 10.0f) % 2 == 0)) ? 110 : 215);
        Sprites::drawBird(p, b.skin, b.hat, b.x, b.y, Sprites::wingSeq(static_cast<int>(b.wingT)), b.angle, sz, k, a);
    }

    auto drawArrow = [&](float ax, float ay, quint32 col) {
        QPainterPath path;
        path.moveTo(ax - 4.0f, ay - 5.0f);
        path.lineTo(ax + 4.0f, ay - 5.0f);
        path.lineTo(ax, ay);
        path.closeSubpath();
        p.fillPath(path, argbCol(col));
    };

    if (me && me->alive) {
        const int a = (me->invulnTimer > 0.0f && (static_cast<int>(t * 10.0f) % 2 == 0)) ? 140 : 255;
        Sprites::drawBird(p, me->skin, me->hat, me->x, me->y, Sprites::wingSeq(static_cast<int>(me->wingT)), me->angle, sz, k, a);
        const float ay = me->y - 20.0f * pc.birdSizeScale + std::sin(t * 8.0f) * 1.5f;
        drawArrow(me->x, ay, Pal::YELLOW);
    } else if (isSpectating && target) {
        const float ay = target->y - 20.0f * pc.birdSizeScale + std::sin(t * 8.0f) * 1.5f;
        drawArrow(target->x, ay, Pal::CYAN);
    }
}

void GameWidget::drawMpLabels(QPainter& p) {
    const int myId = myPid();
    const BirdPlayer* me0 = birdById(myId);
    const bool spec = me0 && !me0->alive;
    const BirdPlayer* tgt = spec ? specTarget() : nullptr;
    for (const BirdPlayer& b : birds) {
        if (!b.alive) continue;
        const float px = b.x * k;
        const float py = (b.y - 17.0f * pc.birdSizeScale) * k;
        const bool faded = spec && (!tgt || b.id != tgt->id);
        const bool me = (b.id == myId);
        const QString label = me ? QStringLiteral("YOU") : b.name;
        PixelFont::draw(p, label, px, py - dp(12.0f) - (me ? dp(8.0f) : 0.0f),
                        ui.ts(me ? 8.0f : 7.0f),
                        withAlpha(me ? Pal::YELLOW : playerColor(b.id), faded ? (sv.specAlpha + 0.1f) : 1.0f),
                        PixelFont::CENTER, !faded);
        if (me && respawnT > 0.0f) {
            PixelFont::drawOutlined(p, QString::number(static_cast<int>(std::ceil(respawnT))),
                                    px, py - dp(54.0f), ui.ts(28.0f), Pal::YELLOW, 0xFF402800u);
        }
    }
}

void GameWidget::drawSpectatePanel(QPainter& p, BirdPlayer* sp) {
    const QRectF pr = specCardRect();
    int alive = 0;
    for (const BirdPlayer& b : birds) if (b.alive) ++alive;
    const float pad = dp(8.0f);
    ui.glass(p, pr, dp(14.0f), 0xEE0B1240u, Pal::CYAN);

    const int hs = ui.ts(8.0f);
    const float ht = static_cast<float>(pr.top()) + dp(9.0f);
    PixelFont::draw(p, QStringLiteral("SPECTATING"), static_cast<float>(pr.left()) + pad, ht, hs, Pal::CYAN, PixelFont::LEFT, true);
    if (sp && alive > 0) {
        PixelFont::draw(p, QStringLiteral("%1/%2").arg(specPos(sp) + 1).arg(alive),
                        static_cast<float>(pr.right()) - pad, ht, hs, Pal::GRAY, PixelFont::RIGHT, false);
    }
    p.fillRect(QRectF(pr.left() + pad, ht + 7.0f * hs + dp(4.0f), pr.width() - pad * 2.0f, dp(1.0f)), QColor(255, 255, 255, 0x44));

    const float ny = static_cast<float>(pr.top()) + dp(28.0f);
    const float nh = dp(42.0f);
    const float aw = dp(24.0f), ah = dp(34.0f);
    const float ay0 = ny + (nh - ah) * 0.5f;
    const QRectF prevR(pr.left() + pad, ay0, aw, ah);
    const QRectF nextR(pr.right() - pad - aw, ay0, aw, ah);
    if (alive > 1) {
        if (ui.iconButton(p, ID_SPEC_PREV, prevR, Ic::BACK, Styles::DARK)) --specIdx;
        if (ui.iconButton(p, ID_SPEC_NEXT, nextR, Ic::CHEVRON, Styles::DARK)) ++specIdx;
    } else {
        ui.panel(p, prevR, dp(9.0f), 0x30182050u, 0x30506090u, dp(1.5f));
        ui.icon(p, Ic::BACK, static_cast<float>(prevR.center().x()), static_cast<float>(prevR.center().y()), ah * 0.5f, 0x40FFFFFFu);
        ui.panel(p, nextR, dp(9.0f), 0x30182050u, 0x30506090u, dp(1.5f));
        ui.icon(p, Ic::CHEVRON, static_cast<float>(nextR.center().x()), static_cast<float>(nextR.center().y()), ah * 0.5f, 0x40FFFFFFu);
    }
    const QRectF info(prevR.right() + dp(6.0f), ny, nextR.left() - dp(6.0f) - (prevR.right() + dp(6.0f)), nh);
    ui.panel(p, info, dp(9.0f), 0xCC0A1030u, sp ? playerColor(sp->id) : Pal::DIM, dp(1.5f));
    if (sp) {
        Sprites::drawBird(p, sp->skin, sp->hat, static_cast<float>(info.left()) + dp(19.0f),
                          static_cast<float>(info.center().y()), wingFrame(), 0.0f, dp(0.8f), 1.0f);
        const float tx = static_cast<float>(info.left()) + dp(36.0f);
        const float tw = static_cast<float>(info.right()) - tx - dp(6.0f);
        const int ns = PixelFont::fit(sp->name, tw, ui.ts(13.0f));
        PixelFont::draw(p, sp->name, tx, static_cast<float>(info.center().y()) - 3.5f * ns, ns, Pal::WHITE, PixelFont::LEFT, true);
    } else {
        PixelFont::draw(p, QStringLiteral("NO ONE LEFT"), static_cast<float>(info.center().x()),
                        static_cast<float>(info.center().y()) - 3.5f * ui.ts(8.0f), ui.ts(8.0f), Pal::DIM, PixelFont::CENTER, false);
    }

    const float ay = ny + nh + dp(9.0f);
    const float boxS = dp(16.0f);
    const QRectF box(pr.left() + pad, ay, boxS, boxS);
    const QRectF rowR(pr.left() + pad, ay - dp(3.0f), pr.width() - pad * 2.0f - dp(58.0f), boxS + dp(6.0f));
    if (ui.logic(ID_AUTOREV, rowR)) {
        sv.autoRevive = !sv.autoRevive;
        if (ui.onClick) ui.onClick(AudioEngine::Select);
        saveAll();
    }
    ui.panel(p, box, dp(4.0f), sv.autoRevive ? 0xFF2A9A48u : 0xFF0A1030u, sv.autoRevive ? Pal::GREEN : 0xFF5A6AB8u, dp(1.5f));
    if (sv.autoRevive) ui.icon(p, Ic::CHECK, static_cast<float>(box.center().x()), static_cast<float>(box.center().y()), boxS * 0.9f, Pal::WHITE);
    const int ls = ui.ts(7.5f);
    const QString lbl = (sv.autoRevive && autoRevT > 0.0f)
        ? QStringLiteral("AUTO IN %1").arg(static_cast<int>(std::ceil(autoRevT)))
        : QStringLiteral("AUTO-REVIVE");
    PixelFont::draw(p, lbl, static_cast<float>(box.right()) + dp(6.0f), ay + (boxS - 7.0f * ls) * 0.5f, ls, Pal::WHITE, PixelFont::LEFT, false);

    const int gs = ui.ts(8.0f);
    const QString gtxt = QString::number(sv.gems);
    const float gw = static_cast<float>(PixelFont::width(gtxt, gs));
    PixelFont::draw(p, gtxt, static_cast<float>(pr.right()) - pad, ay + (boxS - 7.0f * gs) * 0.5f, gs, Pal::CYAN, PixelFont::RIGHT, true);
    Gem::draw(p, static_cast<float>(pr.right()) - pad - gw - dp(9.0f), ay + boxS * 0.5f, dp(6.5f), t);

    const QRectF btn(pr.left() + pad, ay + boxS + dp(8.0f), pr.width() - pad * 2.0f, pr.bottom() - pad - (ay + boxS + dp(8.0f)));
    const int left = REVIVE_MAX - revivesUsed;
    const bool can = left > 0 && sv.gems >= REVIVE_COST;
    const BtnStyle& st = can ? Styles::YELLOW : Styles::GRAY;
    if (ui.button(p, ID_REVIVE, btn, QString(), st, -1, true, AudioEngine::Confirm)) reviveMe(false);
    const float faceCy = static_cast<float>(btn.top()) + dp(4.0f) * ui.animGet(ID_REVIVE) + (static_cast<float>(btn.height()) - dp(4.0f)) * 0.5f;
    const QString rTxt = (left > 0) ? QStringLiteral("REVIVE NOW") : QStringLiteral("NO REVIVES");
    const int rs = PixelFont::fit(rTxt, static_cast<float>(btn.width()) - dp(56.0f), ui.ts(9.0f));
    PixelFont::draw(p, rTxt, static_cast<float>(btn.left()) + dp(10.0f), faceCy - 3.5f * rs, rs, st.text, PixelFont::LEFT, false);
    if (left > 0) {
        const int cs = ui.ts(9.0f);
        const QString ctxt = QString::number(REVIVE_COST);
        PixelFont::draw(p, ctxt, static_cast<float>(btn.right()) - dp(10.0f), faceCy - 3.5f * cs, cs, st.text, PixelFont::RIGHT, false);
        Gem::draw(p, static_cast<float>(btn.right()) - dp(10.0f) - PixelFont::width(ctxt, cs) - dp(9.0f),
                  faceCy, dp(7.5f), t, can ? 1.0f : 0.6f);
    }
}

void GameWidget::drawEmotes(QPainter& p) {
    if (!sv.showEmotes) return;
    const QRectF a = emoteArea();
    constexpr int n = 5;
    const float gap = dp(4.0f);
    const float bw = (static_cast<float>(a.width()) - gap * (n - 1)) / n;
    for (int i = 0; i < n; ++i) {
        const QRectF br(a.left() + i * (bw + gap), a.top(), bw, a.height());
        if (ui.button(p, ID_EMOTE + i, br, QString(), Styles::DARK)) sendEmote(i);
        drawEmoji(p, i, static_cast<float>(br.center().x()), static_cast<float>(br.center().y()) - dp(1.5f),
                  std::min(static_cast<float>(br.width()), static_cast<float>(br.height())) * 0.34f);
    }
}

// ============================================================================== Lobby & Cinema

void GameWidget::lobbyEnter() {
    hostErr.clear();
    if (lanNetwork.isHost || lanNetwork.isConnected) return;
    if (lanTab == 0) startHosting();
    else startBrowsing();
}

void GameWidget::startHosting() {
    lanNetwork.stopListen();
    lanNetwork.maxPlayers = cfg.mpPlayerCount;
    peerProfiles.clear();
    if (lanNetwork.startHost()) {
        hostErr.clear();
        lanNetwork.startBeacon(playerName(), lanNetwork.peerCount() + 1);
        sendRoster();
    } else {
        hostErr = lanNetwork.lastError.isEmpty() ? QStringLiteral("PORT BUSY") : lanNetwork.lastError;
        lanNetwork.stopBeacon();
    }
}

void GameWidget::startBrowsing() {
    lanNetwork.stopBeacon();
    lanNetwork.disconnectAll();
    mpRoster.clear();
    lanNetwork.startListen();
}

void GameWidget::leaveLanFully() {
    rmClear();
    sessionName.clear();
    worldStage = sv.stage;
    lanNetwork.stopBeacon();
    lanNetwork.stopListen();
    lanNetwork.disconnectAll();
    isLanMatch = false;
    mpRoster.clear();
    peerProfiles.clear();
}

void GameWidget::showLeaveMatchModal() {
    showModal(QStringLiteral("LEAVE MATCH?"), {QStringLiteral("YOU WILL BE DISCONNECTED.")}, nullptr,
              {
                  {QStringLiteral("STAY"), Styles::GRAY, nullptr},
                  {QStringLiteral("LEAVE"), Styles::RED, [this]() { leaveLanFully(); go(Scr::Menu); }}
              }, Pal::RED);
}

void GameWidget::joinByCode(const QString& code) {
    const QString cd = code.toUpper();
    QStringList tries;
    int port = LanNetwork::DEFAULT_PORT;
    for (const auto& h : lanNetwork.foundHosts()) {
        if (h.code == cd) { tries.append(h.ip); port = h.port; }
    }
    const QString my = lanNetwork.getLocalIpAddress();
    if (!my.isEmpty()) {
        const QString ip = LanNetwork::ipFromCode(cd, my);
        if (!ip.isEmpty() && !tries.contains(ip)) tries.append(ip);
    }
    if (cd == LanNetwork::codeFromIp(QStringLiteral("127.0.0.1")) && !tries.contains(QStringLiteral("127.0.0.1"))) {
        tries.append(QStringLiteral("127.0.0.1"));
    }
    const QString myPrefix = my.isEmpty() ? QString() : my.section(QLatin1Char('.'), 0, 1);
    for (const char* pre : {"192.168", "172.20", "10.0"}) {
        if (myPrefix == QLatin1String(pre) || tries.size() >= 5) continue;
        const QString ip = LanNetwork::ipFromCode(cd, QStringLiteral("%1.0.0").arg(QLatin1String(pre)));
        if (!ip.isEmpty() && !tries.contains(ip)) tries.append(ip);
    }
    if (tries.isEmpty()) {
        toast(QStringLiteral("NOT ON WI-FI"), QStringLiteral("JOIN THE HOST'S WI-FI OR HOTSPOT FIRST"), 2);
        audio.play(AudioEngine::Denied);
        return;
    }
    joinInfo = QStringLiteral("TRYING ") + tries.join(QStringLiteral("  "));
    lanNetwork.joinHost(tries, port);
    toast(QStringLiteral("JOINING TEAM %1").arg(cd), joinInfo, 1);
}

QStringList GameWidget::lobbyLines(const GameConfig& x) const {
    const QString tg = (x.mpTargetScore > 0) ? QString::number(x.mpTargetScore) : QStringLiteral("NONE");
    static const char* const wxNames[3] = {"OFF", "NORMAL", "STORMY"};
    return {
        QStringLiteral("MODE: ") + GameConfig::matchTypeNames()[std::clamp(x.mpMatchType, 0, 1)],
        QStringLiteral("LIVES: %1").arg(x.livesPerPlayer),
        QStringLiteral("MAP: ") + Stages::get(std::clamp(x.mpStage, 0, 2)).name,
        QStringLiteral("SPEED: ") + QString::fromLatin1(kDiffNames[std::clamp(x.mpDiff, 0, 2)]),
        QString::fromLatin1(x.mpMatchType == 1 ? "TEAM GOAL: " : "RACE TO: ") + tg,
        QStringLiteral("WEATHER: ") + QString::fromLatin1(wxNames[std::clamp(x.weather, 0, 2)]),
        QStringLiteral("WIN RULE: ") + GameConfig::winRuleNames()[std::clamp(x.winRule, 0, 2)],
        QStringLiteral("FAKE PIPES: ") + (x.fakePipes == 1 ? QStringLiteral("ON") : QStringLiteral("OFF"))
    };
}

void GameWidget::drawCinemaBackdrop(QPainter& p, const QRectF& a) {
    p.fillRect(a, argbCol(0xFF12081Au));
    const float sw = static_cast<float>(a.width()) / 9.0f;
    const float sh = sw * 1.05f;
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(Qt::NoPen);
    for (int row = 0; row < 3; ++row) {
        const float y = static_cast<float>(a.top()) + dp(6.0f) + row * static_cast<float>(a.height()) * 0.17f;
        const quint32 shade = 0xFF1C0A18u + static_cast<quint32>(row) * 0x040203u;
        float x = static_cast<float>(a.left()) - sw * 0.5f * (row % 2);
        while (x < a.right()) {
            p.setBrush(argbCol(shade));
            p.drawRoundedRect(QRectF(x + sw * 0.08f, y, sw * 0.84f, sh), sw * 0.22f, sw * 0.22f);
            p.setBrush(argbCol(withAlpha(0xFF4A1A2Eu, 0.55f)));
            p.drawRoundedRect(QRectF(x + sw * 0.16f, y + sh * 0.06f, sw * 0.68f, sh * 0.18f), sw * 0.14f, sw * 0.14f);
            x += sw;
        }
    }
    const float flick = 0.85f + 0.15f * std::sin(t * 9.0f);
    const float cx = static_cast<float>(a.center().x());
    QPainterPath beam1, beam2;
    beam1.moveTo(cx - a.width() * 0.05f, a.top());
    beam1.lineTo(cx + a.width() * 0.05f, a.top());
    beam1.lineTo(cx + a.width() * 0.52f, a.bottom());
    beam1.lineTo(cx - a.width() * 0.52f, a.bottom());
    beam1.closeSubpath();
    p.fillPath(beam1, argbCol(withAlpha(0xFFFFFFFFu, 0.045f * flick)));

    beam2.moveTo(cx - a.width() * 0.02f, a.top());
    beam2.lineTo(cx + a.width() * 0.02f, a.top());
    beam2.lineTo(cx + a.width() * 0.26f, a.bottom());
    beam2.lineTo(cx - a.width() * 0.26f, a.bottom());
    beam2.closeSubpath();
    p.fillPath(beam2, argbCol(withAlpha(0xFFFFE9B0u, 0.035f * flick)));

    for (int i = 0; i < 7; ++i) {
        const QColor k = argbCol(withAlpha(0xFF000000u, 0.11f));
        const float e = dp(7.0f) * (7 - i);
        p.fillRect(QRectF(a.left(), a.top(), e, a.height()), k);
        p.fillRect(QRectF(a.right() - e, a.top(), e, a.height()), k);
    }
    p.fillRect(QRectF(a.left(), a.bottom() - dp(5.0f), a.width(), dp(5.0f)), argbCol(0xFF0A040Eu));
    p.restore();
}

void GameWidget::drawHeadGear(QPainter& p, int kind, float cx, float cy, float px) {
    static constexpr float EYE_X = 4.2f, EYE_Y = -2.4f, HEAD_X = 0.8f, HEAD_TOP = -5.6f;
    const float o = std::max(1.0f, px * 0.45f);
    auto fillR = [&](float l, float tp, float r, float b, float rad, quint32 col) {
        p.setPen(Qt::NoPen);
        p.setBrush(argbCol(col));
        p.drawRoundedRect(QRectF(l, tp, r - l, b - tp), rad, rad);
    };
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    if (kind == 1) {
        const float ex = cx + EYE_X * px, ey = cy + EYE_Y * px;
        const float l = ex - 6.8f * px, r = ex + 2.7f * px, t0 = ey - 2.2f * px, b = ey + 2.1f * px, m = (l + r) * 0.5f;
        p.setPen(QPen(argbCol(0xFF111111u), px * 1.6f, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(l, ey), QPointF(l - 3.4f * px, ey - 0.4f * px));
        p.setPen(QPen(Qt::white, px * 0.8f, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(l, ey), QPointF(l - 3.4f * px, ey - 0.4f * px));
        fillR(l - o, t0 - o, r + o, b + o, px * 1.2f, 0xFF111111u);
        fillR(l, t0, r, b, px, 0xFFFFFFFFu);
        fillR(l + px * 0.8f, t0 + px * 0.8f, m - px * 0.3f, b - px * 0.8f, px * 0.5f, 0xFFE32F3Cu);
        fillR(m + px * 0.3f, t0 + px * 0.8f, r - px * 0.8f, b - px * 0.8f, px * 0.5f, 0xFF2F7BFFu);
        fillR(l + px * 1.3f, t0 + px * 1.1f, l + px * 2.6f, t0 + px * 1.8f, 0.0f, 0x88FFFFFFu);
        fillR(m + px * 0.9f, t0 + px * 1.1f, m + px * 2.2f, t0 + px * 1.8f, 0.0f, 0x88FFFFFFu);
    } else if (kind == 2) {
        const float hx = cx + HEAD_X * px, ty = cy + (HEAD_TOP - 1.7f) * px;
        const float l = hx - 4.6f * px, r = hx + 4.0f * px;
        fillR(l - o, ty - o, r + o, ty + 2.9f * px + o, px, 0xFF0B0B0Fu);
        fillR(l + px * 0.4f, ty + px * 0.3f, (l + r) * 0.5f - px * 0.3f, ty + 2.5f * px, px * 0.6f, 0xFF23262Eu);
        fillR((l + r) * 0.5f + px * 0.3f, ty + px * 0.3f, r - px * 0.4f, ty + 2.5f * px, px * 0.6f, 0xFF23262Eu);
        fillR(l + px * 1.0f, ty + px * 0.7f, l + px * 2.3f, ty + px * 1.2f, 0.0f, 0x77FFFFFFu);
    } else if (kind == 3) {
        const float hx = cx + HEAD_X * px, hy = cy - 1.5f * px, rr = 5.6f * px;
        QPainterPath path;
        constexpr double deg2rad = 3.14159265358979323846 / 180.0;
        for (int i = 0; i <= 12; ++i) {
            const double ang = (180.0 + 180.0 * i / 12.0) * deg2rad;
            const float x = hx + rr * static_cast<float>(std::cos(ang));
            const float y = hy + rr * 1.05f * static_cast<float>(std::sin(ang));
            if (i == 0) path.moveTo(x, y);
            else path.lineTo(x, y);
        }
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(argbCol(0xFF16161Cu), px * 1.7f, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawPath(path);
        p.setPen(QPen(argbCol(0xFF3C3C4Au), px * 0.7f, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawPath(path);
        fillR(hx - rr - px * 1.5f, hy - px * 1.9f, hx - rr + px * 1.9f, hy + px * 2.9f, px * 1.2f, 0xFF16161Cu);
        fillR(hx - rr - px * 0.8f, hy - px * 1.1f, hx - rr + px * 1.2f, hy + px * 2.0f, px * 0.9f, 0xFF4A4A5Cu);
    }
    p.restore();
}

void GameWidget::drawPopcorn(QPainter& p, float cx, float top, float w, float h) {
    const float wt = w * 0.30f, wb = wt * 0.74f, bh = h * 0.23f;
    const float bx = cx + w * 0.10f, bb = top + h * 0.95f, bt = bb - bh;
    const float o = std::max(1.0f, w * 0.018f);
    const float kr = wt * 0.15f;
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(Qt::NoPen);
    for (int i = 0; i < 8; ++i) {
        const float kx = bx - wt * 0.42f + (i % 4) * wt * 0.28f + (i >= 4 ? wt * 0.12f : 0.0f);
        const float ky = bt - (i / 4) * kr * 1.5f - kr * 0.2f;
        p.setBrush(argbCol(0xFFD99A2Eu));
        p.drawEllipse(QPointF(kx, ky), kr + o * 0.8f, kr + o * 0.8f);
        p.setBrush(argbCol(0xFFFFF0B4u));
        p.drawEllipse(QPointF(kx, ky), kr, kr);
        p.setBrush(Qt::white);
        p.drawEllipse(QPointF(kx - kr * 0.25f, ky - kr * 0.25f), kr * 0.35f, kr * 0.35f);
    }
    auto poly4 = [&](quint32 col, float x1, float y1, float x2, float y2, float x3, float y3, float x4, float y4) {
        QPainterPath path;
        path.moveTo(x1, y1); path.lineTo(x2, y2); path.lineTo(x3, y3); path.lineTo(x4, y4);
        path.closeSubpath();
        p.fillPath(path, argbCol(col));
    };
    poly4(0xFF2A0A0Au, bx - wt * 0.5f - o, bt - o, bx + wt * 0.5f + o, bt - o, bx + wb * 0.5f + o, bb + o, bx - wb * 0.5f - o, bb + o);
    poly4(0xFFF7F1E6u, bx - wt * 0.5f, bt, bx + wt * 0.5f, bt, bx + wb * 0.5f, bb, bx - wb * 0.5f, bb);
    for (int k0 = 0; k0 < 5; k0 += 2) {
        const float f0 = k0 / 5.0f, f1 = (k0 + 1) / 5.0f;
        poly4(0xFFD42B2Bu, bx - wt * 0.5f + wt * f0, bt, bx - wt * 0.5f + wt * f1, bt,
              bx - wb * 0.5f + wb * f1, bb, bx - wb * 0.5f + wb * f0, bb);
    }
    p.setBrush(argbCol(0xFFB81E22u));
    p.drawRoundedRect(QRectF(bx - wt * 0.5f - o, bt - o, wt + o * 2.0f, bh * 0.13f + o), o, o);
    p.restore();
}

void GameWidget::drawSeat(QPainter& p, int idx, float cx, float top, float w, float h, float tagW, float tagH,
                          const RosterEntry* e, bool broken, int youId) {
    const SeatTone& tn = broken ? kToneBroken : (!e ? kToneEmpty : kToneOk);
    const float pop = e ? seatPop[idx] : 1.0f;
    const float ol = std::max(dp(1.5f), w * 0.03f);

    auto cFill = [&](float l, float tp, float r, float b, float rad, quint32 col) {
        p.setPen(Qt::NoPen);
        p.setBrush(argbCol(col));
        p.drawRoundedRect(QRectF(l, tp, r - l, b - tp), rad, rad);
    };
    auto cStroke = [&](float l, float tp, float r, float b, float rad, quint32 col, float sw) {
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(argbCol(col), sw));
        p.drawRoundedRect(QRectF(l, tp, r - l, b - tp), rad, rad);
    };

    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    if (pop < 1.0f) {
        const float sc = std::max(0.01f, backOut(pop));
        p.translate(cx, top + h);
        p.scale(sc, sc);
        p.translate(-cx, -(top + h));
    }

    p.save();
    if (broken) {
        p.translate(cx, top + h);
        p.rotate(-4.0f + (idx % 3) * 2.2f);
        p.translate(-cx, -(top + h));
    }
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(0, 0, 0, 0x66));
    p.drawEllipse(QRectF(cx - w * 0.56f, top + h - dp(4.0f), w * 1.12f, dp(9.0f)));

    if (e && e->id == 0) {
        const float pulse = 0.65f + 0.35f * std::sin(t * 3.2f);
        cStroke(cx - w * 0.57f, top - dp(3.0f), cx + w * 0.57f, top + h + dp(3.0f), w * 0.22f, withAlpha(Pal::GOLD, 0.16f * pulse), dp(9.0f));
        cStroke(cx - w * 0.57f, top - dp(3.0f), cx + w * 0.57f, top + h + dp(3.0f), w * 0.22f, withAlpha(Pal::GOLD, 0.35f * pulse), dp(5.0f));
        cStroke(cx - w * 0.57f, top - dp(3.0f), cx + w * 0.57f, top + h + dp(3.0f), w * 0.22f, Pal::GOLD, dp(2.0f));
        cStroke(cx - w * 0.40f, top + h * 0.80f, cx + w * 0.40f, top + h + dp(6.0f), h * 0.12f, withAlpha(Pal::GOLD, 0.9f * pulse), dp(2.0f));
    }

    // Seat back
    {
        const float l = cx - w * 0.40f, r = cx + w * 0.40f, b = top + h * 0.80f, rad = w * 0.20f;
        cFill(l - ol, top - ol, r + ol, b + ol, rad + ol, tn.line);
        cFill(l, top, r, b, rad, tn.main);
        cFill(l + w * 0.05f, top + h * 0.03f, r - w * 0.05f, top + h * 0.20f, rad * 0.7f, tn.light);
        cFill(r - w * 0.11f, top + h * 0.10f, r - w * 0.02f, b - h * 0.05f, rad * 0.4f, tn.dark);
        p.setPen(QPen(argbCol(tn.dark), std::max(1.0f, w * 0.014f), Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(cx - w * 0.15f, top + h * 0.27f), QPointF(cx - w * 0.15f, b - h * 0.06f));
        p.drawLine(QPointF(cx + w * 0.15f, top + h * 0.27f), QPointF(cx + w * 0.15f, b - h * 0.06f));
    }

    if (e) {
        const float px = w * 0.80f / 17.0f;
        const float bob = std::sin(t * 2.2f + idx * 1.3f) * px * 0.45f;
        const float by = top + h * 0.47f + bob;
        const bool flap = std::fmod(t * 0.6f + idx * 0.41f, 3.2f) < 0.28f;
        const int wf = flap ? (static_cast<int>(t * 16.0f) % 3) : 1;
        Sprites::drawBird(p, e->skin, e->hat, cx, by, wf, 0.0f, px, 1.0f, 255);
        drawHeadGear(p, glassesKind(e->id), cx, by, px);
    } else if (!broken) {
        const float a = 0.25f + 0.2f * std::sin(t * 2.4f + idx);
        const int ts = ui.ts(18.0f);
        PixelFont::draw(p, QStringLiteral("?"), cx, top + h * 0.40f - 3.5f * ts, ts, withAlpha(0xFFFFFFFFu, a), PixelFont::CENTER, false);
    }

    // Cushion
    {
        const float l = cx - w * 0.47f, r = cx + w * 0.47f, t0 = top + h * 0.74f, b = top + h, rad = h * 0.10f;
        cFill(l - ol, t0 - ol, r + ol, b + ol, rad + ol, tn.line);
        cFill(l, t0, r, b, rad, tn.main);
        cFill(l + w * 0.03f, t0 + h * 0.01f, r - w * 0.03f, t0 + (b - t0) * 0.55f, rad, tn.light);
    }
    if (e && hasPopcorn(e->id)) drawPopcorn(p, cx, top, w, h);

    // Arms
    {
        const float aw = w * 0.17f, at = top + h * 0.52f, ab = top + h * 0.99f, rad = aw * 0.42f;
        for (int side = 0; side <= 1; ++side) {
            const float l = (side == 0) ? (cx - w * 0.53f) : (cx + w * 0.53f - aw), r = l + aw;
            cFill(l - ol, at - ol, r + ol, ab + ol, rad + ol, tn.line);
            cFill(l, at, r, ab, rad, tn.dark);
            cFill(l, at, r, at + (ab - at) * 0.30f, rad, tn.main);
            cFill(l + aw * 0.12f, at + dp(1.0f), r - aw * 0.12f, at + (ab - at) * 0.12f, rad * 0.5f, tn.light);
        }
    }

    if (broken) {
        const float cw = std::max(dp(1.4f), w * 0.02f);
        QPainterPath cr1, cr2;
        cr1.moveTo(cx - w * 0.06f, top + h * 0.03f);
        cr1.lineTo(cx + w * 0.05f, top + h * 0.17f);
        cr1.lineTo(cx - w * 0.04f, top + h * 0.30f);
        cr1.lineTo(cx + w * 0.09f, top + h * 0.44f);
        cr1.lineTo(cx + w * 0.01f, top + h * 0.60f);
        cr2.moveTo(cx + w * 0.05f, top + h * 0.17f);
        cr2.lineTo(cx + w * 0.17f, top + h * 0.22f);
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(argbCol(0xFF0E090Bu), cw, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawPath(cr1);
        p.setPen(QPen(argbCol(0xFF0E090Bu), cw * 0.8f, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawPath(cr2);

        const float my = top + h * 0.47f;
        p.save();
        p.translate(cx, my);
        p.rotate(-18.0f);
        p.translate(-cx, -my);
        const float tl = cx - w * 0.74f, tr = cx + w * 0.74f, tt = my - h * 0.07f, tb = my + h * 0.07f;
        cFill(tl - dp(1.2f), tt - dp(1.2f), tr + dp(1.2f), tb + dp(1.2f), 0.0f, 0xFF1A1200u);
        cFill(tl, tt, tr, tb, 0.0f, kCYellow);
        const float step = h * 0.15f, sk = (tb - tt) * 0.8f;
        for (float x = tl; x + step * 0.5f + sk < tr; x += step) {
            QPainterPath stp;
            stp.moveTo(x, tb); stp.lineTo(x + step * 0.5f, tb);
            stp.lineTo(x + step * 0.5f + sk, tt); stp.lineTo(x + sk, tt);
            stp.closeSubpath();
            p.fillPath(stp, argbCol(0xFF1A1200u));
        }
        p.restore();
    }
    p.restore();

    // Name tag
    const float tagTop = top - tagH * 0.85f;
    const QRectF cR(cx - tagW * 0.5f, tagTop, tagW, tagH);
    const float tx0 = static_cast<float>(cR.left()) + tagH * 0.95f;
    const float tx1 = static_cast<float>(cR.right()) - tagH * 0.35f;
    if (e) {
        const quint32 pcCol = playerColor(e->id);
        ui.panel(p, cR, tagH * 0.5f, 0xFF101010u, pcCol, dp(2.0f));
        p.setPen(Qt::NoPen);
        p.setBrush(argbCol(Pal::GREEN));
        p.drawEllipse(QPointF(cR.left() + tagH * 0.52f, cR.center().y()), tagH * 0.19f, tagH * 0.19f);
        p.setBrush(argbCol(0x88FFFFFFu));
        p.drawEllipse(QPointF(cR.left() + tagH * 0.46f, cR.center().y() - tagH * 0.06f), tagH * 0.06f, tagH * 0.06f);
        PixelFont::draw(p, e->name, (tx0 + tx1) * 0.5f, static_cast<float>(cR.center().y()) - 3.5f * nameTs,
                        nameTs, Pal::WHITE, PixelFont::CENTER, false);
        if (e->id == 0) {
            const float hw = tagW * 0.72f, hh = tagH * 0.78f;
            const QRectF hr(cx - hw * 0.5f, cR.top() - hh + tagH * 0.10f, hw, hh);
            ui.panel(p, hr, hh * 0.5f, Pal::GOLD, 0xFFFFE680u, dp(1.2f));
            const float crX = static_cast<float>(hr.left()) + hh * 0.66f;
            const float crY = static_cast<float>(hr.center().y());
            const float s = hh * 0.30f;
            QPainterPath crn;
            crn.moveTo(crX - s, crY + s * 0.55f); crn.lineTo(crX - s, crY - s * 0.35f);
            crn.lineTo(crX - s * 0.5f, crY + s * 0.05f); crn.lineTo(crX, crY - s * 0.65f);
            crn.lineTo(crX + s * 0.5f, crY + s * 0.05f); crn.lineTo(crX + s, crY - s * 0.35f);
            crn.lineTo(crX + s, crY + s * 0.55f); crn.closeSubpath();
            p.fillPath(crn, argbCol(0xFF5A3300u));
            p.setBrush(argbCol(0xFF5A3300u));
            p.drawEllipse(QPointF(crX, crY - s * 0.7f), s * 0.16f, s * 0.16f);
            p.drawEllipse(QPointF(crX - s, crY - s * 0.4f), s * 0.15f, s * 0.15f);
            p.drawEllipse(QPointF(crX + s, crY - s * 0.4f), s * 0.15f, s * 0.15f);
            const float room2 = static_cast<float>(hr.right() - hr.left()) - hh * 1.35f;
            const int ts2 = PixelFont::fit(QStringLiteral("HOST"), room2, ui.ts(7.0f));
            PixelFont::draw(p, QStringLiteral("HOST"), static_cast<float>(hr.left()) + hh * 1.1f + room2 * 0.5f,
                            static_cast<float>(hr.center().y()) - 3.5f * ts2, ts2, 0xFF4A2B00u, PixelFont::CENTER, false);
        }
        if (e->id == youId && e->id != 0) {
            const float yw = dp(26.0f), yh = dp(12.0f);
            ui.panel(p, QRectF(cx - yw * 0.5f, top + h - yh * 0.4f, yw, yh), yh * 0.5f, 0xFF0D2A33u, Pal::CYAN, dp(1.2f));
            const int ts3 = ui.ts(6.0f);
            PixelFont::draw(p, QStringLiteral("YOU"), cx, top + h + yh * 0.1f - 3.5f * ts3, ts3, Pal::CYAN, PixelFont::CENTER, false);
        }
    } else if (broken) {
        ui.panel(p, cR, tagH * 0.5f, kCYellow, 0xFF1A1200u, dp(2.0f));
        const float bl = static_cast<float>(cR.left()), bcy = static_cast<float>(cR.center().y());
        const float s = tagH * 0.20f, wx = bl + tagH * 0.55f, wy = bcy;
        QPainterPath tri;
        tri.moveTo(wx, wy - s * 1.15f); tri.lineTo(wx + s * 1.3f, wy + s * 0.95f); tri.lineTo(wx - s * 1.3f, wy + s * 0.95f); tri.closeSubpath();
        p.fillPath(tri, argbCol(0xFF1A1200u));
        p.fillRect(QRectF(wx - s * 0.12f, wy - s * 0.4f, s * 0.24f, s * 0.65f), argbCol(kCYellow));
        p.fillRect(QRectF(wx - s * 0.12f, wy + s * 0.45f, s * 0.24f, s * 0.25f), argbCol(kCYellow));
        const float room = tagW - tagH * 1.05f - tagH * 0.3f;
        const int ts = PixelFont::fit(QStringLiteral("BROKEN"), room, ui.ts(8.0f));
        PixelFont::draw(p, QStringLiteral("BROKEN"), bl + tagH + room * 0.5f, bcy - 3.5f * ts, ts, kCInk, PixelFont::CENTER, false);
    } else {
        const float ow = tagW * 0.82f;
        const QRectF oR(cx - ow * 0.5f, tagTop, ow, tagH);
        ui.panel(p, oR, tagH * 0.5f, 0xFF150C1Cu, 0xFF5A4A68u, dp(1.6f));
        const float a = 0.35f + 0.35f * std::sin(t * 3.0f + idx);
        p.setPen(Qt::NoPen);
        p.setBrush(argbCol(withAlpha(Pal::CYAN, a)));
        p.drawEllipse(QPointF(oR.left() + tagH * 0.52f, oR.center().y()), tagH * 0.17f, tagH * 0.17f);
        const float room = ow - tagH * 1.05f - tagH * 0.3f;
        const int ts = PixelFont::fit(QStringLiteral("OPEN"), room, ui.ts(8.0f));
        PixelFont::draw(p, QStringLiteral("OPEN"), static_cast<float>(oR.left()) + tagH * 0.95f + room * 0.5f,
                        static_cast<float>(oR.center().y()) - 3.5f * ts, ts, Pal::DIM, PixelFont::CENTER, false);
    }

    if (e && pop < 0.85f) {
        constexpr double deg2rad = 3.14159265358979323846 / 180.0;
        for (int k0 = 0; k0 < 7; ++k0) {
            const double ang = (k0 * 51.4 + idx * 20.0) * deg2rad;
            const float d0 = (0.25f + pop * 0.75f) * w * 0.75f;
            const float sx = cx + static_cast<float>(std::cos(ang)) * d0;
            const float sy = top + h * 0.45f + static_cast<float>(std::sin(ang)) * d0 * 0.8f;
            const float s = dp(3.2f) * (1.0f - pop);
            p.fillRect(QRectF(sx - s, sy - s, s * 2.0f, s * 2.0f),
                       argbCol(withAlpha((k0 % 2 == 0) ? Pal::GOLD : 0xFFFFFFFFu, 1.0f - pop)));
        }
    }
    p.restore();
}

void GameWidget::drawTheater(QPainter& p, const QRectF& a, int seats, int youId) {
    p.save();
    p.setClipRect(a);
    drawCinemaBackdrop(p, a);
    for (int i = 0; i < 8; ++i) {
        const bool filled = (i < mpRoster.size());
        if (filled && !seatWas[i]) seatPop[i] = 0.0f;
        if (!filled) seatPop[i] = 1.0f;
        seatWas[i] = filled;
        if (filled && seatPop[i] < 1.0f) seatPop[i] = std::min(1.0f, seatPop[i] + lastDt * 2.2f);
    }

    constexpr int cols = 4;
    const float pad = dp(10.0f);
    const float slotW = (static_cast<float>(a.width()) - pad * 2.0f) / cols;
    const float tagH = std::clamp(slotW * 0.27f, dp(18.0f), dp(26.0f));
    const float tagW = std::min(slotW * 0.97f, dp(90.0f));
    {
        const float room = tagW - tagH * 1.3f;
        int m = ui.ts(9.0f);
        for (const RosterEntry& e : mpRoster) m = std::min(m, PixelFont::fit(e.name, room, ui.ts(9.0f)));
        nameTs = m;
    }
    const float fh = std::min(slotW * 0.94f * 1.22f, static_cast<float>(a.height()) * 0.60f);
    const float fw = fh / 1.22f;
    const float frontTop = static_cast<float>(a.bottom()) - fh - dp(8.0f);
    const float bh = fh * 0.84f, bw = fw * 0.84f;
    const float backTop = static_cast<float>(a.top()) + tagH * 1.9f;

    for (int idx = 4; idx <= 7; ++idx) {
        const float cx = static_cast<float>(a.left()) + pad + (idx - 4) * slotW + slotW * 0.5f;
        const RosterEntry* e = (idx < mpRoster.size()) ? &mpRoster[idx] : nullptr;
        drawSeat(p, idx, cx, backTop, bw, bh, tagW, tagH, e, idx >= seats, youId);
    }
    for (int idx = 0; idx <= 3; ++idx) {
        const float cx = static_cast<float>(a.left()) + pad + idx * slotW + slotW * 0.5f;
        const RosterEntry* e = (idx < mpRoster.size()) ? &mpRoster[idx] : nullptr;
        drawSeat(p, idx, cx, frontTop, fw, fh, tagW, tagH, e, idx >= seats, youId);
    }
    p.restore();
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(argbCol(0xFF2A3A90u), dp(2.0f)));
    p.drawRoundedRect(a, dp(10.0f), dp(10.0f));
    p.restore();
}

void GameWidget::drawCinemaPanel(QPainter& p, const QRectF& r, int seats, int youId, const QString& code) {
    const float bannerH = !code.isEmpty() ? std::min(dp(40.0f), static_cast<float>(r.height()) * 0.16f) : 0.0f;
    if (!code.isEmpty()) {
        const QRectF br(r.left(), r.top(), r.width(), bannerH);
        ui.glass(p, br, dp(10.0f));
        const int ts = ui.ts(7.0f);
        PixelFont::draw(p, QStringLiteral("TEAM CODE"), static_cast<float>(br.left()) + dp(12.0f),
                        static_cast<float>(br.center().y()) - 3.5f * ts, ts, Pal::DIM, PixelFont::LEFT, false);
        const float bw = std::min(dp(30.0f), bannerH * 0.78f), gp = dp(5.0f);
        const float total = code.size() * bw + (code.size() - 1) * gp;
        float x = static_cast<float>(br.right()) - dp(12.0f) - total;
        for (QChar ch : code) {
            const QRectF b(x, br.center().y() - bw * 0.58f, bw, bw * 1.16f);
            ui.panel(p, b, dp(6.0f), 0xFF0C1240u, Pal::GOLD, dp(1.8f));
            const int cs = ui.ts(11.0f);
            PixelFont::drawOutlined(p, QString(ch), static_cast<float>(b.center().x()),
                                    static_cast<float>(b.center().y()) - 3.5f * cs, cs, Pal::GOLD, 0xFF402800u);
            x += bw + gp;
        }
    }
    const float topOff = bannerH + (bannerH > 0.0f ? dp(6.0f) : 0.0f);
    drawTheater(p, QRectF(r.left(), r.top() + topOff, r.width(), r.height() - topOff), seats, youId);
}

void GameWidget::drawPlayerRoster(QPainter& p, const QRectF& rightR, float reserveBottom) {
    if (reserveBottom < 0.0f) reserveBottom = dp(62.0f);
    ui.glass(p, rightR, dp(14.0f));
    const int cap = std::clamp(cfg.mpPlayerCount, 2, 8);
    const int total = lanNetwork.peerCount() + 1;
    const int hs = ui.ts(9.0f);
    PixelFont::draw(p, QStringLiteral("CREW"), static_cast<float>(rightR.left()) + dp(14.0f),
                    static_cast<float>(rightR.top()) + dp(18.0f) - 3.5f * hs, hs, Pal::WHITE, PixelFont::LEFT, false);
    const bool full = total >= cap;
    const QRectF pr(rightR.right() - dp(64.0f), rightR.top() + dp(8.0f), dp(52.0f), dp(20.0f));
    ui.panel(p, pr, dp(10.0f), full ? 0xFF0F3A1Cu : 0xFF3A2A06u, full ? Pal::GREEN : Pal::GOLD, dp(1.6f));
    const int ps = ui.ts(8.0f);
    PixelFont::draw(p, QStringLiteral("%1/%2").arg(total).arg(cap), static_cast<float>(pr.center().x()),
                    static_cast<float>(pr.center().y()) - 3.5f * ps, ps, full ? Pal::GREEN : Pal::GOLD, PixelFont::CENTER, false);

    const int cols = (cap > 4) ? 2 : 1;
    const int rows = (cap + cols - 1) / cols;
    const float gx = dp(10.0f), gy = dp(4.0f);
    const float areaTop = static_cast<float>(rightR.top()) + dp(36.0f);
    const float areaBot = static_cast<float>(rightR.bottom()) - reserveBottom;
    const float slotH = std::min(dp(44.0f), (areaBot - areaTop - gy * (rows - 1)) / rows);
    const float slotW = (static_cast<float>(rightR.width()) - gx * 2.0f - dp(6.0f) * (cols - 1)) / cols;
    int rosterTs = ui.ts(9.0f);
    {
        const float room = slotW - (slotH - dp(6.0f)) - dp(8.0f) - (cols == 1 ? dp(26.0f) : dp(6.0f)) - dp(6.0f);
        for (const RosterEntry& e : mpRoster) rosterTs = std::min(rosterTs, PixelFont::fit(e.name, room, ui.ts(9.0f)));
    }
    for (int i = 0; i < cap; ++i) {
        const int col = i % cols, row = i / cols;
        const float l = static_cast<float>(rightR.left()) + gx + col * (slotW + dp(6.0f));
        const float tp = areaTop + row * (slotH + gy);
        const QRectF sr(l, tp, slotW, slotH);
        const RosterEntry* e = (i < mpRoster.size()) ? &mpRoster[i] : nullptr;
        const float tile = slotH - dp(6.0f);
        if (e) {
            const quint32 pcCol = playerColor(e->id);
            ui.panel(p, sr, dp(8.0f), 0xFF1A244Du, pcCol, dp(1.6f));
            ui.panel(p, QRectF(sr.left() + dp(3.0f), sr.top() + dp(3.0f), tile, tile), dp(6.0f), withAlpha(pcCol, 0.35f), 0u, 0.0f);
            Sprites::drawBird(p, e->skin, e->hat, static_cast<float>(sr.left()) + dp(3.0f) + tile * 0.5f,
                              static_cast<float>(sr.center().y()) + dp(1.0f), 1, 0.0f, tile * 0.62f / 17.0f, 1.0f, 255);
            const float tx = static_cast<float>(sr.left()) + dp(8.0f) + tile;
            const float nameY = (e->id == 0 && slotH > dp(30.0f))
                ? (static_cast<float>(sr.center().y()) - 3.5f * rosterTs - dp(5.0f))
                : (static_cast<float>(sr.center().y()) - 3.5f * rosterTs);
            PixelFont::draw(p, e->name, tx, nameY, rosterTs, e->id == 0 ? Pal::GOLD : Pal::WHITE, PixelFont::LEFT, false);
            if (e->id == 0 && slotH > dp(30.0f)) {
                const int hs2 = ui.ts(6.0f);
                PixelFont::draw(p, QStringLiteral("HOST"), tx + dp(13.0f), static_cast<float>(sr.center().y()) + dp(8.0f) - 3.5f * hs2,
                                hs2, Pal::GOLD, PixelFont::LEFT, false);
            }
            if (cols == 1) ui.icon(p, Ic::CHECK, static_cast<float>(sr.right()) - dp(16.0f), static_cast<float>(sr.center().y()), dp(14.0f), Pal::GREEN);
        } else {
            ui.panel(p, sr, dp(8.0f), 0x66101850u, 0xFF2A3A90u, dp(1.2f));
            const QString dots(1 + (static_cast<int>(t * 2.0f) % 3), QLatin1Char('.'));
            const int ts = PixelFont::fit(QStringLiteral("WAITING..."), slotW - tile - dp(14.0f), ui.ts(7.0f));
            ui.panel(p, QRectF(sr.left() + dp(3.0f), sr.top() + dp(3.0f), tile, tile), dp(6.0f), 0x33FFFFFFu, 0u, 0.0f);
            const int ts2 = ui.ts(10.0f);
            PixelFont::draw(p, QStringLiteral("?"), static_cast<float>(sr.left()) + dp(3.0f) + tile * 0.5f,
                            static_cast<float>(sr.center().y()) - 3.5f * ts2, ts2, 0x55FFFFFFu, PixelFont::CENTER, false);
            PixelFont::draw(p, QStringLiteral("WAITING") + dots, static_cast<float>(sr.left()) + dp(8.0f) + tile,
                            static_cast<float>(sr.center().y()) - 3.5f * ts, ts, Pal::DIM, PixelFont::LEFT, false);
        }
    }
}

void GameWidget::drawLanLobby(QPainter& p) {
    drawGridBackdrop(p);
    const QRectF& r = content;
    const float top = header(p, QStringLiteral("TEAM CODE MATCH"), false);
    const bool asClient = (!lanNetwork.isHost && lanNetwork.isConnected);
    if (!asClient) {
        const float tabW = std::min(dp(360.0f), static_cast<float>(r.width()) * 0.7f);
        const int ti = ui.segmented(p, ID_LAN_TAB, rc(W * 0.5f - tabW * 0.5f, top, W * 0.5f + tabW * 0.5f, top + dp(36.0f)),
                                    {QStringLiteral("CREATE TEAM"), QStringLiteral("JOIN TEAM")}, lanTab, Styles::PURPLE);
        if (ti >= 0 && ti != lanTab) {
            lanTab = ti;
            lanHostScroll.jump(0.0f);
            joinCode.clear();
            codeAutoTried = false;
            if (ti == 0) startHosting();
            else startBrowsing();
        }
    }
    const float bodyTop = top + dp(44.0f);
    const float bottom = std::min(static_cast<float>(r.bottom()), H - std::max(insB, dp(4.0f)) - dp(6.0f));
    const float gap = dp(10.0f);

    const float leftW = static_cast<float>(r.width()) * 0.30f;
    const float rightW = static_cast<float>(r.width()) * 0.28f;
    const QRectF leftR3(r.left(), bodyTop, leftW, bottom - bodyTop);
    const QRectF rightR3(r.right() - rightW, bodyTop, rightW, bottom - bodyTop);
    const QRectF centerR3(leftR3.right() + gap, bodyTop, rightR3.left() - gap - (leftR3.right() + gap), bottom - bodyTop);

    const QRectF leftR2(r.left(), bodyTop, r.width() * 0.52f - gap * 0.5f, bottom - bodyTop);
    const QRectF rightR2(r.left() + r.width() * 0.52f + gap * 0.5f, bodyTop,
                         r.right() - (r.left() + r.width() * 0.52f + gap * 0.5f), bottom - bodyTop);

    if (asClient) drawClientLobby(p, leftR3, centerR3, rightR3);
    else if (lanTab == 0) drawHostLobby(p, leftR3, centerR3, rightR3);
    else drawJoinLobby(p, leftR2, rightR2);

    const QString st = lanNetwork.statusMessage +
        (!lanNetwork.lastError.isEmpty() && !lanNetwork.isConnected && !lanNetwork.isHost
             ? QStringLiteral("  (%1)").arg(lanNetwork.lastError.left(30)) : QString());
    PixelFont::draw(p, st, W * 0.5f, bottom + dp(1.0f), PixelFont::fit(st, static_cast<float>(r.width()), ui.ts(8.0f)), Pal::YELLOW, PixelFont::CENTER, false);
}

void GameWidget::drawHostLobby(QPainter& p, const QRectF& leftR, const QRectF& centerR, const QRectF& rightR) {
    if (!lanNetwork.isHost) {
        ui.glass(p, centerR, dp(14.0f));
        PixelFont::draw(p, QStringLiteral("COULD NOT START TEAM"), static_cast<float>(centerR.center().x()),
                        static_cast<float>(centerR.top()) + dp(20.0f), ui.ts(10.0f), Pal::RED, PixelFont::CENTER, false);
        const QString er = hostErr.isEmpty() ? QStringLiteral("UNKNOWN ERROR") : hostErr;
        PixelFont::draw(p, er, static_cast<float>(centerR.center().x()), static_cast<float>(centerR.top()) + dp(44.0f),
                        PixelFont::fit(er, static_cast<float>(centerR.width()) - dp(16.0f), ui.ts(8.0f)), Pal::GRAY, PixelFont::CENTER, false);
        if (ui.button(p, ID_LAN_RETRY, rc(static_cast<float>(centerR.left()) + dp(20.0f), static_cast<float>(centerR.bottom()) - dp(60.0f),
                                           static_cast<float>(centerR.right()) - dp(20.0f), static_cast<float>(centerR.bottom()) - dp(16.0f)),
                      QStringLiteral("TRY AGAIN"), Styles::GREEN, static_cast<int>(Ic::RETRY))) {
            startHosting();
        }
        return;
    }

    const float rowH = dp(46.0f);
    const float contentH = dp(40.0f) + rowH * 8.0f;
    lanHostScroll.update(ui, leftR, contentH, lastDt);
    ui.glass(p, leftR, dp(14.0f));

    p.save();
    p.setClipRect(leftR);
    ui.hasClip = true;
    ui.clip = leftR;
    float y = static_cast<float>(leftR.top()) + dp(16.0f) - lanHostScroll.pos;
    PixelFont::draw(p, QStringLiteral("GAME SETTINGS"), static_cast<float>(leftR.center().x()), y, ui.ts(9.0f), Pal::GOLD, PixelFont::CENTER, false);
    y += dp(26.0f);

    auto cycleRow = [&](const QString& label, int id, const QStringList& labels, int sel) -> int {
        const float x0 = static_cast<float>(leftR.left()) + dp(12.0f);
        const float x1 = static_cast<float>(leftR.right()) - dp(12.0f);
        PixelFont::draw(p, label, x0, y + dp(20.0f), PixelFont::fit(label, static_cast<float>(leftR.width()) * 0.45f, ui.ts(8.0f)), Pal::WHITE, PixelFont::LEFT, false);
        const float btnW = dp(24.0f);
        const float valW = static_cast<float>(leftR.width()) * 0.35f;
        const float rBx = x1 - btnW * 2.0f - valW;
        int newSel = sel;
        if (ui.button(p, id, QRectF(rBx, y + dp(4.0f), btnW, dp(32.0f)), QStringLiteral("<"), Styles::DARK)) {
            newSel = (sel - 1 < 0) ? (labels.size() - 1) : (sel - 1);
        }
        PixelFont::draw(p, labels[newSel], rBx + btnW + valW * 0.5f, y + dp(20.0f),
                        PixelFont::fit(labels[newSel], valW - dp(4.0f), ui.ts(8.0f)), Pal::CYAN, PixelFont::CENTER, false);
        if (ui.button(p, id + 1, QRectF(rBx + btnW + valW, y + dp(4.0f), x1 - (rBx + btnW + valW), dp(32.0f)), QStringLiteral(">"), Styles::DARK)) {
            newSel = (sel + 1) % labels.size();
        }
        y += rowH;
        return newSel;
    };

    auto toggleRow = [&](const QString& label, int id, bool state) -> bool {
        const float x0 = static_cast<float>(leftR.left()) + dp(12.0f);
        const float x1 = static_cast<float>(leftR.right()) - dp(12.0f);
        PixelFont::draw(p, label, x0, y + dp(20.0f), PixelFont::fit(label, static_cast<float>(leftR.width()) * 0.6f, ui.ts(8.0f)), Pal::WHITE, PixelFont::LEFT, false);
        const float toggleW = dp(50.0f);
        const QRectF tr(x1 - toggleW, y + dp(8.0f), toggleW, dp(24.0f));
        const bool newState = ui.logic(id, tr) ? !state : state;
        p.save();
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setPen(Qt::NoPen);
        p.setBrush(argbCol(state ? Pal::GREEN : Pal::DIM));
        p.drawRoundedRect(tr, dp(12.0f), dp(12.0f));
        p.setBrush(Qt::white);
        const float cx = state ? (static_cast<float>(tr.right()) - dp(12.0f)) : (static_cast<float>(tr.left()) + dp(12.0f));
        p.drawEllipse(QPointF(cx, tr.center().y()), dp(8.0f), dp(8.0f));
        p.restore();
        y += rowH;
        return newState;
    };

    const int oldType = cfg.mpMatchType;
    cfg.mpMatchType = cycleRow(QStringLiteral("MODE"), ID_LB, GameConfig::matchTypeNames(), std::clamp(cfg.mpMatchType, 0, 1));
    if (oldType != cfg.mpMatchType) { cfg.save(prefs); sendRoster(); }

    const int oldStage = cfg.mpStage;
    cfg.mpStage = cycleRow(QStringLiteral("MAP"), ID_LB + 2, {QStringLiteral("JUNGLE"), QStringLiteral("NEON"), QStringLiteral("DESERT"), QStringLiteral("THEATRE")}, std::clamp(cfg.mpStage, 0, 3));
    if (oldStage != cfg.mpStage) { cfg.save(prefs); sendRoster(); }

    const int curPlIdx = (cfg.mpPlayerCount <= 2) ? 0 : (cfg.mpPlayerCount <= 4 ? 1 : 2);
    const int plSel = cycleRow(QStringLiteral("PLAYERS"), ID_LB + 4, {QStringLiteral("2"), QStringLiteral("4"), QStringLiteral("8")}, curPlIdx);
    const int wantPl = (plSel == 0) ? 2 : (plSel == 1 ? 4 : 8);
    if (wantPl != cfg.mpPlayerCount) {
        if (lanNetwork.peerCount() + 1 > wantPl) toast(QStringLiteral("MORE PLAYERS ALREADY JOINED"), QString(), 2);
        else { cfg.mpPlayerCount = wantPl; lanNetwork.maxPlayers = wantPl; cfg.save(prefs); sendRoster(); }
    }

    static constexpr int lvVals[4] = {1, 2, 3, 5};
    int lvCur = 0;
    for (int i = 0; i < 4; ++i) if (lvVals[i] == cfg.livesPerPlayer) { lvCur = i; break; }
    const int lvSel = cycleRow(QStringLiteral("ROUNDS"), ID_LB + 6, {QStringLiteral("1"), QStringLiteral("2"), QStringLiteral("3"), QStringLiteral("5")}, lvCur);
    if (lvVals[lvSel] != cfg.livesPerPlayer) { cfg.livesPerPlayer = lvVals[lvSel]; cfg.save(prefs); sendRoster(); }

    const int dfSel = cycleRow(QStringLiteral("SPEED"), ID_LB + 8, {QStringLiteral("EASY"), QStringLiteral("NORMAL"), QStringLiteral("HARD")}, std::clamp(cfg.mpDiff, 0, 2));
    if (dfSel != cfg.mpDiff) { cfg.mpDiff = dfSel; cfg.save(prefs); sendRoster(); }

    const int wxrSel = cycleRow(QStringLiteral("WEATHER"), ID_LB + 10, {QStringLiteral("OFF"), QStringLiteral("NORMAL"), QStringLiteral("STORMY")}, std::clamp(cfg.weather, 0, 2));
    if (wxrSel != cfg.weather) { cfg.weather = wxrSel; cfg.save(prefs); sendRoster(); }

    static constexpr int tgVals[4] = {0, 10, 20, 30};
    int tgCur = 0;
    for (int i = 0; i < 4; ++i) if (tgVals[i] == cfg.mpTargetScore) { tgCur = i; break; }
    const int tgSel = cycleRow(cfg.mpMatchType == 1 ? QStringLiteral("TEAM GOAL") : QStringLiteral("RACE TO"),
                               ID_LB + 12, {QStringLiteral("NONE"), QStringLiteral("10"), QStringLiteral("20"), QStringLiteral("30")}, tgCur);
    if (tgVals[tgSel] != cfg.mpTargetScore) { cfg.mpTargetScore = tgVals[tgSel]; cfg.save(prefs); sendRoster(); }

    const bool fake = toggleRow(QStringLiteral("FAKE PIPES"), ID_LB + 14, cfg.fakePipes == 1);
    if ((fake ? 1 : 0) != cfg.fakePipes) { cfg.fakePipes = fake ? 1 : 0; cfg.save(prefs); sendRoster(); }

    ui.hasClip = false;
    p.restore();
    lanHostScroll.drawBar(p, ui, leftR);

    drawCinemaPanel(p, centerR, cfg.mpPlayerCount, 0, lanNetwork.hostCode);
    drawPlayerRoster(p, rightR);

    const bool ok = lanNetwork.peerCount() > 0;
    const QRectF btn(rightR.left() + dp(12.0f), rightR.bottom() - dp(50.0f), rightR.width() - dp(24.0f), dp(42.0f));
    if (ui.button(p, ID_LAN_START, btn, ok ? QStringLiteral("START MATCH") : QStringLiteral("WAITING"), Styles::GREEN,
                  ok ? static_cast<int>(Ic::PLAY) : -1, ok, AudioEngine::Confirm)) {
        startLanMatch();
    }
}

void GameWidget::drawJoinLobby(QPainter& p, const QRectF& leftR, const QRectF& rightR) {
    ui.glass(p, leftR, dp(14.0f));
    PixelFont::draw(p, QStringLiteral("ENTER TEAM CODE"), static_cast<float>(leftR.center().x()), static_cast<float>(leftR.top()) + dp(9.0f), ui.ts(9.0f), Pal::CYAN, PixelFont::CENTER, false);
    const float bw = dp(38.0f), bg = dp(8.0f);
    const float bx0 = static_cast<float>(leftR.center().x()) - (bw * 4.0f + bg * 3.0f) * 0.5f;
    const float by0 = static_cast<float>(leftR.top()) + dp(24.0f);
    for (int i = 0; i < 4; ++i) {
        const QRectF br(bx0 + i * (bw + bg), by0, bw, dp(38.0f));
        const bool filled = i < joinCode.size();
        ui.panel(p, br, dp(8.0f), 0xFF0C1240u, filled ? Pal::GOLD : (i == joinCode.size() ? Pal::CYAN : 0xFF2A3A90u), dp(2.0f));
        if (filled) {
            PixelFont::drawOutlined(p, QString(joinCode[i]), static_cast<float>(br.center().x()),
                                    static_cast<float>(br.center().y()) - 3.5f * ui.ts(16.0f), ui.ts(16.0f), Pal::GOLD, 0xFF402800u);
        }
    }

    constexpr int cols = 8;
    const float gridTop = by0 + dp(46.0f);
    const float gridBottom = static_cast<float>(leftR.bottom()) - dp(52.0f);
    const float kg = dp(4.0f);
    const float ksW = (static_cast<float>(leftR.width()) - dp(20.0f) - kg * (cols - 1)) / cols;
    const float ksH = (gridBottom - gridTop - kg * 3.0f) / 4.0f;
    const float ks = std::min(ksW, ksH);
    const float gw = ks * cols + kg * (cols - 1);
    const float gx = static_cast<float>(leftR.center().x()) - gw * 0.5f;
    const QString alpha = QString::fromLatin1(LanNetwork::codeAlphabet());
    for (int i = 0; i < alpha.size(); ++i) {
        const int rr = i / cols, cc = i % cols;
        const QRectF kr(gx + cc * (ks + kg), gridTop + rr * (ks + kg), ks, ks);
        if (ui.button(p, ID_LAN_KEYPAD + i, kr, QString(alpha[i]), Styles::DARK, -1, joinCode.size() < 4)) {
            joinCode.append(alpha[i]);
            if (joinCode.size() == 4 && !codeAutoTried) {
                codeAutoTried = true;
                joinByCode(joinCode);
            }
        }
    }
    const float rowY = static_cast<float>(leftR.bottom()) - dp(44.0f);
    const float halfW = (static_cast<float>(leftR.width()) - dp(30.0f)) * 0.5f;
    if (ui.button(p, ID_LAN_BKSP, rc(static_cast<float>(leftR.left()) + dp(10.0f), rowY, static_cast<float>(leftR.left()) + dp(10.0f) + halfW, rowY + dp(36.0f)),
                  QStringLiteral("DELETE"), Styles::RED, -1, !joinCode.isEmpty())) {
        joinCode.chop(1);
        codeAutoTried = false;
    }
    if (ui.button(p, ID_LAN_CONN, rc(static_cast<float>(leftR.right()) - dp(10.0f) - halfW, rowY, static_cast<float>(leftR.right()) - dp(10.0f), rowY + dp(36.0f)),
                  QStringLiteral("JOIN"), Styles::GREEN, static_cast<int>(Ic::PLAY), joinCode.size() == 4, AudioEngine::Confirm)) {
        codeAutoTried = true;
        joinByCode(joinCode);
    }

    ui.glass(p, rightR, dp(14.0f));
    PixelFont::draw(p, QStringLiteral("TEAMS NEARBY"), static_cast<float>(rightR.center().x()), static_cast<float>(rightR.top()) + dp(9.0f), ui.ts(9.0f), Pal::CYAN, PixelFont::CENTER, false);
    const QList<LanNetwork::HostInfo> hosts = lanNetwork.foundHosts();
    float yy = static_cast<float>(rightR.top()) + dp(28.0f);
    if (hosts.isEmpty()) {
        const QString dots(1 + (static_cast<int>(t * 2.0f) % 3), QLatin1Char('.'));
        PixelFont::draw(p, QStringLiteral("SEARCHING") + dots, static_cast<float>(rightR.center().x()), yy + dp(8.0f), ui.ts(9.0f), Pal::DIM, PixelFont::CENTER, false);
        PixelFont::draw(p, QStringLiteral("SAME WI-FI OR HOTSPOT"), static_cast<float>(rightR.center().x()), yy + dp(30.0f),
                        PixelFont::fit(QStringLiteral("SAME WI-FI OR HOTSPOT"), static_cast<float>(rightR.width()) - dp(16.0f), ui.ts(7.0f)), Pal::DIM, PixelFont::CENTER, false);
        PixelFont::draw(p, QStringLiteral("ASK THE HOST FOR THE CODE"), static_cast<float>(rightR.center().x()), yy + dp(44.0f),
                        PixelFont::fit(QStringLiteral("ASK THE HOST FOR THE CODE"), static_cast<float>(rightR.width()) - dp(16.0f), ui.ts(7.0f)), Pal::DIM, PixelFont::CENTER, false);
    }
    if (!joinInfo.isEmpty()) {
        PixelFont::draw(p, joinInfo, static_cast<float>(rightR.center().x()), static_cast<float>(rightR.bottom()) - dp(18.0f),
                        PixelFont::fit(joinInfo, static_cast<float>(rightR.width()) - dp(12.0f), ui.ts(7.0f)), Pal::GRAY, PixelFont::CENTER, false);
    }
    for (int i = 0; i < hosts.size() && i < 4; ++i) {
        const auto& h = hosts[i];
        const QRectF br(rightR.left() + dp(12.0f), yy, rightR.width() - dp(24.0f), dp(38.0f));
        const QString label = QStringLiteral("%1  %2  %3/%4").arg(h.code, h.name).arg(h.players).arg(h.max);
        if (ui.button(p, ID_LAN_HOSTROW + i, br, label, Styles::GREEN, static_cast<int>(Ic::PLAY))) {
            lanNetwork.joinHost(h.ip, h.port);
            toast(QStringLiteral("JOINING TEAM %1").arg(h.code), QString(), 1);
        }
        yy += dp(44.0f);
    }
}

void GameWidget::drawClientLobby(QPainter& p, const QRectF& leftR, const QRectF& centerR, const QRectF& rightR) {
    ui.glass(p, leftR, dp(14.0f));
    PixelFont::draw(p, QStringLiteral("HOST SETTINGS"), static_cast<float>(leftR.center().x()), static_cast<float>(leftR.top()) + dp(16.0f), ui.ts(9.0f), Pal::CYAN, PixelFont::CENTER, false);
    float y = static_cast<float>(leftR.top()) + dp(42.0f);
    for (const QString& l : lobbyLines(remoteCfg)) {
        PixelFont::draw(p, l, static_cast<float>(leftR.left()) + dp(16.0f), y,
                        PixelFont::fit(l, static_cast<float>(leftR.width()) - dp(30.0f), ui.ts(8.5f)), Pal::WHITE, PixelFont::LEFT, false);
        y += dp(26.0f);
    }
    drawCinemaPanel(p, centerR, std::max(2, rosterMax), lanNetwork.localPlayerId, joinCode);
    drawPlayerRoster(p, rightR);

    const QString dots(1 + (static_cast<int>(t * 2.0f) % 3), QLatin1Char('.'));
    PixelFont::draw(p, QStringLiteral("WAITING FOR HOST") + dots, static_cast<float>(rightR.center().x()),
                    static_cast<float>(rightR.bottom()) - dp(76.0f),
                    PixelFont::fit(QStringLiteral("WAITING FOR HOST..."), static_cast<float>(rightR.width()) - dp(16.0f), ui.ts(8.0f)),
                    Pal::YELLOW, PixelFont::CENTER, false);
    if (ui.button(p, ID_LAN_DISC, rc(static_cast<float>(rightR.left()) + dp(12.0f), static_cast<float>(rightR.bottom()) - dp(50.0f),
                                      static_cast<float>(rightR.right()) - dp(12.0f), static_cast<float>(rightR.bottom()) - dp(8.0f)),
                  QStringLiteral("LEAVE TEAM"), Styles::RED, static_cast<int>(Ic::CLOSE))) {
        lanNetwork.disconnectAll();
        mpRoster.clear();
        joinCode.clear();
        codeAutoTried = false;
        if (lanTab == 1) startBrowsing();
        else startHosting();
    }
}

void GameWidget::drawMpGameOver(QPainter& p) {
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

    const BirdPlayer* wb = birdById(lanWinner);
    const bool iWon = (pc.mpMatchType == 0 && wb && lanWinner == myPid());
    const bool iLost = (pc.mpMatchType == 0 && wb && lanWinner != myPid());
    const QString winnerText = (pc.mpMatchType == 0)
        ? (wb ? (iWon ? QStringLiteral("YOU WIN!") : QStringLiteral("YOU LOSE!")) : QStringLiteral("DRAW MATCH!"))
        : QStringLiteral("CO-OP COMPLETE!");
    const int wts = PixelFont::fit(winnerText, pw - pad * 2.0f, ui.ts(18.0f));
    PixelFont::drawGradient(p, winnerText, cx, static_cast<float>(pr.top()) + dp(12.0f), wts,
                            iLost ? kOverTop : kLogoTop, iLost ? kOverBot : kLogoBot, iLost ? kOverLine : kLogoLine);

    const QList<BirdPlayer*> ranked = rankedBirds();
    int myPlace = 1;
    for (int i = 0; i < ranked.size(); ++i) if (ranked[i]->id == myPid()) { myPlace = i + 1; break; }
    const BirdPlayer* myB = birdById(myPid());
    const int myScore = myB ? myB->score : 0;
    const QString ruleName = GameConfig::winRuleNames()[std::clamp(pc.winRule, 0, 2)];
    QString sub;
    if (pc.mpMatchType == 1) sub = QStringLiteral("GREAT TEAMWORK!");
    else if (!wb) sub = QStringLiteral("TIED AT %1  -  %2 RULE").arg(myScore).arg(ruleName);
    else if (iWon) sub = QStringLiteral("1ST PLACE  -  %1 PTS  -  %2 RULE").arg(myScore).arg(ruleName);
    else sub = QStringLiteral("%1 PLACE  -  %2 PTS BEHIND %3").arg(ordinal(myPlace)).arg(wb->score - myScore).arg(wb->name);

    PixelFont::draw(p, sub, cx, static_cast<float>(pr.top()) + dp(12.0f) + 7.0f * wts + dp(6.0f),
                    PixelFont::fit(sub, pw - pad * 2.0f, ui.ts(8.5f)), iLost ? 0xFFFF9080u : Pal::CYAN);

    const float bodyY = static_cast<float>(pr.top()) + dp(54.0f);
    if (pc.mpMatchType == 1) {
        PixelFont::draw(p, QStringLiteral("TEAM SCORE: %1").arg(teamScore), cx, bodyY + dp(6.0f), ui.ts(15.0f), Pal::GOLD);
    }
    const int cnt = std::max(1, static_cast<int>(ranked.size()));
    const float cardW = std::min(dp(130.0f), (pw - pad * 2.0f - dp(10.0f) * (cnt - 1)) / cnt);
    const float totalW = cardW * cnt + dp(10.0f) * (cnt - 1);
    float sx = cx - totalW * 0.5f;
    const float cardY = bodyY + (pc.mpMatchType == 1 ? dp(28.0f) : dp(10.0f));
    const float cardH = dp(104.0f);
    int rankNo = 0;
    for (const BirdPlayer* b : ranked) {
        ++rankNo;
        const QRectF cr(sx, cardY, cardW, cardH);
        const bool isWin = (b->id == lanWinner);
        ui.panel(p, cr, dp(10.0f), 0x99101850u, isWin ? Pal::GOLD : 0xFF2A3A90u, isWin ? dp(2.5f) : dp(1.5f));
        Sprites::drawBird(p, b->skin, b->hat, static_cast<float>(cr.center().x()), static_cast<float>(cr.top()) + dp(22.0f), 1, 0.0f, dp(1.3f), 1.0f);
        const QString nm = (b->id == myPid()) ? (b->name + QStringLiteral(" (YOU)")) : b->name;
        PixelFont::draw(p, nm, static_cast<float>(cr.center().x()), static_cast<float>(cr.top()) + dp(42.0f),
                        PixelFont::fit(nm, cardW - dp(6.0f), ui.ts(8.0f)), playerColor(b->id));
        PixelFont::draw(p, QStringLiteral("%1 PIPES").arg(b->score), static_cast<float>(cr.center().x()), static_cast<float>(cr.top()) + dp(56.0f), ui.ts(9.0f), Pal::WHITE);
        Sprites::drawCoin(p, static_cast<float>(cr.center().x()) - dp(12.0f), static_cast<float>(cr.top()) + dp(77.0f),
                          static_cast<int>(t * 8.0f), dp(10.0f) / 15.0f, 1.0f);
        PixelFont::draw(p, QStringLiteral("x%1").arg(b->coins), static_cast<float>(cr.center().x()) - dp(3.0f),
                        static_cast<float>(cr.top()) + dp(77.0f) - 3.5f * ui.ts(8.0f), ui.ts(8.0f), Pal::GOLD, PixelFont::LEFT, false);
        PixelFont::draw(p, QStringLiteral("#%1").arg(rankNo), static_cast<float>(cr.left()) + dp(8.0f),
                        static_cast<float>(cr.top()) + dp(6.0f), ui.ts(9.0f), rankNo == 1 ? Pal::GOLD : Pal::GRAY, PixelFont::LEFT, true);
        if (isWin) PixelFont::draw(p, QStringLiteral("WINNER!"), static_cast<float>(cr.center().x()), static_cast<float>(cr.top()) + dp(90.0f), ui.ts(7.0f), Pal::GOLD);
        sx += cardW + dp(10.0f);
    }

    const float btnTop = static_cast<float>(pr.bottom()) - pad - dp(43.0f);
    const float g = dp(10.0f);
    const float bw = (pw - pad * 2.0f - g * 2.0f) / 3.0f;
    float bx = static_cast<float>(pr.left()) + pad;
    const QString rmLabel = (rmBy == myPid())
        ? QStringLiteral("WAITING %1S").arg(static_cast<int>(std::ceil(rmT)))
        : (rmBy >= 0 ? QStringLiteral("ANSWER >>") : QStringLiteral("REMATCH"));
    if (ui.button(p, ID_GO, rc(bx, btnTop, bx + bw, btnTop + dp(43.0f)), rmLabel, Styles::GREEN,
                  static_cast<int>(Ic::RETRY), rmBy < 0, AudioEngine::Confirm)) {
        requestRematch();
    }
    if (rmBy >= 0) PixelFont::draw(p, QStringLiteral("READY %1/%2").arg(rmN).arg(rmNeed), cx, btnTop - dp(14.0f), ui.ts(8.0f), Pal::YELLOW);
    bx += bw + g;
    if (ui.button(p, ID_GO + 1, rc(bx, btnTop, bx + bw, btnTop + dp(43.0f)), QStringLiteral("LOBBY"), Styles::PURPLE, static_cast<int>(Ic::BIRD))) {
        isLanMatch = false;
        worldStage = sv.stage;
        go(Scr::LanLobby);
    }
    bx += bw + g;
    if (ui.button(p, ID_GO + 2, rc(bx, btnTop, bx + bw, btnTop + dp(43.0f)), QStringLiteral("MENU"), Styles::BLUE, static_cast<int>(Ic::HOME))) {
        leaveLanFully();
        go(Scr::Menu);
    }
    drawRematchPanel(p);
}
