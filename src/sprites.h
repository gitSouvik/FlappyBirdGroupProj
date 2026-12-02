#pragma once

#include <QImage>
#include <QPainter>
#include <QPixmap>
#include <QString>
#include <QtGlobal>

namespace Sprites {

struct BirdSkin {
    const char* name;
    quint32 body;
    quint32 light;
    quint32 belly;
    quint32 wing;
    quint32 beak;
    quint32 beakDark;
    int speed;
    int flight;
    int size;
    bool bow;
    int price;
    const char* blurb;
};

int birdCount();
const BirdSkin& skin(int i);

int hatCount();
QString hatName(int i);
int hatPrice(int i);
QString hatBlurb(int i);

int trailCount();
QString trailName(int i);
int trailPrice(int i);
QString trailBlurb(int i);

int wingSeq(int n);

void pixEllipse(QPainter& p, int cx, int cy, int rx, int ry, quint32 color);

void drawBird(QPainter& p, int skin, int hat, float cx, float cy, int wing,
              float angle, float unit, float dev = 1.0f, int alpha = 255);

void drawCoin(QPainter& p, float cx, float cy, int frame, float unit, float dev = 1.0f, int alpha = 255);

void drawTrophy(QPainter& p, float cx, float cy, float size, int tier, float dev = 1.0f, int alpha = 255);

void drawHatIcon(QPainter& p, int hat, float cx, float cy, float size, float dev = 1.0f, int alpha = 255);

void drawHeart(QPainter& p, float cx, float cy, float unit, float dev = 1.0f, int alpha = 255);

quint32 mix(quint32 a, quint32 b, float t);

}  // namespace Sprites
