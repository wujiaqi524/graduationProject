#include "server/auth_manager.h"
#include <QElapsedTimer>
#include <QFile>
#include <QJsonDocument>
#include <QSqlQuery>
#include <QTemporaryDir>
#include <QtTest>
#include <atomic>
#include <future>
using namespace palletizing;
namespace {
using Code=grpc::StatusCode;
const std::string password="a local test password 测试";
struct Fixture {
    QTemporaryDir dir;
    DatabaseExecutor database{dir.filePath("server.db"),DatabaseKind::Server};
    AuthKeys keys;
    std::atomic<qint64> time{1000000};
    std::unique_ptr<AuthManager> auth;
    Fixture() {
        QString error;
        if(!database.startupResult().ok() || !keys.load(dir.filePath("keys.json"),true,&error))throw std::runtime_error("Fixture setup failed");
        auth=std::make_unique<AuthManager>(database,keys,AuthOptions{600000,60000},[this]{return time.load();},[this]{return time.load();});
        if(!auth->initializeAdmin("admin",password,"管理员").ok())throw std::runtime_error("Fixture initialization failed");
    }
    v1::LoginResponse login(const std::string& username="admin",const std::string& secret=password) {
        v1::LoginRequest request;request.set_username(username);request.set_password(secret);
        const auto result=auth->login(request);if(!result.ok())throw std::runtime_error("Fixture login failed");
        v1::LoginResponse reply;if(!reply.ParseFromArray(result.payload.constData(),int(result.payload.size())))throw std::runtime_error("Fixture response failed");return reply;
    }
    static RpcIdentity identity(const v1::LoginResponse& login) {return {sha256(QByteArray::fromStdString(login.session_token())),0};}
    v1::CreateUserRequest createRequest(const std::string& username,v1::Role role,const std::string& requestId) {
        v1::CreateUserRequest request;request.mutable_context()->set_request_id(requestId);request.set_username(username);request.set_role(role);
        request.set_display_name("测试用户");request.set_initial_password(password);return request;
    }
    v1::UpdateUserRequest edit(const v1::UserInfo& user,const std::string& id) {
        v1::UpdateUserRequest request;request.set_user_id(user.user_id());request.mutable_context()->set_request_id(id);request.mutable_context()->set_expected_version(user.version());return request;
    }
    RuntimeResult execute(const QString& text,const QVariantList& values={}) {
        return database.submit([text,values](QSqlDatabase& db) {
            QSqlQuery q(db);if(!q.prepare(text))return RuntimeResult::failure(RuntimeCode::StorageFailure,"Fixture prepare failed");
            for(const auto& value:values)q.addBindValue(value);
            if(!q.exec())return RuntimeResult::failure(RuntimeCode::StorageFailure,"Fixture SQL failed");
            if(q.next())return RuntimeResult::success(q.value(0));
            return RuntimeResult::success();
        }).get();
    }
};
}
class AuthTest : public QObject {
    Q_OBJECT
private slots:
    void cryptoVectorsAndPrivateKeys() {
        const auto salt=QByteArray::fromHex("000102030405060708090a0b0c0d0e0f");QElapsedTimer timer;timer.start();
        const auto digest=passwordDigest(QStringLiteral("palletizing-password-测试").toUtf8(),salt,600000);
        qInfo()<<"PBKDF2-HMAC-SHA256 iterations=600000 elapsed_ms="<<timer.elapsed();
        QVERIFY(digest.toHex()==QByteArray("2c8ce0c89be9246538c4f37b9af8d176cc60b224a928afb22cbd0850d1224108"));
        QVERIFY(constantTimeEqual(digest,digest));QVERIFY(!constantTimeEqual(digest,secureRandom(32)));
        QVERIFY(secureRandom(32)!=secureRandom(32));QVERIFY(validPassword(password));QVERIFY(!validPassword("too short"));
        QVERIFY(!validPassword(std::string(12,'x')+std::string("\xff",1)));QVERIFY(validDisplayName("中文显示名称"));QVERIFY(!validUsername("a' OR 1=1"));
        QTemporaryDir dir;const auto path=dir.filePath("key.json");AuthKeys first,second;QString error;
        QVERIFY(first.load(path,true,&error));QVERIFY(second.load(path,false,&error));QVERIFY(first.key(first.activeId())==second.key(first.activeId()));
        QVERIFY(first.fingerprints("secret")[first.activeId()]!=sha256("secret"));
#ifndef Q_OS_WIN
        QVERIFY(QFile::setPermissions(path,QFileDevice::ReadOwner|QFileDevice::WriteOwner|QFileDevice::ReadGroup));
        AuthKeys unsafe;QVERIFY(!unsafe.load(path,false,&error));
#endif
        const auto foreign=dir.filePath("foreign.json");QFile f(foreign);QVERIFY(f.open(QIODevice::WriteOnly));f.write("user data");f.close();
        QVERIFY(!second.load(foreign,false,&error));QVERIFY(f.open(QIODevice::ReadOnly));QVERIFY(f.readAll()==QByteArray("user data"));
    }
    void initializeLoginExpiryAndLogout() {
        Fixture f;QCOMPARE(f.auth->initializeAdmin("another",password,"禁止重复初始化").code,Code::FAILED_PRECONDITION);
        const auto login=f.login("ADMIN");QVERIFY(login.session_token().size()==43);auto identity=Fixture::identity(login);
        QVERIFY(f.auth->authorize(identity,"/palletizing.v1.AuthService/GetCurrentUser").ok());
        v1::LoginRequest wrong;wrong.set_username("admin");wrong.set_password("wrong password");
        const auto bad=f.auth->login(wrong);wrong.set_username("missing-user");const auto missing=f.auth->login(wrong);
        QCOMPARE(bad.code,Code::UNAUTHENTICATED);QVERIFY(bad.message==missing.message);
        QCOMPARE(f.execute("SELECT length(token_hash) FROM sessions").value.toInt(),32);
        const auto second=f.login();QVERIFY(second.session_token()!=login.session_token());
        QVERIFY(f.auth->logout(identity).ok());QCOMPARE(f.auth->authorize(identity,"/palletizing.v1.AuthService/GetCurrentUser").code,Code::UNAUTHENTICATED);
        v1::LoginRequest expired;expired.set_username("admin");expired.set_password(password);
        const auto sessions=f.execute("SELECT count(*) FROM sessions").value.toInt();
        QCOMPARE(f.auth->login(expired,f.time.load()).code,Code::DEADLINE_EXCEEDED);
        QCOMPARE(f.execute("SELECT count(*) FROM sessions").value.toInt(),sessions);
        f.time+=60000;QCOMPARE(f.auth->authorize(Fixture::identity(second),"/palletizing.v1.AuthService/GetCurrentUser").code,Code::UNAUTHENTICATED);
        f.database.shutdown();QFile database(f.dir.filePath("server.db"));QVERIFY(database.open(QIODevice::ReadOnly));const auto content=database.readAll();
        QVERIFY(!content.contains(QByteArray::fromStdString(password)));QVERIFY(!content.contains(QByteArray::fromStdString(login.session_token())));
    }
    void rolesRevocationAndReplay() {
        Fixture f;const auto admin=f.login();const auto identity=Fixture::identity(admin);
        auto create=f.createRequest("operator",v1::ROLE_OPERATOR,"create-operator");const auto first=f.auth->createUser(identity,create);QVERIFY(first.ok());
        const auto replay=f.auth->createUser(identity,create);QVERIFY(replay.ok());QVERIFY(first.payload==replay.payload);
        create.set_initial_password(password+"changed");QCOMPARE(f.auth->createUser(identity,create).code,Code::ALREADY_EXISTS);
        v1::CreateUserResponse created;QVERIFY(created.ParseFromArray(first.payload.constData(),int(first.payload.size())));
        const auto op=f.login("operator");const auto opIdentity=Fixture::identity(op);
        QVERIFY(f.auth->authorize(opIdentity,"/palletizing.v1.TaskService/CreateTask").ok());
        QCOMPARE(f.auth->createUser(opIdentity,f.createRequest("forbidden",v1::ROLE_ADMIN,"forged-admin")).code,Code::PERMISSION_DENIED);
        auto display=f.edit(created.user(),"display-only");display.set_display_name("改名不撤销会话");const auto renamed=f.auth->updateUser(identity,display);QVERIFY(renamed.ok());
        v1::UpdateUserResponse displayReply;QVERIFY(displayReply.ParseFromArray(renamed.payload.constData(),int(renamed.payload.size())));
        QVERIFY(displayReply.user().auth_version()==created.user().auth_version());QVERIFY(f.auth->authorize(opIdentity,"/palletizing.v1.TaskService/CreateTask").ok());
        auto demote=f.edit(displayReply.user(),"demote");demote.set_role(v1::ROLE_VIEWER);const auto changed=f.auth->updateUser(identity,demote);QVERIFY(changed.ok());
        QCOMPARE(f.auth->authorize(opIdentity,"/palletizing.v1.TaskService/CreateTask").code,Code::UNAUTHENTICATED);
        const auto viewer=f.login("operator");QCOMPARE(f.auth->authorize(Fixture::identity(viewer),"/palletizing.v1.TaskService/CreateTask").code,Code::PERMISSION_DENIED);
        QVERIFY(f.auth->authorize(Fixture::identity(viewer),"/palletizing.v1.HistoryService/QueryProduction").ok());
        v1::UpdateUserResponse demoted;QVERIFY(demoted.ParseFromArray(changed.payload.constData(),int(changed.payload.size())));
        auto reset=f.edit(demoted.user(),"reset");reset.set_new_password(password+" reset");auto resetResult=f.auth->updateUser(identity,reset);QVERIFY(resetResult.ok());
        QCOMPARE(f.auth->authorize(Fixture::identity(viewer),"/palletizing.v1.AuthService/GetCurrentUser").code,Code::UNAUTHENTICATED);
        v1::LoginRequest old;old.set_username("operator");old.set_password(password);QCOMPARE(f.auth->login(old).code,Code::UNAUTHENTICATED);
        const auto newLogin=f.login("operator",password+" reset");
        v1::UpdateUserResponse resetReply;QVERIFY(resetReply.ParseFromArray(resetResult.payload.constData(),int(resetResult.payload.size())));
        auto disable=f.edit(resetReply.user(),"disable");disable.set_enabled(false);QVERIFY(f.auth->updateUser(identity,disable).ok());
        QCOMPARE(f.auth->authorize(Fixture::identity(newLogin),"/palletizing.v1.AuthService/GetCurrentUser").code,Code::UNAUTHENTICATED);
        old.set_password(password+" reset");QCOMPARE(f.auth->login(old).code,Code::UNAUTHENTICATED);
        auto last=f.edit(admin.user(),"last-admin");last.set_role(v1::ROLE_VIEWER);const auto refusal=f.auth->updateUser(identity,last);
        QCOMPARE(refusal.code,Code::FAILED_PRECONDITION);const auto repeated=f.auth->updateUser(identity,last);QCOMPARE(repeated.code,refusal.code);QVERIFY(repeated.message==refusal.message);
        QCOMPARE(f.execute("SELECT count(*) FROM users").value.toInt(),2);
        QCOMPARE(f.execute("SELECT count(*) FROM command_results WHERE payload_hash_algorithm<>'HMAC-SHA256' OR payload_hash_key_id IS NULL").value.toInt(),0);
        QCOMPARE(f.execute("SELECT count(*) FROM operation_logs WHERE action='USER_CREATE' AND request_id='create-operator'").value.toInt(),1);
    }
    void concurrentUpdatesAndStorageRollback() {
        Fixture f;const auto admin=f.login();const auto identity=Fixture::identity(admin);
        auto a=f.edit(admin.user(),"concurrent-a"),b=f.edit(admin.user(),"concurrent-b");a.set_display_name("名称A");b.set_display_name("名称B");
        auto future=std::async(std::launch::async,[&]{return f.auth->updateUser(identity,a);});const auto second=f.auth->updateUser(identity,b),first=future.get();
        QVERIFY((first.ok()&&second.code==Code::ABORTED)||(second.ok()&&first.code==Code::ABORTED));
        QCOMPARE(f.execute("SELECT version FROM users WHERE username='admin'").value.toInt(),2);
        const auto& failed=first.ok()?b:a;const auto again=f.auth->updateUser(identity,failed);QCOMPARE(again.code,Code::ABORTED);
        QVERIFY(f.execute("CREATE TEMP TRIGGER reject_audit BEFORE INSERT ON operation_logs WHEN NEW.action='USER_CREATE' BEGIN SELECT RAISE(ABORT,'fixture failure'); END").ok());
        QCOMPARE(f.auth->createUser(identity,f.createRequest("rollback-user",v1::ROLE_VIEWER,"rollback")).code,Code::UNAVAILABLE);
        QCOMPARE(f.execute("SELECT count(*) FROM users WHERE username='rollback-user'").value.toInt(),0);
        QCOMPARE(f.execute("SELECT count(*) FROM command_results WHERE request_id='rollback'").value.toInt(),0);
    }
    void concurrentAdministratorRevocation() {
        Fixture f;const auto first=f.login();auto create=f.createRequest("second-admin",v1::ROLE_ADMIN,"second-admin");
        const auto made=f.auth->createUser(Fixture::identity(first),create);QVERIFY(made.ok());const auto second=f.login("second-admin");
        auto a=f.edit(first.user(),"demote-first"),b=f.edit(second.user(),"demote-second");a.set_role(v1::ROLE_VIEWER);b.set_role(v1::ROLE_VIEWER);
        auto pending=std::async(std::launch::async,[&]{return f.auth->updateUser(Fixture::identity(first),a);});
        const auto right=f.auth->updateUser(Fixture::identity(second),b),left=pending.get();
        QVERIFY((left.ok()&&right.code==Code::FAILED_PRECONDITION)||(right.ok()&&left.code==Code::FAILED_PRECONDITION));
        QCOMPARE(f.execute("SELECT count(*) FROM users WHERE enabled=1 AND role='ADMIN'").value.toInt(),1);
    }
    void cursorScopeKeyLossAndLimiter() {
        Fixture f;const auto login=f.login();const auto identity=Fixture::identity(login);
        auto create=f.createRequest("other-admin",v1::ROLE_ADMIN,"other-admin");QVERIFY(f.auth->createUser(identity,create).ok());
        v1::ListUsersRequest request;request.mutable_page()->set_page_size(1);
        auto listed=f.auth->listUsers(identity,request);QVERIFY(listed.ok());v1::ListUsersResponse page;QVERIFY(page.ParseFromArray(listed.payload.constData(),int(listed.payload.size())));
        QVERIFY(!page.page().next_page_token().empty());request.mutable_page()->set_page_token(page.page().next_page_token());
        QVERIFY(f.auth->listUsers(identity,request).ok());const auto other=f.login("other-admin");
        QCOMPARE(f.auth->listUsers(Fixture::identity(other),request).code,Code::INVALID_ARGUMENT);
        request.mutable_page()->set_page_size(2);QCOMPARE(f.auth->listUsers(identity,request).code,Code::INVALID_ARGUMENT);
        AuthKeys replacement;QString error;QVERIFY(replacement.load(f.dir.filePath("replacement.json"),true,&error));
        // Rotation retains the old key: old commands still replay under their recorded key_id.
        QFile keyfile(f.dir.filePath("keys.json"));QVERIFY(keyfile.open(QIODevice::ReadOnly));auto object=QJsonDocument::fromJson(keyfile.readAll()).object();keyfile.close();
        auto entries=object["keys"].toObject();entries[replacement.activeId()]=QString::fromLatin1(replacement.key(replacement.activeId()).toHex());
        object["keys"]=entries;object["active_key_id"]=replacement.activeId();QVERIFY(keyfile.open(QIODevice::WriteOnly|QIODevice::Truncate));
        keyfile.write(QJsonDocument(object).toJson(QJsonDocument::Compact));keyfile.close();
        AuthKeys rotated;QVERIFY(rotated.load(f.dir.filePath("keys.json"),false,&error));AuthManager withOldKey(f.database,rotated,{},[&]{return f.time.load();});
        QVERIFY(withOldKey.createUser(identity,create).ok());
        AuthManager missingKey(f.database,replacement,{},[&]{return f.time.load();});
        QCOMPARE(missingKey.createUser(identity,create).code,Code::FAILED_PRECONDITION);
        v1::LoginRequest wrong;wrong.set_username("admin");wrong.set_password("definitely wrong");
        for(int i=0;i<3;++i)QCOMPARE(f.auth->login(wrong).code,Code::UNAUTHENTICATED);
        wrong.set_password(password);QCOMPARE(f.auth->login(wrong).code,Code::RESOURCE_EXHAUSTED);
        f.time+=1001;QVERIFY(f.auth->login(wrong).ok());
    }
};
QTEST_GUILESS_MAIN(AuthTest)
#include "auth_test.moc"
