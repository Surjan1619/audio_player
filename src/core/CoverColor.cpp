#include "CoverColor.h"

#include "CachingNetworkFactory.h"

#include <QBuffer>
#include <QCoreApplication>
#include <QImage>
#include <QImageReader>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>

#include <array>
#include <cmath>

namespace {
constexpr int kSampleSize = 48;   // 48×48 = 2304 pixels: enough to tell the colour
constexpr int kHueBuckets = 24;   // hues are grouped in 15° buckets
}

// ---------------- Algorithm ----------------

QColor CoverColor::dominantColor(const QImage &source)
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

// ---------------- CoverColor (QML item) ----------------

CoverColor::CoverColor(QObject *parent)
    : QObject(parent)
{
    connect(CoverColorService::instance(), &CoverColorService::colorReady, this,
            [this](const QUrl &url, const QColor &color) {
                if (url == m_source)
                    setColor(color);
            });
}

void CoverColor::setSource(const QUrl &source)
{
    if (m_source == source)
        return;
    m_source = source;
    emit sourceChanged();

    if (!m_source.isValid() || m_source.isEmpty()) {
        setColor({});
        return;
    }
    const QColor known = CoverColorService::instance()->cached(m_source);
    if (known.isValid()) {
        setColor(known);   // already computed: instant
        return;
    }
    // Keep the old colour while the new one is computed: the background flows smoothly instead of blinking.
    CoverColorService::instance()->request(m_source);
}

void CoverColor::setColor(const QColor &color)
{
    if (m_color == color)
        return;
    m_color = color;
    emit colorChanged();
}

// ---------------- CoverColorService ----------------

CoverColorService *CoverColorService::instance()
{
    static CoverColorService *service = new CoverColorService(QCoreApplication::instance());
    return service;
}

CoverColorService::CoverColorService(QObject *parent)
    : QObject(parent)
    , m_network(CachingNetworkFactory().create(this))   // the same disk cache as the covers
{
}

void CoverColorService::request(const QUrl &url)
{
    if (m_pending.contains(url))
        return;
    m_pending.insert(url, true);

    QNetworkRequest request(url);
    // The cover is most likely already in the disk cache (QML showed it), so take it from there without the network.
    request.setAttribute(QNetworkRequest::CacheLoadControlAttribute, QNetworkRequest::PreferCache);
    QNetworkReply *reply = m_network->get(request);
    connect(reply, &QNetworkReply::finished, this, [this, reply, url] {
        reply->deleteLater();
        m_pending.remove(url);
        if (reply->error() != QNetworkReply::NoError)
            return;   // no cover: the fallback colour stays

        // Ask the decoder to scale the image down right away: JPEG can do this almost for free.
        QByteArray data = reply->readAll();
        QBuffer buffer(&data);
        QImageReader reader(&buffer);
        reader.setScaledSize(QSize(kSampleSize * 2, kSampleSize * 2));
        const QColor color = CoverColor::dominantColor(reader.read());
        if (!color.isValid())
            return;
        if (m_cache.size() > 500)
            m_cache.clear();   // simple protection against unbounded growth
        m_cache.insert(url, color);
        emit colorReady(url, color);
    });
}
