#include "protocol/command_fingerprint.h"
#include "domain/rpc_policy.h"
#include <QtTest>
using namespace palletizing;
class ConsistencyTest : public QObject {
    Q_OBJECT
    static v1::ExecuteTaskCommandRequest command() {
        v1::ExecuteTaskCommandRequest r;
        r.mutable_context()->set_request_id("req-1");r.mutable_context()->set_expected_version(7);
        r.set_robot_id("robot-001");r.set_task_id("task-1");r.set_command(v1::TASK_COMMAND_PAUSE);
        r.set_reason("操作员暂停");return r;
    }
private slots:
    void idempotencyAndPayloadReuse() {
        auto r=command();auto first=fingerprintTaskCommand(r);QVERIFY(first.valid);QCOMPARE(first.sha256.size(),32);
        QCOMPARE(first.sha256.toHex(),QByteArray("cfdeb8aeea7e5421bc57320b5ae7b1a498c804ecc39db62dc5bc6053cec9489d"));
        QCOMPARE(classifyReplay(std::nullopt,first.sha256),ReplayDecision::FirstExecution);
        for (int i=0;i<100;++i) QCOMPARE(classifyReplay(first.sha256,fingerprintTaskCommand(r).sha256),ReplayDecision::ReplayPersisted);
        r.set_command(v1::TASK_COMMAND_CANCEL);
        QCOMPARE(classifyReplay(first.sha256,fingerprintTaskCommand(r).sha256),ReplayDecision::RejectIdReuse);
        r=command();r.mutable_context()->set_expected_version(8);
        QCOMPARE(classifyReplay(first.sha256,fingerprintTaskCommand(r).sha256),ReplayDecision::RejectIdReuse);
        r=command();r.set_task_id("task-2");QVERIFY(first.sha256!=fingerprintTaskCommand(r).sha256);
        r=command();r.set_reason("different");QVERIFY(first.sha256!=fingerprintTaskCommand(r).sha256);
        r=command();r.mutable_context()->set_request_id("req-2");
        QCOMPARE(first.sha256,fingerprintTaskCommand(r).sha256); // key, not payload; caller scopes lookup by user+request_id
        r.GetReflection()->MutableUnknownFields(&r)->AddVarint(999,42);
        QCOMPARE(first.sha256,fingerprintTaskCommand(r).sha256); // unknown fields are not current semantics
        QCOMPARE(classifyReplay(QByteArray("corrupt"),first.sha256),ReplayDecision::InvalidFingerprint);
    }
    void invalidCommandEnvelope() {
        auto r=command();r.mutable_context()->clear_expected_version();QVERIFY(!fingerprintTaskCommand(r).valid);
        r=command();r.mutable_context()->set_expected_version(0);QVERIFY(!fingerprintTaskCommand(r).valid);
        r=command();r.mutable_context()->set_request_id("bad id");QVERIFY(!fingerprintTaskCommand(r).valid);
        r=command();r.set_command(v1::TASK_COMMAND_UNSPECIFIED);QVERIFY(!fingerprintTaskCommand(r).valid);
        r=command();r.set_reason(std::string(1025,'x'));QVERIFY(!fingerprintTaskCommand(r).valid);
    }
    void policyDefaultsAndRoleChanges() {
        using namespace domain;
        QVERIFY(!rpcPolicy("/unknown.Service/Method"));
        auto control=rpcPolicy("/palletizing.v1.TaskService/ExecuteTaskCommand");QVERIFY(control);
        QVERIFY(control->authenticationRequired && control->expectedVersionRequired && control->persistedIdempotency);
        QVERIFY(isAuthorized(Role::Operator,control->permission));QVERIFY(!isAuthorized(Role::Viewer,control->permission));
        auto admin=rpcPolicy("/palletizing.v1.UserService/ListUsers");QVERIFY(admin);
        QVERIFY(!isAuthorized(Role::Operator,admin->permission));
        auto simulator=rpcPolicy("/palletizing.v1.SimulatorService/InjectFault");QVERIFY(simulator && simulator->developerOnly);
    }
};
QTEST_APPLESS_MAIN(ConsistencyTest)
#include "consistency_test.moc"
