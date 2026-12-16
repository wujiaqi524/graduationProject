#include "server/robot_service.h"
#include "server/runtime_config.h"
#include "server/structured_logger.h"
#include "server/database_executor.h"
#include "common/version.h"
#include <grpcpp/grpcpp.h>
#include <QCoreApplication>
#include <QCommandLineParser>
#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSqlQuery>
#include <chrono>
#include <csignal>
#include <iostream>
#include <thread>
namespace {
volatile std::sig_atomic_t stopping = 0;
void requestStop(int) { stopping = 1; }
int fail(const char* code, const QString& message, int exitCode) {
    const QJsonObject error{{"event","startup_failed"},{"error_code",code},{"message",message}};
    std::cerr << QJsonDocument(error).toJson(QJsonDocument::Compact).constData() << std::endl;
    return exitCode;
}
}
int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    QCoreApplication::setApplicationVersion(palletizing::kServerVersion);
    QCommandLineParser parser;
    parser.setApplicationDescription("Simulated device server infrastructure (loopback only)");
    parser.addHelpOption(); parser.addVersionOption();
    parser.addOption({"config", "JSON configuration file", "path"});
    parser.addOption({"listen", "Loopback address, port 0 selects a free port", "endpoint"});
    parser.addOption({"database", "Server SQLite path (relative to cwd)", "path"});
    parser.addOption({"data-dir", "Runtime data directory (relative to cwd)", "path"});
    parser.addOption({"log-file", "Structured JSONL log path (relative to cwd)", "path"});
    parser.addOption({"run-for-ms", "Automatic shutdown duration in milliseconds (0=unlimited)", "ms"});
    parser.process(app);
    QMap<QString,QString> overrides;
    for (const auto& item : {std::pair<const char*,const char*>{"listen","listen"}, {"database","database"},
                            {"data-dir","data_directory"}, {"log-file","log_file"}, {"run-for-ms","run_for_ms"}})
        if (parser.isSet(item.first)) overrides[item.second] = parser.value(item.first);
    palletizing::ServerConfig config;
    const auto configured = palletizing::loadServerConfig(parser.value("config"), overrides, &config);
    if (!configured.ok()) return fail(palletizing::runtimeCodeName(configured.code), configured.message, 2);
    if (!QDir().mkpath(config.dataDirectory) || !QDir().mkpath(QFileInfo(config.databasePath).absolutePath()))
        return fail("DATA_DIRECTORY_UNWRITABLE", "Cannot create runtime/database directory", 3);
    palletizing::StructuredLogger logger;
    QString logError;
    if (!logger.open(config.logPath, config.logMaxBytes, config.logBackups, &logError)) return fail("LOG_FAILURE", logError, 3);
    if (!logger.write("info","server_starting",{{"version",palletizing::kServerVersion},{"queue_capacity",config.queueCapacity},
                                              {"busy_timeout_ms",config.busyTimeoutMs}}))
        return fail("LOG_FAILURE", "Cannot write startup record", 3);
    palletizing::DatabaseExecutor database(config.databasePath, palletizing::DatabaseKind::Server,
                                          std::size_t(config.queueCapacity), config.busyTimeoutMs);
    if (!database.startupResult().ok()) {
        logger.write("error","database_start_failed",{{"error_code",palletizing::runtimeCodeName(database.startupResult().code)}});
        return fail(palletizing::runtimeCodeName(database.startupResult().code), database.startupResult().message, 3);
    }
    const auto stored = database.submit([](QSqlDatabase& db) {
        QSqlQuery query(db);
        query.prepare("INSERT INTO bootstrap_settings(key,value) VALUES('server_version',?) ON CONFLICT(key) DO UPDATE SET value=excluded.value");
        query.addBindValue(QString::fromLatin1(palletizing::kServerVersion));
        return query.exec() ? palletizing::RuntimeResult::success() : palletizing::RuntimeResult::failure(
            palletizing::RuntimeCode::StorageFailure, "Cannot persist server version");
    }).get();
    if (!stored.ok()) return fail(palletizing::runtimeCodeName(stored.code), stored.message, 3);
    palletizing::RobotService service;
    grpc::ServerBuilder builder;
    builder.SetSyncServerOption(grpc::ServerBuilder::NUM_CQS, 1);
    builder.SetSyncServerOption(grpc::ServerBuilder::MIN_POLLERS, 1);
    builder.SetSyncServerOption(grpc::ServerBuilder::MAX_POLLERS, 4);
    builder.SetMaxReceiveMessageSize(1024*1024);
    int selectedPort = 0;
    builder.AddListeningPort(config.listen.toStdString(), grpc::InsecureServerCredentials(), &selectedPort);
    builder.RegisterService(&service);
    auto server = builder.BuildAndStart();
    if (!server || selectedPort == 0) {
        logger.write("error","listen_failed",{{"error_code","LISTEN_FAILED"}});
        return fail("LISTEN_FAILED", "Cannot bind requested endpoint", 4);
    }
    std::signal(SIGINT, requestStop); std::signal(SIGTERM, requestStop);
    const auto endpoint = QStringLiteral("127.0.0.1:%1").arg(selectedPort);
    const auto metadata = database.startupResult().value.toMap();
    if (!logger.write("info","server_ready",{{"endpoint",endpoint},{"schema_version",metadata["schema_version"].toInt()},{"robot_count",2}})) {
        server->Shutdown(); return fail("LOG_FAILURE", "Cannot write readiness record", 3);
    }
    const QJsonObject ready{{"event","server_ready"},{"endpoint",endpoint},{"version",palletizing::kServerVersion},
                            {"robots",2},{"database",config.databasePath},{"log_file",config.logPath},
                            {"schema_version",metadata["schema_version"].toInt()},{"journal_mode",metadata["journal_mode"].toString()}};
    std::cout << QJsonDocument(ready).toJson(QJsonDocument::Compact).constData() << std::endl;
    const auto started = std::chrono::steady_clock::now();
    while (!stopping && (config.runForMs == 0 || std::chrono::steady_clock::now() - started < std::chrono::milliseconds(config.runForMs)))
        std::this_thread::sleep_for(std::chrono::milliseconds(25));
    server->Shutdown(std::chrono::system_clock::now() + std::chrono::milliseconds(config.shutdownGraceMs));
    server->Wait(); database.shutdown();
    if (!logger.write("info","server_stopped",{{"reason_code",stopping ? "SIGNAL" : "AUTO_SHUTDOWN"}})) return 5;
    return 0;
}
