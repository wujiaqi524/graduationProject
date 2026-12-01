#include "client/monitor_window.h"
#include "common/sqlite_store.h"
#include "common/migrations.h"
#include <QApplication>
#include <QCommandLineParser>
#include <QDir>
#include <QFileInfo>
#include <QTimer>
#include <iostream>
int main(int argc, char** argv) {
    QApplication app(argc, argv);
    QCommandLineParser parser; parser.addHelpOption();
    parser.addOption({"endpoint", "Server endpoint", "endpoint", "127.0.0.1:50051"});
    parser.addOption({"database", "Client SQLite cache", "path", "runtime/client.db"});
    parser.addOption({"smoke", "Query, validate the visible UI, optionally capture and exit"});
    parser.addOption({"screenshot", "PNG output (with --smoke)", "path"});
    parser.process(app);
    const auto database = parser.value("database");
    if (!QDir().mkpath(QFileInfo(database).absolutePath())) return 3;
    QString endpoint = parser.value("endpoint"), cached, error;
    if (!palletizing::initializeDatabase(database, palletizing::DatabaseKind::Client, &error)) {
        std::cerr << "Client database initialization failed: " << error.toStdString() << std::endl; return 3;
    }
    if (!parser.isSet("endpoint") && QFileInfo::exists(database) &&
        palletizing::readSetting(database, "last_endpoint", &cached, &error)) endpoint = cached;
    palletizing::MonitorWindow window(endpoint, database);
    if (parser.isSet("smoke")) {
        QObject::connect(&window, &palletizing::MonitorWindow::connectionFinished, &app, [&](bool ok) {
            QTimer::singleShot(150, &app, [&, ok] {
                bool passed = ok && window.hasDisplayedCapabilities();
                if (parser.isSet("screenshot")) passed = window.grab().save(parser.value("screenshot")) && passed;
                std::cout << (passed ? "CLIENT_SMOKE_PASS" : "CLIENT_SMOKE_FAIL") << std::endl;
                app.exit(passed ? 0 : 1);
            });
        });
        QTimer::singleShot(8000, &app, [&app] { app.exit(4); });
    }
    window.show(); QTimer::singleShot(0, &window, &palletizing::MonitorWindow::connectToServer);
    return app.exec();
}
