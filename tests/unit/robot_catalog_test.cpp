#include "server/robot_catalog.h"
#include "server/sql_helpers.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QTemporaryDir>
#include <QtTest>
#include <atomic>
#include <future>
using namespace palletizing;
namespace {
using Code=grpc::StatusCode;
const std::string secret="only temporary test password";
struct Fixture {
    QTemporaryDir directory;
    DatabaseExecutor database{directory.filePath("server.db"),DatabaseKind::Server};
    AuthKeys keys;
    std::atomic<bool> armed{false};std::promise<void> entered,release;
    std::shared_future<void> gate=release.get_future().share();
    std::unique_ptr<AuthManager> auth;
    RobotConfiguration configuration=defaultRobotConfiguration();
    std::unique_ptr<RobotCatalog> catalog;
    Fixture() {
        QString error;if(!keys.load(directory.filePath("keys.json"),true,&error))throw std::runtime_error("Fixture key failed");
        auth=std::make_unique<AuthManager>(database,keys,AuthOptions{},[this]{if(armed.exchange(false)){entered.set_value();gate.wait();}return qint64(1000000);});
        if(!auth->initializeAdmin("admin",secret,"管理员").ok())throw std::runtime_error("Fixture init failed");
        configuration[1].mode="MANUAL";configuration[1].axes={{"slide","LINEAR_MM"},{"turn","ROTARY_DEG"}};
        catalog=std::make_unique<RobotCatalog>(database,*auth,configuration);if(!catalog->initialize().ok())throw std::runtime_error("Fixture registry failed");
    }
    v1::LoginResponse login() {
        v1::LoginRequest request;request.set_username("admin");request.set_password(secret);const auto result=auth->login(request);
        v1::LoginResponse response;if(!result.ok()||!response.ParseFromArray(result.payload.constData(),int(result.payload.size())))throw std::runtime_error("Fixture login failed");return response;
    }
    RpcIdentity identity(const v1::LoginResponse& login) {return {sha256(QByteArray::fromStdString(login.session_token())),0};}
    v1::UpdateRobotMetadataRequest edit(const std::string& request="robot-edit",quint64 version=1) {
        v1::UpdateRobotMetadataRequest r;r.mutable_context()->set_request_id(request);r.mutable_context()->set_expected_version(version);
        r.set_robot_id("robot-001");r.set_name("一号设备改名");r.set_group("分组B");return r;
    }
    v1::GetCapabilitiesResponse capabilities() {
        const auto result=catalog->capabilities({});v1::GetCapabilitiesResponse response;
        if(!result.ok()||!response.ParseFromArray(result.payload.constData(),int(result.payload.size())))throw std::runtime_error("Fixture capabilities failed");
        return response;
    }
    QVariant query(const QString& text,const QVariantList& values={}) {
        auto result=database.submit([&](QSqlDatabase& db) {auto q=checkedQuery(db,text,values);return RuntimeResult::success(q.next()?q.value(0):QVariant{});}).get();
        if(!result.ok())throw std::runtime_error("Fixture query failed");
        return result.value;
    }
};
}
class RobotCatalogTest:public QObject {
    Q_OBJECT
private slots:
    void configurationValidation() {
        QVERIFY(!validRobotId("robot-001\n"));QVERIFY(validRobotId(QString(128,'x')));QVERIFY(!validRobotId(QString(129,'x')));
        QJsonArray robots;
        for(int i=1;i<=2;++i)robots.append(QJsonObject{{"robot_id",QString("line-%1").arg(i)},{"name","中文设备"},{"group",""},{"mode",i==1?"AUTO":"MAINTENANCE"},
            {"axes",QJsonArray{QJsonObject{{"axis_id","slide"},{"kind","LINEAR_MM"}}}}});
        RobotConfiguration parsed;QVERIFY(parseRobotConfiguration(robots,&parsed).ok());QCOMPARE(parsed.size(),2);QCOMPARE(parsed[1].mode,QString("MAINTENANCE"));
        auto invalid=robots;invalid.removeLast();QVERIFY(!parseRobotConfiguration(invalid,&parsed).ok());
        invalid=robots;invalid[1]=invalid[0];QVERIFY(!parseRobotConfiguration(invalid,&parsed).ok());
        auto row=robots[0].toObject();row["axes"]=QJsonArray{QJsonObject{{"axis_id","a"},{"kind","RADIANS"}}};invalid=robots;invalid[0]=row;QVERIFY(!parseRobotConfiguration(invalid,&parsed).ok());
        row=robots[0].toObject();row["axes"]=QJsonArray{QJsonObject{{"axis_id","a"},{"kind","LINEAR_MM"}},QJsonObject{{"axis_id","a"},{"kind","ROTARY_DEG"}}};invalid[0]=row;QVERIFY(!parseRobotConfiguration(invalid,&parsed).ok());
        row=robots[0].toObject();row["unknown_password"]="NEVER_ECHO_SECRET";invalid[0]=row;const auto result=parseRobotConfiguration(invalid,&parsed);QVERIFY(!result.ok());QVERIFY(!result.message.contains("NEVER_ECHO_SECRET"));
    }
    void identityMetadataReplayAndPagination() {
        Fixture f;const auto login=f.login();const auto identity=f.identity(login);const auto before=f.capabilities();
        QCOMPARE(before.robots_size(),2);QCOMPARE(before.robots(1).axis_count(),quint32(2));QCOMPARE(before.robots(1).axes(0).kind(),v1::AXIS_KIND_LINEAR_MM);QCOMPARE(before.robots(1).mode(),v1::ROBOT_MODE_MANUAL);
        v1::GetCapabilitiesRequest wrong;wrong.set_robot_id("different-device");QCOMPARE(f.catalog->capabilities(wrong).code,Code::NOT_FOUND);
        auto request=f.edit();const auto first=f.catalog->update(identity,request);QVERIFY(first.ok());
        for(int i=0;i<100;++i){const auto repeated=f.catalog->update(identity,request);QVERIFY(repeated.ok());QVERIFY(repeated.payload==first.payload);}
        auto altered=request;altered.set_group("different");QCOMPARE(f.catalog->update(identity,altered).code,Code::ALREADY_EXISTS);
        QCOMPARE(f.query("SELECT count(*) FROM command_results WHERE request_id='robot-edit'").toInt(),1);
        QCOMPARE(f.query("SELECT payload_hash_algorithm FROM command_results WHERE request_id='robot-edit'").toString(),QString("SHA256"));
        QVERIFY(f.query("SELECT payload_hash_key_id IS NULL FROM command_results WHERE request_id='robot-edit'").toBool());
        QCOMPARE(f.query("SELECT count(*) FROM operation_logs WHERE request_id='robot-edit'").toInt(),1);
        const auto changed=f.capabilities();QVERIFY(changed.robots(0).name()==request.name());QVERIFY(changed.robots(1).SerializeAsString()==before.robots(1).SerializeAsString());
        v1::ListRobotsRequest list;list.mutable_page()->set_page_size(1);const auto page=f.catalog->list(identity,list);QVERIFY(page.ok());v1::ListRobotsResponse parsed;QVERIFY(parsed.ParseFromArray(page.payload.constData(),int(page.payload.size())));
        const auto token=parsed.page().next_page_token();QVERIFY(!token.empty());list.mutable_page()->set_page_token(token);QVERIFY(f.catalog->list(identity,list).ok());
        auto next=f.edit("clear-group",2);next.set_group("");QVERIFY(f.catalog->update(identity,next).ok());
        QCOMPARE(f.catalog->list(identity,list).code,Code::FAILED_PRECONDITION);
        list.clear_page();list.set_group("分组B");const auto filtered=f.catalog->list(identity,list);QVERIFY(filtered.ok());QVERIFY(parsed.ParseFromArray(filtered.payload.constData(),int(filtered.payload.size())));QCOMPARE(parsed.robots_size(),0);
        RobotCatalog restarted(f.database,*f.auth,f.configuration);QVERIFY(restarted.initialize().ok());const auto result=restarted.capabilities({});v1::GetCapabilitiesResponse persisted;QVERIFY(persisted.ParseFromArray(result.payload.constData(),int(result.payload.size())));QVERIFY(persisted.robots(0).name()==next.name());QVERIFY(persisted.robots(0).group().empty());
        auto mismatch=f.configuration;mismatch[0].mode="MAINTENANCE";RobotCatalog conflict(f.database,*f.auth,mismatch);QVERIFY(!conflict.initialize().ok());QVERIFY(f.capabilities().robots(0).mode()==v1::ROBOT_MODE_AUTO);
    }
    void storageRollbackAndConcurrentVersions() {
        Fixture f;const auto identity=f.identity(f.login());auto a=f.edit("race-a"),b=f.edit("race-b");b.set_name("并发改名B");
        auto pending=std::async(std::launch::async,[&]{return f.catalog->update(identity,a);});const auto right=f.catalog->update(identity,b),left=pending.get();
        QVERIFY((right.ok()&&left.code==Code::ABORTED)||(left.ok()&&right.code==Code::ABORTED));QCOMPARE(f.capabilities().robots(0).metadata_version(),quint64(2));
        f.query("CREATE TEMP TRIGGER reject_robot_audit BEFORE INSERT ON operation_logs WHEN NEW.action='/palletizing.v1.RobotService/UpdateRobotMetadata' BEGIN SELECT RAISE(ABORT,'fixture rejection'); END");
        auto fail=f.edit("rollback",2);QCOMPARE(f.catalog->update(identity,fail).code,Code::UNAVAILABLE);
        QCOMPARE(f.capabilities().robots(0).metadata_version(),quint64(2));QCOMPARE(f.query("SELECT count(*) FROM command_results WHERE request_id='rollback'").toInt(),0);
    }
    void revocationBetweenPreflightAndMutation() {
        Fixture f;const auto login=f.login();const auto identity=f.identity(login);auto entered=f.entered.get_future();f.armed=true;
        auto pending=std::async(std::launch::async,[&]{return f.catalog->update(identity,f.edit("after-revocation"));});
        if(entered.wait_for(std::chrono::seconds(5))!=std::future_status::ready){f.release.set_value();pending.wait();QFAIL("Authorization did not reach actor");}
        auto revoked=f.database.submit([id=QString::fromStdString(login.user().user_id())](QSqlDatabase& db) {
            checkedQuery(db,"UPDATE users SET auth_version=auth_version+1,version=version+1 WHERE user_id=?",{id});
            checkedQuery(db,"UPDATE sessions SET revoked=1 WHERE user_id=?",{id});return RuntimeResult::success();
        });
        f.release.set_value();QVERIFY(revoked.get().ok());QCOMPARE(pending.get().code,Code::UNAUTHENTICATED);
        QCOMPARE(f.capabilities().robots(0).metadata_version(),quint64(1));QCOMPARE(f.query("SELECT count(*) FROM command_results WHERE request_id='after-revocation'").toInt(),0);
    }
};
QTEST_GUILESS_MAIN(RobotCatalogTest)
#include "robot_catalog_test.moc"
