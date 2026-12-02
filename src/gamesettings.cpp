#include "gamesettings.h"
#include <algorithm>

void GameConfig::applyPreset(int index) {
    presetIndex = index;
    switch (index) {
        case 0:  // DEFAULT
            gravity = 560.0f; flapStrength = 200.0f; maxFallSpeed = 285.0f;
            pipeGap = 88.0f; pipeSpeed = 120.0f; pipeSpacing = 160.0f;
            livesPerPlayer = 2; mpTargetScore = 0;
            break;
        case 1:  // FLOAT
            gravity = 340.0f; flapStrength = 150.0f; maxFallSpeed = 200.0f;
            pipeGap = 104.0f; pipeSpeed = 96.0f; pipeSpacing = 180.0f;
            livesPerPlayer = 2; mpTargetScore = 0;
            break;
        case 2:  // TWITCH
            gravity = 720.0f; flapStrength = 250.0f; maxFallSpeed = 340.0f;
            pipeGap = 84.0f; pipeSpeed = 150.0f; pipeSpacing = 150.0f;
            livesPerPlayer = 1; mpTargetScore = 0;
            break;
        case 3:  // HARDCORE
            gravity = 640.0f; flapStrength = 215.0f; maxFallSpeed = 300.0f;
            pipeGap = 72.0f; pipeSpeed = 142.0f; pipeSpacing = 144.0f;
            livesPerPlayer = 1; mpTargetScore = 0;
            break;
        case 4:  // PARTY
            gravity = 560.0f; flapStrength = 200.0f; maxFallSpeed = 285.0f;
            pipeGap = 92.0f; pipeSpeed = 125.0f; pipeSpacing = 160.0f;
            livesPerPlayer = 3; mpTargetScore = 15;
            break;
        default:
            break;
    }
}

QJsonObject GameConfig::toJson() const {
    QJsonObject o;
    o.insert(QStringLiteral("gravity"), static_cast<double>(gravity));
    o.insert(QStringLiteral("flapStrength"), static_cast<double>(flapStrength));
    o.insert(QStringLiteral("maxFallSpeed"), static_cast<double>(maxFallSpeed));
    o.insert(QStringLiteral("birdSizeScale"), static_cast<double>(birdSizeScale));
    o.insert(QStringLiteral("pipeGap"), static_cast<double>(pipeGap));
    o.insert(QStringLiteral("pipeSpeed"), static_cast<double>(pipeSpeed));
    o.insert(QStringLiteral("pipeSpacing"), static_cast<double>(pipeSpacing));
    o.insert(QStringLiteral("mpPlayerCount"), mpPlayerCount);
    o.insert(QStringLiteral("mpMatchType"), mpMatchType);
    o.insert(QStringLiteral("mpTargetScore"), mpTargetScore);
    o.insert(QStringLiteral("livesPerPlayer"), livesPerPlayer);
    o.insert(QStringLiteral("respawnInvulnSec"), static_cast<double>(respawnInvulnSec));
    o.insert(QStringLiteral("presetIndex"), presetIndex);
    o.insert(QStringLiteral("mpStage"), mpStage);
    o.insert(QStringLiteral("mpDiff"), mpDiff);
    o.insert(QStringLiteral("weather"), weather);
    o.insert(QStringLiteral("winRule"), winRule);
    o.insert(QStringLiteral("fakePipes"), fakePipes);
    return o;
}

