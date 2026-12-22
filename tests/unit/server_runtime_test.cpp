#include "server/runtime_config.h"
#include "server/structured_logger.h"
#include "server/database_executor.h"
#include "common/database.h"
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSqlDriver>
#include <QSqlQuery>
#include <QTemporaryDir>
#include <QThread>
#include <QtTest>
#include <array>
#include <limits>
#include <stdexcept>
#include <thread>
using namespace palletizing;
class ServerRuntimeTest : public QObject {
    Q_OBJECT
    static void save(const QString& path,const QByteArray& text) { QFile f(path); if(f.open(QIODevice::WriteOnly)) f.write(text); }
    static RuntimeResult statement(QSqlDatabase& db,const QString& sql) {
        QSqlQuery q(db); return q.exec(sql) ? RuntimeResult::success() : RuntimeResult::failure(RuntimeCode::StorageFailure,"SQL rejected");
    }
    static RuntimeResult count(QSqlDatabase& db) {
        QSqlQuery q(db);
        if(!q.exec("SELECT count(*) FROM executor_test") || !q.next()) return RuntimeResult::failure(RuntimeCode::StorageFailure,"Query rejected");
        return RuntimeResult::success(q.value(0));
    }
private slots:
    void configurationPathsAndValidation() {
        QTemporaryDir temp; const auto file=temp.filePath("config.json"); ServerConfig config;
        save(file,R"({"data_directory":"数据目录","database":"server.db","listen":"127.0.0.1:0","run_for_ms":200})");
        QVERIFY(loadServerConfig(file,{},&config).ok());
        QCOMPARE(config.databasePath,QDir(temp.path()).filePath(QStringLiteral("数据目录/server.db")));
        QCOMPARE(config.runForMs,qint64(200));
        QVERIFY(loadServerConfig(file,{{"database",temp.filePath("override.db")}},&config).ok());
        QCOMPARE(config.databasePath,temp.filePath("override.db"));
        for (const auto& invalid : {QByteArray(R"({"listen":"0.0.0.0:1"})"),QByteArray(R"({"db_queue_capacity":0})"),
             QByteArray(R"({"run_for_ms":1.5})"),QByteArray(R"({"log_backups":true})"),QByteArray(R"({"password_iterations":599999})"),QByteArray(R"({"session_ttl_seconds":0})"),QByteArray(R"({"database":"server.db","auth_key_file":"server.db-wal"})"),QByteArray(R"({"password":"SECRET_MUST_NOT_LEAK"})")}) {
            save(file,invalid); const auto result=loadServerConfig(file,{},&config);
            QCOMPARE(result.code,RuntimeCode::InvalidConfiguration);QVERIFY(!result.message.contains("SECRET_MUST_NOT_LEAK"));
        }
        save(file,R"({"database":"same.db","log_file":"same.db"})");
        QVERIFY(!loadServerConfig(file,{},&config).ok());
        QVERIFY(!loadServerConfig(temp.filePath("missing.json"),{},&config).ok());
    }
    void simulationConfiguration() {
        QTemporaryDir temp;const auto file=temp.filePath("simulation.json");ServerConfig config;
        QVERIFY(loadServerConfig({}, {}, &config).ok());QCOMPARE(config.simulationTickMs,50);QVERIFY(config.simulationCommitPlacements);QCOMPARE(config.simulationSeed,quint64(20261222));
        save(file,R"({"simulation":{"seed":"18446744073709551615","tick_ms":10,"commit_placements":false}})");QVERIFY(loadServerConfig(file,{},&config).ok());QCOMPARE(config.simulationSeed,std::numeric_limits<quint64>::max());QCOMPARE(config.simulationTickMs,10);QVERIFY(!config.simulationCommitPlacements);
        for(const auto& text:{R"({"simulation":false})",R"({"simulation":{"commit_placements":1}})",R"({"simulation":{"seed":123}})",R"({"simulation":{"seed":"01"}})",R"({"simulation":{"seed":"-1"}})",R"({"simulation":{"seed":"18446744073709551616"}})",R"({"simulation":{"tick_ms":9}})",R"({"simulation":{"tick_ms":1001}})",R"({"simulation":{"tick_ms":10.5}})",R"({"simulation":{"tick_ms":true}})",R"({"simulation":{"typo":1}})"}) {save(file,text);QVERIFY(!loadServerConfig(file,{},&config).ok());}
        QVERIFY(!loadServerConfig({},{{"simulation","{}"}},&config).ok());
    }
    void structuredLogsRotateAndExcludeSecrets() {
        QTemporaryDir temp; StructuredLogger log;QString error; const auto path=temp.filePath("logs/server.jsonl");
        QVERIFY(log.open(path,1024,2,&error));
        for(int i=0;i<30;++i) QVERIFY(log.write("info","test_event",{{"duration_ms",i},{"robot_id","robot-001"},
            {"password","SECRET_MUST_NOT_LEAK"},{"authorization","Bearer SECRET_MUST_NOT_LEAK"},
            {"payload",QJsonObject{{"token","SECRET_MUST_NOT_LEAK"}}}}));
        QVERIFY(!log.write("info","bad\nevent"));
        QVERIFY(QFile::exists(path+".1"));QVERIFY(QFile::exists(path+".2"));QVERIFY(!QFile::exists(path+".3"));
        for(const auto& item:{path,path+".1",path+".2"}) {
            QFile f(item);QVERIFY(f.open(QIODevice::ReadOnly));const auto bytes=f.readAll();
            QVERIFY(bytes.size()<=1024);QVERIFY(!bytes.contains("SECRET_MUST_NOT_LEAK"));
            for(const auto& line:bytes.split('\n')) if(!line.isEmpty()) {
                const auto doc=QJsonDocument::fromJson(line);QVERIFY(doc.isObject());
                QCOMPARE(doc.object()["component"].toString(),QString("palletizing_server"));
                QCOMPARE(doc.object()["fields"].toObject()["robot_id"].toString(),QString("robot-001"));
            }
        }
        const auto foreign=temp.filePath("foreign.log");save(foreign,"user data must remain");
        StructuredLogger other;QVERIFY(!other.open(foreign,1024,1,&error));
        QFile f(foreign);QVERIFY(f.open(QIODevice::ReadOnly));QCOMPARE(f.readAll(),QByteArray("user data must remain"));
    }
    void workerAffinityRollbackAndReopen() {
        QTemporaryDir temp;const auto path=temp.filePath("server.db");
        {
            DatabaseExecutor executor(path,DatabaseKind::Server);QVERIFY2(executor.startupResult().ok(),qPrintable(executor.startupResult().message));
            QCOMPARE(executor.startupResult().value.toMap()["journal_mode"].toString(),QString("wal"));
            const auto mainThread=std::this_thread::get_id();
            QVERIFY(executor.submit([mainThread](QSqlDatabase& db) {
                return RuntimeResult::success(std::this_thread::get_id()!=mainThread && db.driver()->thread()==QThread::currentThread());
            },DatabaseWorkMode::ReadOnly).get().value.toBool());
            QVERIFY(executor.submit([](QSqlDatabase& db){return statement(db,"CREATE TABLE executor_test(id INTEGER PRIMARY KEY) STRICT");}).get().ok());
            auto failed=executor.submit([](QSqlDatabase& db) {
                auto result=statement(db,"INSERT INTO executor_test VALUES(1)");if(!result.ok()) return result;
                return statement(db,"INSERT INTO executor_test VALUES(1)");
            }).get();QVERIFY(!failed.ok());
            QCOMPARE(executor.submit(count,DatabaseWorkMode::ReadOnly).get().value.toInt(),0);
            auto thrown=executor.submit([](QSqlDatabase& db)->RuntimeResult {
                statement(db,"INSERT INTO executor_test VALUES(2)");throw std::runtime_error("SECRET_MUST_NOT_LEAK");
            }).get();QCOMPARE(thrown.code,RuntimeCode::ExecutionFailure);QVERIFY(!thrown.message.contains("SECRET_MUST_NOT_LEAK"));
            QCOMPARE(executor.submit(count,DatabaseWorkMode::ReadOnly).get().value.toInt(),0);
            QVERIFY(!executor.submit([](QSqlDatabase& db){return statement(db,"INSERT INTO executor_test VALUES(3)");},DatabaseWorkMode::ReadOnly).get().ok());
            QVERIFY(executor.submit([](QSqlDatabase& db){return statement(db,"INSERT INTO executor_test VALUES(4)");}).get().ok());
        }
        QString error;
        QVERIFY(withSqliteDatabase(path,&error,[](QSqlDatabase& db,QString*) {return count(db).value.toInt()==1;}));
    }
    void concurrentProducersQueueLimitAndShutdown() {
        QTemporaryDir temp;DatabaseExecutor executor(temp.filePath("queue.db"),DatabaseKind::Server,1);
        QVERIFY(executor.startupResult().ok());
        std::promise<void> entered,release;auto gate=release.get_future().share();
        auto active=executor.submit([&](QSqlDatabase&){entered.set_value();gate.wait();return RuntimeResult::success();});
        entered.get_future().wait();
        std::array<std::future<RuntimeResult>,8> results;
        std::array<std::thread,8> producers;
        for(std::size_t i=0;i<producers.size();++i)
            producers[i]=std::thread([&,i]{results[i]=executor.submit([](QSqlDatabase&){return RuntimeResult::success();});});
        for(auto& producer:producers) producer.join();
        // Exactly one producer is queued while the active callback is held at the gate.
        // Defer assertions until the worker is released, so a failure cannot hang its destructor.
        std::future<RuntimeResult>* queued=nullptr;int pending=0;
        for(auto& result:results) if(result.wait_for(std::chrono::milliseconds(0))!=std::future_status::ready) {queued=&result;++pending;}
        std::thread releaser([&]{if(queued) queued->wait();release.set_value();});
        executor.shutdown();releaser.join();QVERIFY(active.get().ok());QCOMPARE(pending,1);
        int rejected=0,cancelled=0;
        for(auto& result:results) {
            const auto code=result.get().code;
            if(code==RuntimeCode::QueueFull) ++rejected;
            if(code==RuntimeCode::Stopping) ++cancelled;
        }
        QCOMPARE(rejected,7);QCOMPARE(cancelled,1);
        QCOMPARE(executor.submit([](QSqlDatabase&){return RuntimeResult::success();}).get().code,RuntimeCode::Stopping);
        DatabaseExecutor invalid(temp.filePath("bad.db"),DatabaseKind::Server,0);QVERIFY(!invalid.startupResult().ok());
    }
};
QTEST_GUILESS_MAIN(ServerRuntimeTest)
#include "server_runtime_test.moc"
