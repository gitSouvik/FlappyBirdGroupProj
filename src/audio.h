#pragma once

#include <QObject>
#include <QVector>

#ifdef HAVE_AUDIO
#include <QTemporaryDir>
class QSoundEffect;
#endif

class AudioEngine : public QObject {
    Q_OBJECT
public:
    enum Sfx {
        Flap = 0, Score, Coin, Hit, Die, Select, Confirm, Buy, Denied, Trophy, Thunder, SfxCount
    };

    explicit AudioEngine(QObject* parent = nullptr);
    ~AudioEngine() override;

    void init();
    bool isReady() const { return ready_; }

    void setSfxOn(bool on) { sfxOn_ = on; }
    void setSfxVol(float v);
    void setMusicOn(bool on);
    void setMusicVol(float v);
    void applyMusic();
    void play(Sfx s);
    void startMusic();

    void onAppPause();
    void onAppResume();

private:
    bool ready_ = false;
    bool sfxOn_ = true;
    float sfxVol_ = 1.0f;
    bool musicOn_ = true;
    float musicVol_ = 0.7f;
    bool appPaused_ = false;
#ifdef HAVE_AUDIO
    QTemporaryDir dir_;
    QVector<QSoundEffect*> pool_[SfxCount];
    float baseVol_[SfxCount] = {0.6f, 0.7f, 0.7f, 0.8f, 0.7f, 0.5f, 0.6f, 0.7f, 0.6f, 0.7f, 0.95f};
    int next_[SfxCount]{};
    QSoundEffect* music_ = nullptr;
#endif
};
