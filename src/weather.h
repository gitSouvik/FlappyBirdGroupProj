#pragma once

#include <QPainter>
#include <QString>
#include <functional>

class Weather {
public:
    static constexpr int CLEAR = 0;
    static constexpr int RAIN  = 1;
    static constexpr int WIND  = 2;
    static constexpr int STORM = 3;

    static constexpr float GRAVITY_GAIN = 0.24f;
    static constexpr float WIND_DRAG    = 0.30f;

    int kind = CLEAR;
    int dir = 1;
    float rainI = 0.0f;
    float windI = 0.0f;

    std::function<void(int, int, float)> onBegin;
    std::function<void(float)> onStrike;
    std::function<void()> onThunder;

    void reset(float firstDelay);
    void begin(int k, int d, float dur);
    void strike(float xFrac);
    void update(float dt, bool running, int mode, bool authority);

    float gravMul() const { return 1.0f + GRAVITY_GAIN * rainI; }
    float speedMul() const;
    QString badge() const;

    void drawBack(QPainter& p, float worldW, float worldH, float t) const;
    void drawFront(QPainter& p, float w, float h, float groundPx, float d, float t, bool flashOn, int fx) const;

private:
    static constexpr int DROPS = 120;
    static constexpr int STREAKS = 16;
    static constexpr int LEAVES = 12;
    static constexpr int SEG = 9;
    static constexpr float BOLT_DUR = 0.62f;

    float left_ = 0.0f;
    float cool_ = 18.0f;
    float rainT_ = 0.0f;
    float windT_ = 0.0f;
    float clock_ = 0.0f;
    float strikeIn_ = 0.0f;
    float boltT_ = 0.0f;
    float boltX_ = 0.5f;
    float thunderIn_ = -1.0f;
    float jit_[SEG + 1]{};
    float jit2_[SEG + 1]{};
    quint32 seed_ = 0x2F6E2B1u;

    float rnd();
    float rr(float a, float b);
    void pickEvent(int mode);
    float flashAlpha() const;

    void drawRain(QPainter& p, float w, float h, float groundPx, float d, float t, int fx) const;
    void drawWind(QPainter& p, float w, float h, float d, int fx) const;
    void drawBolt(QPainter& p, float w, float groundPx, float d) const;
};
