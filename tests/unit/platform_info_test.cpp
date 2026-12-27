#include <QtTest>
#include <cstdint>
#include "platform_config.h"

class PlatformInfoTest : public QObject {
    Q_OBJECT
private slots:
    void fixedWidthAndTargetMetadata() {
        QVERIFY(std::string(PALLETIZING_PLATFORM_OS).size() > 0);
        QVERIFY(std::string(PALLETIZING_PLATFORM_ARCH).size() > 0);
        QVERIFY(PALLETIZING_PLATFORM_POINTER_BITS == 32 || PALLETIZING_PLATFORM_POINTER_BITS == 64);
        QCOMPARE(sizeof(std::uint32_t), std::size_t(4));
        QCOMPARE(sizeof(std::uint64_t), std::size_t(8));
    }
};

QTEST_MAIN(PlatformInfoTest)
#include "platform_info_test.moc"
