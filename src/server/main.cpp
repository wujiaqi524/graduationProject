#include "server/robot_service.h"
#include "common/sqlite_store.h"
#include "common/migrations.h"
#include "common/version.h"
#include <grpcpp/grpcpp.h>
#include <QCoreApplication>
#include <QCommandLineParser>
#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <chrono>
#include <csignal>
#include <iostream>
#include <thread>
namespace {
volatile std::sig_atomic_t stopping = 0;
void requestStop(int) { stopping = 1; }
}
int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    QCoreApplication::setApplicationVersion(palletizing::kServerVersion);
    QCommandLineParser parser;
    parser.setApplicationDescription("Bootstrap simulated device server (loopback only)");
    parser.addHelpOption(); parser.addVersionOption();
    parser.addOption({"listen", "Loopback address, port 0 selects a free port", "endpoint", "127.0.0.1:50051"});
    parser.addOption({"database", "Server SQLite path", "path", "runtime/server.db"});
    parser.addOption({"run-for-ms", "Auto shutdown after this many milliseconds (0=unlimited)", "ms", "0"});
    parser.process(app);
    const auto endpoint = parser.value("listen");
    const auto match = QRegularExpression(QStringLiteral("^127[.]0[.]0[.]1:([0-9]{1,5})$")).match(endpoint);
    bool validDuration = false;
    const auto duration = parser.value("run-for-ms").toLongLong(&validDuration);
    if (!match.hasMatch() || match.captured(1).toUInt() > 65535 || !validDuration || duration < 0) {
        std::cerr << "Invalid loopback endpoint or run duration\n"; return 2;
    }
    const auto path = parser.value("database");
    QString error;
    if (!QDir().mkpath(QFileInfo(path).absolutePath()) ||
        !palletizing::initializeDatabase(path, palletizing::DatabaseKind::Server, &error) ||
        !palletizing::writeSetting(path, "server_version", palletizing::kServerVersion, &error)) {
        std::cerr << "Database initialization failed: " << error.toStdString() << '\n'; return 3;
    }
    palletizing::RobotService service;
    grpc::ServerBuilder builder;
    int selectedPort = 0;
    builder.AddListeningPort(endpoint.toStdString(), grpc::InsecureServerCredentials(), &selectedPort);
    builder.RegisterService(&service);
    auto server = builder.BuildAndStart();
    if (!server || selectedPort == 0) { std::cerr << "Server bind failed\n"; return 4; }
    std::signal(SIGINT, requestStop); std::signal(SIGTERM, requestStop);
    const auto actualEndpoint = QStringLiteral("127.0.0.1:%1").arg(selectedPort);
    const QJsonObject ready{{"event", "server_ready"}, {"endpoint", actualEndpoint},
                            {"version", palletizing::kServerVersion}, {"robots", 2}};
    std::cout << QJsonDocument(ready).toJson(QJsonDocument::Compact).constData() << std::endl;
    const auto started = std::chrono::steady_clock::now();
    while (!stopping && (duration == 0 || std::chrono::steady_clock::now() - started < std::chrono::milliseconds(duration)))
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    server->Shutdown(std::chrono::system_clock::now() + std::chrono::seconds(2));
    server->Wait();
    return 0;
}
