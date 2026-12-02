#include "audio.h"

#ifdef HAVE_AUDIO

#include <QFile>
#include <QSoundEffect>
#include <QUrl>
#include <algorithm>
#include <cmath>
#include <vector>

namespace {

struct Synth {
    int rate = 22050;
    std::vector<float> buf;
    quint32 noiseState = 12345u;

    void grow(int n) {
        if (static_cast<int>(buf.size()) < n) buf.resize(static_cast<size_t>(n), 0.0f);
    }

    void tone(int startMs, double f0, double f1, int ms, double vol, double duty = 0.5) {
        const int s0 = startMs * rate / 1000;
        const int n = ms * rate / 1000;
        grow(s0 + n);
        double ph = 0.0;
        const double attack = 0.003 * rate;
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / n;
            const double f = f0 + (f1 - f0) * t;
            ph += f / rate;
            ph -= std::floor(ph);
            const double wave = ph < duty ? 1.0 : -1.0;
            double env = std::min(1.0, (1.0 - t) * 4.0);
            if (i < attack) env *= i / attack;
            buf[static_cast<size_t>(s0 + i)] += static_cast<float>(wave * vol * env);
        }
    }

    void noise(int startMs, int ms, double vol) {
        const int s0 = startMs * rate / 1000;
        const int n = ms * rate / 1000;
        grow(s0 + n);
        for (int i = 0; i < n; ++i) {
            noiseState = noiseState * 1664525u + 1013904223u;
            const double v = ((noiseState >> 16) & 0xFF) / 127.5 - 1.0;
            const double env = 1.0 - static_cast<double>(i) / n;
            buf[static_cast<size_t>(s0 + i)] += static_cast<float>(v * vol * env);
        }
    }

    void rumble(int startMs, int ms, double vol) {
        const int s0 = startMs * rate / 1000;
        const int n = ms * rate / 1000;
        grow(s0 + n);
        double lp = 0.0;
        for (int i = 0; i < n; ++i) {
            noiseState = noiseState * 1664525u + 1013904223u;
            const double v = ((noiseState >> 16) & 0xFF) / 127.5 - 1.0;
            lp += (v - lp) * 0.045;
            const double k = static_cast<double>(i) / n;
            const double att = (i < 400) ? (i / 400.0) : 1.0;
            const double env = att * (1.0 - k) * (1.0 - k) * (0.65 + 0.35 * std::sin(i * 0.0016));
            buf[static_cast<size_t>(s0 + i)] += static_cast<float>(lp * vol * env * 3.4);
        }
    }

    QByteArray wav() const {
        QByteArray pcm;
        pcm.reserve(static_cast<int>(buf.size()) * 2);
        for (float f : buf) {
            const float c = std::clamp(f, -1.0f, 1.0f);
            const qint16 v = static_cast<qint16>(c * 32000.0f);
            pcm.append(static_cast<char>(v & 0xFF));
            pcm.append(static_cast<char>((v >> 8) & 0xFF));
        }
        QByteArray h;
        auto w32 = [&](quint32 v) { for (int i = 0; i < 4; ++i) h.append(static_cast<char>((v >> (8 * i)) & 0xFF)); };
        auto w16 = [&](quint16 v) { h.append(static_cast<char>(v & 0xFF)); h.append(static_cast<char>(v >> 8)); };
        h.append("RIFF", 4);
        w32(36u + static_cast<quint32>(pcm.size()));
        h.append("WAVE", 4);
        h.append("fmt ", 4);
        w32(16);
        w16(1);
        w16(1);
        w32(static_cast<quint32>(rate));
        w32(static_cast<quint32>(rate * 2));
        w16(2);
        w16(16);
        h.append("data", 4);
        w32(static_cast<quint32>(pcm.size()));
        return h + pcm;
    }
};

double midi(int m) { return 440.0 * std::pow(2.0, (m - 69) / 12.0); }

}  // namespace

AudioEngine::AudioEngine(QObject* parent) : QObject(parent) {
    for (int i = 0; i < SfxCount; ++i) next_[i] = 0;
}

AudioEngine::~AudioEngine() = default;

