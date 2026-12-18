// Тесты выбора «главного цвета» обложки. Картинки рисуем прямо в тесте.

#include "core/CoverColor.h"

#include <QImage>
#include <QPainter>
#include <QTest>

class TestCoverColor : public QObject
{
    Q_OBJECT

private slots:
    // Яркое красное пятно на сером фоне: цвет — красный, хотя серого больше.
    void colorfulSpotWinsOverGray()
    {
        QImage img(100, 100, QImage::Format_RGB32);
        img.fill(QColor(128, 128, 128));
        QPainter(&img).fillRect(0, 0, 35, 35, QColor(220, 30, 40));
        const QColor c = CoverColor::dominantColor(img);
        QVERIFY(c.isValid());
        QVERIFY2(c.hsvHue() < 15 || c.hsvHue() > 345, qPrintable(c.name()));
    }

    // Чёрно-белая обложка: оттенка нет — получаем серый (низкая насыщенность).
    void grayscaleStaysGray()
    {
        QImage img(64, 64, QImage::Format_RGB32);
        img.fill(Qt::black);
        QPainter(&img).fillRect(0, 0, 32, 64, Qt::white);
        const QColor c = CoverColor::dominantColor(img);
        QVERIFY(c.hsvSaturationF() < 0.15f);
    }

    // Почти чёрная обложка с синим: результат достаточно светлый для фона.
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
