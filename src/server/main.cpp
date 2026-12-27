#include "server/robot_service.h"
#include "server/recipe_service.h"
#include "server/history_service.h"
#include "server/task_service.h"
#include "server/auth_services.h"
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
#include <limits>
#include "platform_config.h"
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
    QCoreApplication::setOrganizationName("GraduationProject");
    QCoreApplication::setApplicationName("palletizing_server");
    QCommandLineParser parser;
    parser.setApplicationDescription("Simulated device server infrastructure (loopback only)");
    parser.addHelpOption(); parser.addVersionOption();
    parser.addOption({"config", "JSON configuration file", "path"});
    parser.addOption({"listen", "Loopback address, port 0 selects a free port", "endpoint"});
    parser.addOption({"database", "Server SQLite path (relative to cwd)", "path"});
    parser.addOption({"data-dir", "Runtime data directory (relative to cwd)", "path"});
    parser.addOption({"log-file", "Structured JSONL log path (relative to cwd)", "path"});
    parser.addOption({"run-for-ms", "Automatic shutdown duration in milliseconds (0=unlimited)", "ms"});
    parser.addOption({"auth-key-file","Private authentication keyring path (relative to cwd)","path"});
    parser.addOption({"simulation-preview","Synthetic motion preview without placement/checkpoint writes"});
    parser.addOption({"initialize-admin","One-time local initialization; reads password/display_name JSON from stdin, then exits","username"});
    parser.process(app);
    QMap<QString,QString> overrides;
    for (const auto& item : {std::pair<const char*,const char*>{"listen","listen"}, {"database","database"},
                            {"data-dir","data_directory"}, {"log-file","log_file"}, {"run-for-ms","run_for_ms"}, {"auth-key-file","auth_key_file"}})
        if (parser.isSet(item.first)) overrides[item.second] = parser.value(item.first);
    palletizing::ServerConfig config;
    const auto configured = palletizing::loadServerConfig(parser.value("config"), overrides, &config);
    if (!configured.ok()) return fail(palletizing::runtimeCodeName(configured.code), configured.message, 2);
    if(parser.isSet("simulation-preview"))config.simulationCommitPlacements=false;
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
    const auto accounts=database.submit([](QSqlDatabase& db) {
        QSqlQuery q(db);if(!q.exec("SELECT count(*) FROM users")||!q.next())return palletizing::RuntimeResult::failure(palletizing::RuntimeCode::StorageFailure,"Cannot check account initialization");
        return palletizing::RuntimeResult::success(q.value(0));
    },palletizing::DatabaseWorkMode::ReadOnly).get();
    if(!accounts.ok())return fail("STORAGE_FAILURE","Cannot check account initialization",3);
    const bool initialized=accounts.value.toLongLong()>0;
    if(parser.isSet("initialize-admin") && initialized)return fail("ALREADY_INITIALIZED","Administrator initialization already completed",6);
    palletizing::AuthKeys keys;QString keyError;
    try {
        if(!keys.load(config.authKeyPath,parser.isSet("initialize-admin"),&keyError) || (initialized&&!keys.available()))
            return fail("KEY_FAILURE","Authentication key file missing, invalid or not private",6);
    }catch(...){return fail("KEY_FAILURE","Cannot initialize authentication keys",6);}
    std::unique_ptr<palletizing::AuthManager> authOwner;
    try {authOwner=std::make_unique<palletizing::AuthManager>(database,std::move(keys),palletizing::AuthOptions{config.passwordIterations,config.sessionTtlSeconds*1000});}
    catch(...){return fail("AUTH_FAILURE","Cannot initialize authentication runtime",6);}
    auto& authentication=*authOwner;
    if(parser.isSet("initialize-admin")) {
        // Passwords are never accepted in argv, environment variables or configuration.
        std::string input;char value;
        while(std::cin.get(value)) {input.push_back(value);if(input.size()>4096)return fail("INVALID_INITIALIZATION","Initialization input exceeds limit",2);}
        const auto document=QJsonDocument::fromJson(QByteArray::fromStdString(input));
        if(!document.isObject())return fail("INVALID_INITIALIZATION","Expected initialization JSON on stdin",2);
        const auto object=document.object();
        if(object.size()!=2 || !object["password"].isString() || !object["display_name"].isString())return fail("INVALID_INITIALIZATION","Expected password and display_name fields",2);
        try {
            const auto result=authentication.initializeAdmin(parser.value("initialize-admin").toStdString(),object["password"].toString().toStdString(),object["display_name"].toString().toStdString());
            if(!result.ok())return fail("INITIALIZATION_REFUSED",QString::fromStdString(result.message),6);
        }catch(...){return fail("INITIALIZATION_FAILED","Administrator initialization failed",6);}
        std::cout << "{\"event\":\"administrator_initialized\"}" << std::endl;
        database.shutdown();return 0;
    }
    palletizing::RobotCatalog catalog(database,authentication,config.robots);
    const auto registered=catalog.initialize();
    if(!registered.ok())return fail(palletizing::runtimeCodeName(registered.code),registered.message,3);
    palletizing::AuthService authService(authentication);
    palletizing::UserService userService(authentication);
    palletizing::RecipeCatalog recipeCatalog(authentication);
    palletizing::RecipeService recipeService(recipeCatalog);
    palletizing::TaskCatalog taskCatalog(authentication,config.robots);
    const auto recovered=taskCatalog.recover(database);
    if(!recovered.ok())return fail("TASK_RECOVERY_FAILURE",recovered.message,3);
    palletizing::SimulationRuntime simulation(database,authentication,taskCatalog,config.robots,config.simulationSeed,config.simulationCommitPlacements);
    const auto simulated=simulation.initialize();
    if(!simulated.ok())return fail("SIMULATION_FAILURE",simulated.message,3);
    palletizing::RobotService service(authentication,catalog,simulation);
    palletizing::TaskService taskService(taskCatalog,authentication);
    palletizing::AlarmCatalog alarmCatalog(authentication);
    palletizing::ProtectedAlarmService alarmService(authentication,alarmCatalog);
    palletizing::HistoryCatalog historyCatalog(authentication);
    palletizing::HistoryService historyService(historyCatalog,authentication);
    palletizing::SimulatorCatalog simulatorCatalog(authentication);
    palletizing::ProtectedSimulatorService simulatorService(authentication,simulatorCatalog);
    grpc::ServerBuilder builder;
    builder.SetSyncServerOption(grpc::ServerBuilder::NUM_CQS, 1);
    builder.SetSyncServerOption(grpc::ServerBuilder::MIN_POLLERS, 1);
    builder.SetSyncServerOption(grpc::ServerBuilder::MAX_POLLERS, 4);
    builder.SetMaxReceiveMessageSize(1024*1024);
    int selectedPort = 0;
    builder.AddListeningPort(config.listen.toStdString(), grpc::InsecureServerCredentials(), &selectedPort);
    builder.RegisterService(&service);
    builder.RegisterService(&authService);builder.RegisterService(&userService);
    builder.RegisterService(&recipeService);builder.RegisterService(&taskService);builder.RegisterService(&alarmService);
    builder.RegisterService(&historyService);builder.RegisterService(&simulatorService);
    auto server = builder.BuildAndStart();
    if (!server || selectedPort == 0) {
        logger.write("error","listen_failed",{{"error_code","LISTEN_FAILED"}});
        return fail("LISTEN_FAILED", "Cannot bind requested endpoint", 4);
    }
    std::signal(SIGINT, requestStop); std::signal(SIGTERM, requestStop);
    const auto endpoint = QStringLiteral("127.0.0.1:%1").arg(selectedPort);
    const auto metadata = database.startupResult().value.toMap();
    if (!logger.write("info","server_ready",{{"endpoint",endpoint},{"schema_version",metadata["schema_version"].toInt()},{"robot_count",catalog.size()},{"platform_os",PALLETIZING_PLATFORM_OS},{"platform_arch",PALLETIZING_PLATFORM_ARCH},{"pointer_bits",PALLETIZING_PLATFORM_POINTER_BITS}})) {
        server->Shutdown(); return fail("LOG_FAILURE", "Cannot write readiness record", 3);
    }
    const QJsonObject ready{{"event","server_ready"},{"endpoint",endpoint},{"version",palletizing::kServerVersion},
                            {"robots",catalog.size()},{"simulation_commit_placements",config.simulationCommitPlacements},{"auth_initialized",initialized},{"database",config.databasePath},{"log_file",config.logPath},
                            {"schema_version",metadata["schema_version"].toInt()},{"journal_mode",metadata["journal_mode"].toString()},{"platform_os",PALLETIZING_PLATFORM_OS},{"platform_arch",PALLETIZING_PLATFORM_ARCH},{"pointer_bits",PALLETIZING_PLATFORM_POINTER_BITS}};
    std::cout << QJsonDocument(ready).toJson(QJsonDocument::Compact).constData() << std::endl;
    const auto started = std::chrono::steady_clock::now();
    auto nextTick=started;bool simulationFault=false;
    while (!stopping && (config.runForMs == 0 || std::chrono::steady_clock::now() - started < std::chrono::milliseconds(config.runForMs))) {
        const auto now=std::chrono::steady_clock::now();
        if(now>=nextTick) {
            const auto tick=simulation.poll();
            if(simulationFault==tick.ok()) {
                logger.write(tick.ok()?"info":"error",tick.ok()?"simulation_resumed":"simulation_unavailable",{{"error_code",palletizing::runtimeCodeName(tick.code)}});
                simulationFault=!tick.ok();
            }
            // No catch-up loop or wall-clock timer: actor stalls cannot generate bursts of boxes.
            nextTick=std::chrono::steady_clock::now()+std::chrono::milliseconds(config.simulationTickMs);
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    server->Shutdown(std::chrono::system_clock::now() + std::chrono::milliseconds(config.shutdownGraceMs));
    server->Wait(); database.shutdown();
    if (!logger.write("info","server_stopped",{{"reason_code",stopping ? "SIGNAL" : "AUTO_SHUTDOWN"}})) return 5;
    return 0;
}
