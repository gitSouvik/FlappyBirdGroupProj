#include "sprites.h"
#include <QHash>
#include <QMap>
#include <algorithm>
#include <cmath>
#include <vector>

namespace Sprites {

namespace {

inline QColor argbCol(quint32 c) {
    return QColor((c >> 16) & 0xFF, (c >> 8) & 0xFF, c & 0xFF, (c >> 24) & 0xFF);
}

const BirdSkin kSkins[4] = {
    {"ORAN",  0xFFF8A828u, 0xFFFFD860u, 0xFFFCE8B0u, 0xFFFFFFFFu, 0xFFF86818u, 0xFFB03010u, 8, 8, 5, false,   0, "THE CLASSIC. WELL BALANCED."},
    {"BUB",   0xFF50C038u, 0xFF98F078u, 0xFFE0F8B8u, 0xFFE8FFD8u, 0xFFF8A020u, 0xFFB86010u, 6, 7, 7, false,  80, "BIG AND CHILL. SLOW PIPES."},
    {"PIP",   0xFFF878B8u, 0xFFFCB8DCu, 0xFFFFE4F2u, 0xFFFFFFFFu, 0xFFF89020u, 0xFFB86010u, 7, 9, 4, true,  150, "TINY HITBOX. SUPER FLAPS."},
    {"CHIRP", 0xFF48A0F0u, 0xFF98D0FFu, 0xFFE0F0FFu, 0xFFFFFFFFu, 0xFFF8A020u, 0xFFB86010u, 9, 6, 5, false, 120, "FAST AND FURIOUS."}
};

const char* const kHatNames[9] = {
    "NO HAT", "TOP HAT", "CROWN", "AFRO", "SPINES", "PARTY", "WIZARD", "HALO", "SHADES"
};
const int kHatPrices[9] = {0, 50, 150, 80, 100, 60, 200, 250, 120};
const char* const kHatBlurbs[9] = {
    "BARE HEADED.", "VERY DISTINGUISHED.", "ROYAL FLAPPING.", "GROOVY, BABY.", "PUNK ROCK ENERGY.",
    "EVERY RUN IS A PARTY.", "MAGICAL FLAPS ONLY.", "ANGELIC. MOSTLY.", "TOO COOL FOR PIPES."
};
const int kHatOff[9][2] = {
    {0, 0}, {2, -5}, {3, -5}, {1, -5}, {2, -3}, {3, -5}, {3, -6}, {3, -6}, {5, 2}
};

const char* const kTrailNames[6] = {
    "NO TRAIL", "SPARKLE", "FLAME", "RAINBOW", "BUBBLES", "HEARTS"
};
const int kTrailPrices[6] = {0, 40, 90, 150, 70, 120};
const char* const kTrailBlurbs[6] = {
    "CLEAN AIR.", "A GLITTERY WAKE.", "HOT STUFF. LITERALLY.", "TASTE THE RAINBOW.", "POP POP POP.", "SPREAD THE LOVE."
};

const char* const kBodyRows[] = {
    "....KKKKKK.......",
    "..KKBBBBBBKKK....",
    ".KBBLLLBBBBWWKK..",
    "KBBLLLBBBBWWWPWK.",
    "KBLLBBBBBBWWWWWK.",
    "KBBBBBBBBBBKKKKKK",
    "KKBBBBBBBBKOOOOOK",
    ".KKYYYYYBBKRRRRRK",
    "..KKYYYYYYYKKKKK.",
    "...KKYYYYYYYK....",
    ".....KKKKKKK....."
};
const char* const kWingUp[]   = {"..KKK..", ".KNNNK.", "KNNNNK.", ".KKKK.."};
const char* const kWingMid[]  = {".KKKKK.", "KNNNNNK", ".KKKKK."};
const char* const kWingDown[] = {".KKKK..", "KNNNNK.", ".KNNNK.", "..KKK.."};
const int kWingY[3] = {3, 5, 6};

template <size_t N>
QImage fromRows(const char* const (&rows)[N], const QMap<char, quint32>& pal) {
    int w = 1;
    for (size_t y = 0; y < N; ++y) {
        const int len = static_cast<int>(strlen(rows[y]));
        if (len > w) w = len;
    }
    QImage img(w, static_cast<int>(N), QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    for (size_t y = 0; y < N; ++y) {
        auto* dst = reinterpret_cast<QRgb*>(img.scanLine(static_cast<int>(y)));
        const char* r = rows[y];
        for (int x = 0; r[x] != '\0'; ++x) {
            auto it = pal.constFind(r[x]);
            if (it != pal.constEnd()) dst[x] = qPremultiply(it.value());
        }
    }
    return img;
}

QMap<char, quint32> birdPal(const BirdSkin& s) {
    return {
        {'K', 0xFF202028u}, {'B', s.body}, {'L', s.light}, {'Y', s.belly},
        {'N', s.wing}, {'W', 0xFFFFFFFFu}, {'P', 0xFF101018u}, {'O', s.beak}, {'R', s.beakDark}
    };
}

const QImage& hatImage(int i) {
    static QImage cache[9];
    static bool init[9]{};
    const int idx = std::clamp(i, 0, 8);
    if (!init[idx]) {
        init[idx] = true;
        const quint32 k = 0xFF202028u;
        const quint32 red = 0xFFD82828u;
        const quint32 gold = 0xFFF8D020u;
        static const char* const kTopHat[] = {"..KKKKK..", ".KRRRRRK.", ".KRRRRRK.", ".KGGGGGK.", "KRRRRRRRK", "KKKKKKKKK"};
        static const char* const kCrown[]  = {"G...G...G", "GG.GGG.GG", "GGGGGGGGG", "GGRGJGRGG", "GGGGGGGGG", "ggggggggg"};
        static const char* const kAfro[]   = {"...hhhhh...", ".hhhhhhhhh.", "hhhHhhhhhhh", "hhHHhhhhhhh", "hhhhhhhhhhh", ".hhhhhhhhh."};
        static const char* const kSpine[]  = {"S..S..S..", "SS.SS.SS.", "SSSSSSSSS", "sssssssss"};
        static const char* const kParty[]  = {"....W....", "...KPK...", "...KPK...", "..KPYPK..", "..KPYPK..", ".KPYPYPK."};
        static const char* const kWizard[] = {"....K....", "...KBK...", "...BSB...", "..KBBBK..", "..KBBSB..", ".KBBBBBK.", "KKKKKKKKK"};
        static const char* const kHalo[]   = {".GGGGG.", "GggggGG", ".GGGGG."};
        static const char* const kShades[] = {"....KKKKKK.", "KKKKKWKKKKK", "....KKKKK.."};
        switch (idx) {
            case 1: cache[idx] = fromRows(kTopHat, {{'K', k}, {'R', red}, {'G', gold}}); break;
            case 2: cache[idx] = fromRows(kCrown, {{'G', gold}, {'g', 0xFFB88810u}, {'R', 0xFFE02828u}, {'J', 0xFF30B8E8u}}); break;
            case 3: cache[idx] = fromRows(kAfro, {{'h', 0xFF5A3418u}, {'H', 0xFF7C4C28u}}); break;
            case 4: cache[idx] = fromRows(kSpine, {{'S', 0xFFA860F0u}, {'s', 0xFF6830B0u}}); break;
            case 5: cache[idx] = fromRows(kParty, {{'K', k}, {'P', 0xFFF0409Cu}, {'Y', 0xFFF8E040u}, {'W', 0xFFFFFFFFu}}); break;
            case 6: cache[idx] = fromRows(kWizard, {{'K', k}, {'B', 0xFF4A3CC0u}, {'S', 0xFFF8E040u}}); break;
            case 7: cache[idx] = fromRows(kHalo, {{'G', 0xFFFFF080u}, {'g', 0xFFF8C830u}}); break;
            case 8: cache[idx] = fromRows(kShades, {{'K', 0xFF101018u}, {'W', 0xFF8090C0u}}); break;
            default:
                cache[idx] = QImage(1, 1, QImage::Format_ARGB32_Premultiplied);
                cache[idx].fill(Qt::transparent);
                break;
        }
    }
    return cache[idx];
}

const QImage& heartImage() {
    static QImage img;
    static bool ready = false;
    if (!ready) {
        ready = true;
        static const char* const kHeart[] = {".PP.PP.", "PHPPPPP", "PPPPPPP", ".PPPPP.", "..PPP..", "...P..."};
        img = fromRows(kHeart, {{'P', 0xFFF84878u}, {'H', 0xFFFFB8D0u}});
    }
    return img;
}

const QImage& coinImage(int frame) {
    static QImage frames[4];
    static bool init[4]{};
    const int f = frame & 3;
    if (!init[f]) {
        init[f] = true;
        static constexpr int coinRx[4] = {4, 3, 1, 3};
        QImage img(13, 15, QImage::Format_ARGB32_Premultiplied);
        img.fill(Qt::transparent);
        QPainter p(&img);
        const int rx = coinRx[f];
        pixEllipse(p, 6, 7, rx + 1, 6, 0xFF603800u);
        pixEllipse(p, 6, 7, rx, 5, 0xFFF8C818u);
        if (rx >= 3) {
            p.fillRect(6 - rx + 1, 4, 1, 5, argbCol(0xFFFFF080u));
            p.fillRect(6, 5, 1, 4, argbCol(0xFFC08810u));
        }
        frames[f] = img;
    }
    return frames[f];
}

const QImage& trophyImage(int tier) {
    static QImage cache[4];
    static bool init[4]{};
    const int t = std::clamp(tier, 0, 3);
    if (!init[t]) {
        init[t] = true;
        static const char* const kTrophy[] = {
            ".KKKKKKKKKK.", "KKGGGGGGGGKK", "K.KGHGGGGK.K", "K.KGHGGGGK.K",
            ".KKGHGGGGKK.", "..KGGGGGGK..", "...KGGGGK...", "....KGGK....",
            "....KGGK....", "....KGGK....", "...KKGGKK...", "..KKKKKKKK.."
        };
        static constexpr quint32 mainC[4] = {0xFFF8C820u, 0xFFB8C0D0u, 0xFFC07030u, 0xFF505868u};
        static constexpr quint32 hiC[4]   = {0xFFFFF090u, 0xFFF0F4FFu, 0xFFF0A860u, 0xFF687080u};
        QImage img = fromRows(kTrophy, {{'K', 0xFF202028u}, {'G', mainC[t]}, {'H', hiC[t]}});
        if (t == 3) {
            QPainter p(&img);
            p.fillRect(4, 2, 4, 4, argbCol(0xFF181828u));
            p.fillRect(5, 3, 2, 3, argbCol(0xFF505868u));
            p.fillRect(3, 5, 6, 6, argbCol(0xFF181828u));
            p.fillRect(4, 6, 4, 4, argbCol(0xFFB0B8C8u));
            p.fillRect(6, 7, 1, 2, argbCol(0xFF181828u));
        }
        cache[t] = img;
    }
    return cache[t];
}

const QImage& compositeBird(int skinIdx, int hatIdx, int wingIdx) {
    static QHash<int, QImage> birdCache;
    const int key = (skinIdx * 16 + hatIdx) * 4 + wingIdx;
    auto it = birdCache.constFind(key);
    if (it != birdCache.constEnd()) return it.value();

    static constexpr int PAD_L = 4;
    static constexpr int PAD_T = 10;
    const BirdSkin& s = kSkins[skinIdx];
    const auto pal = birdPal(s);

    QImage bmp(25, 25, QImage::Format_ARGB32_Premultiplied);
    bmp.fill(Qt::transparent);
    QPainter p(&bmp);
    p.drawImage(PAD_L, PAD_T, fromRows(kBodyRows, pal));
    if (wingIdx == 0)      p.drawImage(PAD_L + 2, PAD_T + kWingY[0], fromRows(kWingUp, pal));
    else if (wingIdx == 1) p.drawImage(PAD_L + 2, PAD_T + kWingY[1], fromRows(kWingMid, pal));
    else                   p.drawImage(PAD_L + 2, PAD_T + kWingY[2], fromRows(kWingDown, pal));

    if (s.bow) {
        p.fillRect(PAD_L + 2, PAD_T - 2, 3, 3, argbCol(0xFFE83058u));
        p.fillRect(PAD_L + 6, PAD_T - 2, 3, 3, argbCol(0xFFE83058u));
        p.fillRect(PAD_L + 5, PAD_T - 1, 1, 1, argbCol(0xFF901030u));
    }
    if (hatIdx > 0 && hatIdx < hatCount()) {
        p.drawImage(PAD_L + kHatOff[hatIdx][0], PAD_T + kHatOff[hatIdx][1], hatImage(hatIdx));
    }
    p.end();
    return birdCache.insert(key, bmp).value();
}

const QPixmap& scaledPixmap(const QImage& src, int sc) {
    static QHash<quint64, QPixmap> cache;
    const int s = std::clamp(sc, 1, 24);
    const quint64 key = (static_cast<quint64>(src.cacheKey()) << 6) | static_cast<quint64>(s);
    auto it = cache.constFind(key);
    if (it != cache.constEnd()) return it.value();
    QImage scaled = (s <= 1) ? src : src.scaled(src.width() * s, src.height() * s, Qt::IgnoreAspectRatio, Qt::FastTransformation);
    return cache.insert(key, QPixmap::fromImage(scaled)).value();
}

void blit(QPainter& p, const QImage& src, float x, float y, float unit, float dev, int alpha) {
    const int s = std::clamp(static_cast<int>(std::ceil(unit * dev - 0.001f)), 1, 24);
    const QPixmap& sb = scaledPixmap(src, s);
    const float f = unit / static_cast<float>(s);
    const bool exact = std::abs(f * dev - 1.0f) < 0.002f;
    p.save();
    p.setOpacity(p.opacity() * (std::clamp(alpha, 0, 255) / 255.0));
    p.setRenderHint(QPainter::SmoothPixmapTransform, !exact);
    p.translate(x, y);
    if (!exact) p.scale(f, f);
    p.drawPixmap(0, 0, sb);
    p.restore();
}

}  // namespace

int birdCount() { return 4; }
const BirdSkin& skin(int i) { return kSkins[std::clamp(i, 0, 3)]; }

int hatCount() { return 9; }
QString hatName(int i) { return QString::fromLatin1(kHatNames[std::clamp(i, 0, 8)]); }
int hatPrice(int i) { return kHatPrices[std::clamp(i, 0, 8)]; }
QString hatBlurb(int i) { return QString::fromLatin1(kHatBlurbs[std::clamp(i, 0, 8)]); }

int trailCount() { return 6; }
QString trailName(int i) { return QString::fromLatin1(kTrailNames[std::clamp(i, 0, 5)]); }
int trailPrice(int i) { return kTrailPrices[std::clamp(i, 0, 5)]; }
QString trailBlurb(int i) { return QString::fromLatin1(kTrailBlurbs[std::clamp(i, 0, 5)]); }

int wingSeq(int n) {
    switch (n & 3) {
        case 0: return 0;
        case 1: return 1;
        case 2: return 2;
        default: return 1;
    }
}

void pixEllipse(QPainter& p, int cx, int cy, int rx, int ry, quint32 color) {
    const QColor col = argbCol(color);
    for (int dy = -ry; dy <= ry; ++dy) {
        const double t = (ry != 0) ? static_cast<double>(dy) / ry : 0.0;
        const int w = static_cast<int>(rx * std::sqrt(std::max(0.0, 1.0 - t * t)));
        p.fillRect(cx - w, cy + dy, w * 2 + 1, 1, col);
    }
}

void drawBird(QPainter& p, int skinIdx, int hatIdx, float cx, float cy, int wing,
              float angle, float unit, float dev, int alpha) {
    static constexpr float ORG_X = 12.5f;
    static constexpr float ORG_Y = 15.5f;
    const QImage& bmp = compositeBird(std::clamp(skinIdx, 0, 3), std::clamp(hatIdx, 0, 8), std::clamp(wing, 0, 2));
    const int s = std::clamp(static_cast<int>(std::ceil(unit * dev - 0.001f)), 1, 24);
    const QPixmap& sb = scaledPixmap(bmp, s);
    const float f = unit / static_cast<float>(s);
    const bool exact = (angle == 0.0f) && std::abs(f * dev - 1.0f) < 0.002f;

    p.save();
    p.setOpacity(p.opacity() * (std::clamp(alpha, 0, 255) / 255.0));
    p.setRenderHint(QPainter::SmoothPixmapTransform, !exact);
    p.translate(cx, cy);
    if (angle != 0.0f) p.rotate(angle);
    if (std::abs(f - 1.0f) > 0.0005f) p.scale(f, f);
    p.drawPixmap(QPointF(-ORG_X * s, -ORG_Y * s), sb);
    p.restore();
}

void drawCoin(QPainter& p, float cx, float cy, int frame, float unit, float dev, int alpha) {
    blit(p, coinImage(frame), cx - 6.5f * unit, cy - 7.5f * unit, unit, dev, alpha);
}

void drawTrophy(QPainter& p, float cx, float cy, float size, int tier, float dev, int alpha) {
    const float unit = size / 12.0f;
    blit(p, trophyImage(tier), cx - 6.0f * unit, cy - 6.0f * unit, unit, dev, alpha);
}

void drawHatIcon(QPainter& p, int hat, float cx, float cy, float size, float dev, int alpha) {
    const QImage& b = hatImage(hat);
    const float unit = size / static_cast<float>(std::max(b.width(), b.height()));
    blit(p, b, cx - b.width() * unit * 0.5f, cy - b.height() * unit * 0.5f, unit, dev, alpha);
}

void drawHeart(QPainter& p, float cx, float cy, float unit, float dev, int alpha) {
    const QImage& b = heartImage();
    blit(p, b, cx - b.width() * unit * 0.5f, cy - b.height() * unit * 0.5f, unit, dev, alpha);
}

quint32 mix(quint32 a, quint32 b, float t) {
    const float k = std::clamp(t, 0.0f, 1.0f);
    const int ar = static_cast<int>((a >> 16) & 0xFFu), ag = static_cast<int>((a >> 8) & 0xFFu), ab = static_cast<int>(a & 0xFFu);
    const int br = static_cast<int>((b >> 16) & 0xFFu), bg = static_cast<int>((b >> 8) & 0xFFu), bb = static_cast<int>(b & 0xFFu);
    const int r = static_cast<int>(ar + (br - ar) * k);
    const int g = static_cast<int>(ag + (bg - ag) * k);
    const int bl = static_cast<int>(ab + (bb - ab) * k);
    return 0xFF000000u | (static_cast<quint32>(r) << 16) | (static_cast<quint32>(g) << 8) | static_cast<quint32>(bl);
}

}  // namespace Sprites