void GameConfig::fromJson(const QJsonObject& o) {
    if (o.contains(QStringLiteral("gravity"))) gravity = static_cast<float>(o.value(QStringLiteral("gravity")).toDouble(gravity));
    if (o.contains(QStringLiteral("flapStrength"))) flapStrength = static_cast<float>(o.value(QStringLiteral("flapStrength")).toDouble(flapStrength));
    if (o.contains(QStringLiteral("maxFallSpeed"))) maxFallSpeed = static_cast<float>(o.value(QStringLiteral("maxFallSpeed")).toDouble(maxFallSpeed));
    if (o.contains(QStringLiteral("birdSizeScale"))) birdSizeScale = static_cast<float>(o.value(QStringLiteral("birdSizeScale")).toDouble(birdSizeScale));
    if (o.contains(QStringLiteral("pipeGap"))) pipeGap = static_cast<float>(o.value(QStringLiteral("pipeGap")).toDouble(pipeGap));
    if (o.contains(QStringLiteral("pipeSpeed"))) pipeSpeed = static_cast<float>(o.value(QStringLiteral("pipeSpeed")).toDouble(pipeSpeed));
    if (o.contains(QStringLiteral("pipeSpacing"))) pipeSpacing = static_cast<float>(o.value(QStringLiteral("pipeSpacing")).toDouble(pipeSpacing));
    if (o.contains(QStringLiteral("mpPlayerCount"))) mpPlayerCount = o.value(QStringLiteral("mpPlayerCount")).toInt(mpPlayerCount);
    if (o.contains(QStringLiteral("mpMatchType"))) mpMatchType = o.value(QStringLiteral("mpMatchType")).toInt(mpMatchType);
    if (o.contains(QStringLiteral("mpTargetScore"))) mpTargetScore = o.value(QStringLiteral("mpTargetScore")).toInt(mpTargetScore);
    if (o.contains(QStringLiteral("livesPerPlayer"))) livesPerPlayer = o.value(QStringLiteral("livesPerPlayer")).toInt(livesPerPlayer);
    if (o.contains(QStringLiteral("respawnInvulnSec"))) respawnInvulnSec = static_cast<float>(o.value(QStringLiteral("respawnInvulnSec")).toDouble(respawnInvulnSec));
    if (o.contains(QStringLiteral("presetIndex"))) presetIndex = o.value(QStringLiteral("presetIndex")).toInt(presetIndex);
    if (o.contains(QStringLiteral("mpStage"))) mpStage = o.value(QStringLiteral("mpStage")).toInt(mpStage);
    if (o.contains(QStringLiteral("mpDiff"))) mpDiff = o.value(QStringLiteral("mpDiff")).toInt(mpDiff);
    if (o.contains(QStringLiteral("weather"))) weather = std::clamp(o.value(QStringLiteral("weather")).toInt(weather), 0, 2);
    if (o.contains(QStringLiteral("winRule"))) winRule = std::clamp(o.value(QStringLiteral("winRule")).toInt(winRule), 0, 2);
    if (o.contains(QStringLiteral("fakePipes"))) fakePipes = std::clamp(o.value(QStringLiteral("fakePipes")).toInt(fakePipes), 0, 1);
}

void GameConfig::save(QSettings& prefs) const {
    prefs.setValue(QStringLiteral("cfg_gravity"), gravity);
    prefs.setValue(QStringLiteral("cfg_flapStrength"), flapStrength);
    prefs.setValue(QStringLiteral("cfg_maxFallSpeed"), maxFallSpeed);
    prefs.setValue(QStringLiteral("cfg_pipeGap"), pipeGap);
    prefs.setValue(QStringLiteral("cfg_pipeSpeed"), pipeSpeed);
    prefs.setValue(QStringLiteral("cfg_pipeSpacing"), pipeSpacing);
    prefs.setValue(QStringLiteral("cfg_mpPlayerCount"), mpPlayerCount);
    prefs.setValue(QStringLiteral("cfg_mpMatchType"), mpMatchType);
    prefs.setValue(QStringLiteral("cfg_mpTargetScore"), mpTargetScore);
    prefs.setValue(QStringLiteral("cfg_lives2"), livesPerPlayer);
    prefs.setValue(QStringLiteral("cfg_presetIndex"), presetIndex);
    prefs.setValue(QStringLiteral("cfg_mpStage"), mpStage);
    prefs.setValue(QStringLiteral("cfg_mpDiff"), mpDiff);
    prefs.setValue(QStringLiteral("cfg_weather"), weather);
    prefs.setValue(QStringLiteral("cfg_winRule"), winRule);
    prefs.setValue(QStringLiteral("cfg_fakePipes"), fakePipes);
}

