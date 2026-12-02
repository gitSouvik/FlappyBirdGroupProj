#pragma once

#include <QJsonObject>
#include <QSettings>
#include <QString>
#include <QStringList>
#include <QtGlobal>

class GameConfig {
public:
    // Physics
    float gravity = 560.0f;
    float flapStrength = 200.0f;
    float maxFallSpeed = 285.0f;
    float birdSizeScale = 1.0f;

    // Pipes
    float pipeGap = 88.0f;
    float pipeSpeed = 120.0f;
    float pipeSpacing = 160.0f;

    // Multiplayer / Match
    int mpPlayerCount = 2;      // 2..8 players
    int mpMatchType = 0;        // 0 = VERSUS, 1 = CO-OP
    int mpTargetScore = 0;      // 0 = survival, > 0 = target
    int livesPerPlayer = 2;     // 1..5
    float respawnInvulnSec = 1.5f;
    int presetIndex = 0;
    int mpStage = 0;            // 0 jungle, 1 neon, 2 desert (or 3 theatre fallback handled cleanly)
    int mpDiff = 1;             // 0 easy, 1 normal, 2 hard
    int winRule = 0;            // 0 score, 1 survivor, 2 timed
    int fakePipes = 1;          // 1 = ghost pipes that turn solid
    int weather = 1;            // 0 off, 1 normal, 2 stormy

    void applyPreset(int index);
    QJsonObject toJson() const;
    void fromJson(const QJsonObject& o);
    void save(QSettings& prefs) const;
    void load(QSettings& prefs);

    static const QStringList& presetNames();
    static const QStringList& matchTypeNames();
    static const QStringList& winRuleNames();
};

namespace Levels {
static constexpr int COUNT = 10;

struct Def {
    const char* name;
    int stage;
    int goal;
    float gap;
    float speed;
    float spacing;
    float move;
    int coin;
};

const Def& def(int i);
QString rating(int i);
quint32 ratingColor(int i);
}  // namespace Levels
