#include <QtTest>
#include "client/monitor_window.h"
#include <QChartView>
#include <QChart>
#include <QLineSeries>
class ChartTest : public QObject {
    Q_OBJECT
private slots:
    void renderCurve() {
        palletizing::MonitorWindow window("127.0.0.1:1", ":memory:");
        window.show();
        auto* view = window.findChild<QChartView*>("trendChart");
        QVERIFY(view);
        auto* chart = view->chart();
        QCOMPARE(chart->series().size(), 1);
        auto* series = qobject_cast<QLineSeries*>(chart->series().front());
        QVERIFY(series);
        QTest::qWait(80);
        QCOMPARE(series->count(), 20);
        QCOMPARE(series->at(1), QPointF(1, 12));
        const auto image = view->grab().toImage();
        QVERIFY(!image.isNull()); QCOMPARE(image.size(), view->size());
        const auto lineColor = series->pen().color();
        int matchingPixels = 0;
        for (int y = 0; y < image.height(); ++y)
            for (int x = 0; x < image.width(); ++x)
                if (image.pixelColor(x,y) == lineColor) ++matchingPixels;
        QVERIFY2(matchingPixels > 100, "Rendered series pixels missing");
    }
};
QTEST_MAIN(ChartTest)
#include "chart_test.moc"