void GameConfig::load(QSettings& prefs) {
    presetIndex = prefs.value(QStringLiteral("cfg_presetIndex"), 0).toInt();
    gravity = prefs.value(QStringLiteral("cfg_gravity"), 560.0f).toFloat();
    flapStrength = prefs.value(QStringLiteral("cfg_flapStrength"), 200.0f).toFloat();
    maxFallSpeed = prefs.value(QStringLiteral("cfg_maxFallSpeed"), 285.0f).toFloat();
    pipeGap = prefs.value(QStringLiteral("cfg_pipeGap"), 88.0f).toFloat();
    pipeSpeed = prefs.value(QStringLiteral("cfg_pipeSpeed"), 120.0f).toFloat();
    pipeSpacing = prefs.value(QStringLiteral("cfg_pipeSpacing"), 160.0f).toFloat();
    mpPlayerCount = prefs.value(QStringLiteral("cfg_mpPlayerCount"), 2).toInt();
    mpMatchType = prefs.value(QStringLiteral("cfg_mpMatchType"), 0).toInt();
    mpTargetScore = prefs.value(QStringLiteral("cfg_mpTargetScore"), 0).toInt();
    livesPerPlayer = prefs.value(QStringLiteral("cfg_lives2"), 2).toInt();
    mpStage = std::clamp(prefs.value(QStringLiteral("cfg_mpStage"), 0).toInt(), 0, 2);
    mpDiff = std::clamp(prefs.value(QStringLiteral("cfg_mpDiff"), 1).toInt(), 0, 2);
    weather = std::clamp(prefs.value(QStringLiteral("cfg_weather"), 1).toInt(), 0, 2);
    winRule = std::clamp(prefs.value(QStringLiteral("cfg_winRule"), 0).toInt(), 0, 2);
    fakePipes = std::clamp(prefs.value(QStringLiteral("cfg_fakePipes"), 1).toInt(), 0, 1);
}

const QStringList& GameConfig::presetNames() {
    static const QStringList list = {
        QStringLiteral("DEFAULT"), QStringLiteral("FLOAT"), QStringLiteral("TWITCH"),
        QStringLiteral("HARDCORE"), QStringLiteral("PARTY")
    };
    return list;
}

const QStringList& GameConfig::matchTypeNames() {
    static const QStringList list = {
        QStringLiteral("VERSUS"), QStringLiteral("CO-OP")
    };
    return list;
}

const QStringList& GameConfig::winRuleNames() {
    static const QStringList list = {
        QStringLiteral("SCORE"), QStringLiteral("SURVIVOR"), QStringLiteral("TIMED")
    };
    return list;
}

namespace Levels {
static const Def kDefs[COUNT] = {
    {"FIRST FLIGHT",    0,  5, 112.0f,  94.0f, 182.0f,  0.0f, 75},
    {"SPROUT",          0,  8, 106.0f, 100.0f, 178.0f,  0.0f, 70},
    {"CANOPY",          0, 10, 101.0f, 106.0f, 172.0f,  0.0f, 70},
    {"NEON NIGHTS",     1, 12,  98.0f, 112.0f, 168.0f,  0.0f, 65},
    {"GLITCH CITY",     1, 15,  94.0f, 118.0f, 164.0f, 10.0f, 65},
    {"DUNE RUNNER",     2, 18,  91.0f, 122.0f, 160.0f, 12.0f, 65},
    {"MIRAGE",          2, 20,  88.0f, 128.0f, 156.0f, 16.0f, 60},
    {"STORM RIDER",     0, 25,  84.0f, 134.0f, 152.0f, 20.0f, 60},
    {"HYPERDRIVE",      1, 30,  80.0f, 142.0f, 148.0f, 24.0f, 60},
    {"BOSS SKY TYRANT", 2, 40,  77.0f, 150.0f, 144.0f, 28.0f, 55}
};

const Def& def(int i) {
    return kDefs[std::clamp(i, 0, COUNT - 1)];
}

QString rating(int i) {
    if (i < 3) return QStringLiteral("EASY");
    if (i < 6) return QStringLiteral("MEDIUM");
    if (i < 9) return QStringLiteral("HARD");
    return QStringLiteral("INSANE");
}

quint32 ratingColor(int i) {
    if (i < 3) return 0xFF50E860u;
    if (i < 6) return 0xFFF8E040u;
    if (i < 9) return 0xFFFFA020u;
    return 0xFFE83828u;
}
}  // namespace Levels
