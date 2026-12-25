#include "CoverColor.h"

#include <QImage>

#include <array>

namespace {
constexpr int kSampleSize = 48;   // 48×48 = 2304 pixels: enough to tell the colour
constexpr int kHueBuckets = 24;   // hues are grouped in 15° buckets
}

QColor dominantColor(const QImage &source)
{
    if (source.isNull())
        return {};
    const QImage image = source.scaled(kSampleSize, kSampleSize, Qt::IgnoreAspectRatio,
                                       Qt::SmoothTransformation)
                             .convertToFormat(QImage::Format_RGB32);

    // For every hue "bucket" we accumulate a weight and a sum of colours.
    // Pixel weight = saturation × brightness: grey, almost black and almost white pixels
    // (background, text on the cover) weigh almost nothing, while bright coloured ones weigh a lot.
    struct Bucket { double weight = 0, r = 0, g = 0, b = 0; };
    std::array<Bucket, kHueBuckets> buckets{};
    double sumR = 0, sumG = 0, sumB = 0;
    int count = 0;

    for (int y = 0; y < image.height(); ++y) {
        const auto *line = reinterpret_cast<const QRgb *>(image.constScanLine(y));
        for (int x = 0; x < image.width(); ++x) {
            const QColor c = QColor::fromRgb(line[x]);
            sumR += c.redF(); sumG += c.greenF(); sumB += c.blueF();
            ++count;

            const float s = c.hsvSaturationF(), v = c.valueF();
            if (s < 0.2f || v < 0.18f)
                continue;   // grey or almost black: not a hue
            const int hue = c.hsvHue();   // -1 for grey, but greys are already filtered out
            if (hue < 0)
                continue;
            Bucket &bucket = buckets[(hue * kHueBuckets) / 360];
            const double w = double(s) * v * v;   // brightness matters more: dull tones look worse
            bucket.weight += w;
            bucket.r += c.redF() * w;
            bucket.g += c.greenF() * w;
            bucket.b += c.blueF() * w;
        }
    }

    // The "heaviest" bucket together with its neighbours: a hue right on a 15° border should
    // not be split between two buckets and lose.
    int best = -1;
    double bestWeight = 0;
    for (int i = 0; i < kHueBuckets; ++i) {
        const double w = buckets[i].weight + 0.5 * (buckets[(i + 1) % kHueBuckets].weight
                                                    + buckets[(i + kHueBuckets - 1) % kHueBuckets].weight);
        if (w > bestWeight) {
            bestWeight = w;
            best = i;
        }
    }

    QColor result;
    // Very few coloured pixels (a black-and-white cover): just take the average colour.
    if (best < 0 || bestWeight < count * 0.02) {
        result = QColor::fromRgbF(float(sumR / count), float(sumG / count), float(sumB / count));
    } else {
        const Bucket &b = buckets[best];
        result = QColor::fromRgbF(float(b.r / b.weight), float(b.g / b.weight), float(b.b / b.weight));
    }

    // Fit it to the dark UI: saturation at least 0.45 (if there is any colour at all),
    // brightness within 0.55–0.8; otherwise the background either merges with black or screams.
    float h, s, v, a;
    result.getHsvF(&h, &s, &v, &a);
    if (s > 0.12f)
        s = qBound(0.45f, s, 0.85f);
    v = qBound(0.55f, v, 0.8f);
    return QColor::fromHsvF(h, s, v);
}
