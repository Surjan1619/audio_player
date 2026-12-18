// Tests for picking the "main colour" of a cover. The images are drawn right in the test.

#include "core/CoverColor.h"

#include <QImage>
#include <QPainter>
#include <QTest>

class TestCoverColor : public QObject
{
    Q_OBJECT

private slots:
    // A bright red spot on a grey background: the colour is red, even though there is more grey.
    void colorfulSpotWinsOverGray()
    {
        QImage img(100, 100, QImage::Format_RGB32);
        img.fill(QColor(128, 128, 128));
        QPainter(&img).fillRect(0, 0, 35, 35, QColor(220, 30, 40));
        const QColor c = CoverColor::dominantColor(img);
        QVERIFY(c.isValid());
        QVERIFY2(c.hsvHue() < 15 || c.hsvHue() > 345, qPrintable(c.name()));
    }

    // A black-and-white cover: there is no hue, so we get grey (low saturation).
    void grayscaleStaysGray()
    {
        QImage img(64, 64, QImage::Format_RGB32);
        img.fill(Qt::black);
        QPainter(&img).fillRect(0, 0, 32, 64, Qt::white);
        const QColor c = CoverColor::dominantColor(img);
        QVERIFY(c.hsvSaturationF() < 0.15f);
    }

    // An almost black cover with blue: the result is light enough for a background.
    void darkCoverIsBrightened()
    {
        QImage img(64, 64, QImage::Format_RGB32);
        img.fill(QColor(10, 10, 14));
        QPainter(&img).fillRect(0, 0, 64, 20, QColor(20, 40, 160));
        const QColor c = CoverColor::dominantColor(img);
        QVERIFY(c.valueF() >= 0.54f);
        QVERIFY2(c.hsvHue() > 200 && c.hsvHue() < 260, qPrintable(c.name()));
    }

    void nullImageGivesInvalidColor()
    {
        QVERIFY(!CoverColor::dominantColor(QImage()).isValid());
    }
};

QTEST_GUILESS_MAIN(TestCoverColor)
#include "test_cover_color.moc"
