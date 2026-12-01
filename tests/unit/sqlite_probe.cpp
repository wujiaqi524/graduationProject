#include "common/sqlite_store.h"
#include <QCoreApplication>
#include <iostream>
int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    if (argc != 5) return 2;
    QString error, value;
    const auto args = app.arguments();
    const bool write = args[1] == "write";
    if (!write && args[1] != "read") return 2;
    const bool ok = write ? palletizing::writeSetting(args[2], args[3], args[4], &error)
                          : palletizing::readSetting(args[2], args[3], &value, &error);
    if (!ok) { std::cerr << error.toStdString() << '\n'; return 1; }
    if (!write && value != args[4]) return 3;
    std::cout << (write ? args[4] : value).toStdString() << std::endl;
    return 0;
}