void AudioEngine::init() {
    if (ready_ || !dir_.isValid()) return;

    auto store = [&](const QString& name, const Synth& s) -> QUrl {
        const QString path = dir_.filePath(name + QStringLiteral(".wav"));
        QFile f(path);
        if (f.open(QIODevice::WriteOnly)) {
            f.write(s.wav());
            f.close();
        }
        return QUrl::fromLocalFile(path);
    };
    auto addSfx = [&](Sfx id, const QString& name, const Synth& s, int copies) {
        const QUrl url = store(name, s);
        for (int i = 0; i < copies; ++i) {
            auto* e = new QSoundEffect(this);
            e->setSource(url);
            e->setVolume(std::clamp(baseVol_[id] * sfxVol_, 0.0f, 1.0f));
            pool_[id].push_back(e);
        }
    };

    { Synth s; s.tone(0, 520, 1040, 95, 0.32, 0.5); addSfx(Flap, QStringLiteral("flap"), s, 3); }
    { Synth s; s.tone(0, 988, 988, 70, 0.30); s.tone(70, 1319, 1319, 140, 0.30); addSfx(Score, QStringLiteral("score"), s, 2); }
    { Synth s; s.tone(0, 1319, 1319, 55, 0.28, 0.25); s.tone(55, 1760, 1760, 170, 0.28, 0.25); addSfx(Coin, QStringLiteral("coin"), s, 3); }
    { Synth s; s.noise(0, 170, 0.55); s.tone(0, 320, 60, 240, 0.35); addSfx(Hit, QStringLiteral("hit"), s, 1); }
    { Synth s; s.tone(0, 440, 90, 650, 0.30); addSfx(Die, QStringLiteral("die"), s, 1); }
    { Synth s; s.tone(0, 880, 880, 45, 0.22, 0.25); addSfx(Select, QStringLiteral("select"), s, 2); }
    { Synth s; s.tone(0, 660, 660, 60, 0.28); s.tone(60, 990, 990, 130, 0.28); addSfx(Confirm, QStringLiteral("confirm"), s, 1); }
    { Synth s; const int n[4] = {72, 76, 79, 84}; for (int i = 0; i < 4; ++i) s.tone(i * 70, midi(n[i]), midi(n[i]), 90, 0.28, 0.25); addSfx(Buy, QStringLiteral("buy"), s, 1); }
    { Synth s; s.tone(0, 200, 140, 180, 0.30); addSfx(Denied, QStringLiteral("denied"), s, 1); }
    { Synth s; const int n[6] = {67, 72, 76, 79, 76, 84}; for (int i = 0; i < 6; ++i) s.tone(i * 95, midi(n[i]), midi(n[i]), 120, 0.26, 0.25); addSfx(Trophy, QStringLiteral("trophy"), s, 1); }
    { Synth s; s.noise(0, 70, 0.45); s.rumble(0, 1700, 0.9); s.rumble(350, 1200, 0.5); addSfx(Thunder, QStringLiteral("thunder"), s, 1); }

    {
        Synth s;
        const int step = 160;
        const int lead[32] = {72, 0, 76, 0, 79, 0, 76, 0, 77, 0, 81, 0, 79, 0, 76, 0,
                              74, 0, 77, 0, 81, 0, 77, 0, 76, 79, 72, 0, 67, 0, 0, 0};
        const int roots[4] = {48, 53, 43, 48};
        s.grow(32 * step * s.rate / 1000);
        for (int i = 0; i < 32; ++i) {
            if (lead[i]) s.tone(i * step, midi(lead[i]), midi(lead[i]), step - 20, 0.13, 0.25);
            if (i % 2 == 0) {
                const int b = roots[i / 8] + ((i % 4 == 2) ? 12 : 0);
                s.tone(i * step, midi(b), midi(b), step - 10, 0.16, 0.5);
            } else {
                s.noise(i * step, 28, 0.05);
            }
        }
        const QUrl url = store(QStringLiteral("music"), s);
        music_ = new QSoundEffect(this);
        music_->setSource(url);
        music_->setLoopCount(QSoundEffect::Infinite);
        music_->setVolume(std::clamp(0.35f * musicVol_, 0.0f, 1.0f));
    }

    ready_ = true;
    applyMusic();
}

void AudioEngine::setSfxVol(float v) {
    sfxVol_ = std::clamp(v, 0.0f, 1.0f);
    for (int id = 0; id < SfxCount; ++id) {
        const float vol = std::clamp(baseVol_[id] * sfxVol_, 0.0f, 1.0f);
        for (QSoundEffect* e : pool_[id]) {
            if (e) e->setVolume(vol);
        }
    }
}

void AudioEngine::setMusicOn(bool on) {
    musicOn_ = on;
    applyMusic();
}

void AudioEngine::setMusicVol(float v) {
    musicVol_ = std::clamp(v, 0.0f, 1.0f);
    applyMusic();
}

void AudioEngine::applyMusic() {
    if (!music_) return;
    music_->setVolume(std::clamp(0.35f * musicVol_, 0.0f, 1.0f));
    const bool want = musicOn_ && musicVol_ > 0.0f && !appPaused_;
    if (want && !music_->isPlaying()) {
        music_->play();
    } else if (!want && music_->isPlaying()) {
        music_->stop();
    }
}

void AudioEngine::startMusic() {
    applyMusic();
}

void AudioEngine::play(Sfx s) {
    if (!ready_ || !sfxOn_ || sfxVol_ <= 0.0f || s < 0 || s >= SfxCount) return;
    QVector<QSoundEffect*>& v = pool_[s];
    if (v.isEmpty()) return;
    QSoundEffect* e = v[next_[s]];
    next_[s] = (next_[s] + 1) % v.size();
    e->setVolume(std::clamp(baseVol_[s] * sfxVol_, 0.0f, 1.0f));
    e->play();
}

void AudioEngine::onAppPause() {
    appPaused_ = true;
    applyMusic();
}

void AudioEngine::onAppResume() {
    appPaused_ = false;
    applyMusic();
}

#else

AudioEngine::AudioEngine(QObject* parent) : QObject(parent) {}
AudioEngine::~AudioEngine() = default;
void AudioEngine::init() { ready_ = true; }
void AudioEngine::setSfxVol(float v) { sfxVol_ = v; }
void AudioEngine::setMusicOn(bool on) { musicOn_ = on; }
void AudioEngine::setMusicVol(float v) { musicVol_ = v; }
void AudioEngine::applyMusic() {}
void AudioEngine::play(Sfx) {}
void AudioEngine::startMusic() {}
void AudioEngine::onAppPause() { appPaused_ = true; }
void AudioEngine::onAppResume() { appPaused_ = false; }

#endif
