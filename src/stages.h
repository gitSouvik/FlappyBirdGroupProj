#pragma once

#include <QBrush>
#include <QPainter>
#include <QPixmap>
#include <QString>
#include <functional>

namespace Stages {

static constexpr float WORLD_H  = 270.0f;
static constexpr float GROUND_Y = 230.0f;
static constexpr int   TW       = 240;
static constexpr float PIPE_W   = 44.0f;
static constexpr float CAP_H    = 18.0f;

struct Theme {
    QString name;
    QString blurb;
    QPixmap sky;
    QPixmap layer[3];
    float parallax[3]{};
    QPixmap ground;
    QBrush groundBrush;
    quint32 pipeOutline = 0;
    quint32 pipeDark = 0;
    quint32 pipeBody = 0;
    quint32 pipeLight = 0;
    quint32 pipeAccent = 0;
    bool brick = false;
    bool neon = false;
};

void prepare(const std::function<void(float)>& progress = nullptr);
int count();
const Theme& get(int i);

void drawScene(QPainter& p, int stage, float wLogical, float scroll, float drift);
void drawGround(QPainter& p, int stage, float wLogical, float scroll, float bottom = WORLD_H);
void drawPipe(QPainter& p, int stage, float x, float gapTop, float gapBottom);
void drawPreview(QPainter& p, int stage, float wLogical, float scroll, float drift);

}  // namespace Stages
