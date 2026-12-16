#include "palletizing/v1/management.grpc.pb.h"
#include "palletizing/v1/robot.grpc.pb.h"
#include "domain/models.h"
#include "domain/rpc_policy.h"
#include <google/protobuf/descriptor.h>
#include <QtTest>
using namespace palletizing;
class ProtocolTest : public QObject {
    Q_OBJECT
private slots:
    void legacyCapabilitiesWireContract() {
        const auto* request=v1::GetCapabilitiesRequest::descriptor();
        QCOMPARE(request->FindFieldByName("robot_id")->number(),1);
        QCOMPARE(request->FindFieldByName("protocol_major")->number(),2);
        const auto* robot=v1::RobotCapability::descriptor();
        const char* fields[]{"robot_id","name","group","axis_count","simulated"};
        for (int n=0;n<5;++n) QCOMPARE(robot->FindFieldByName(fields[n])->number(),n+1);
        QCOMPARE(robot->FindFieldByName("axes")->number(),6);
        QCOMPARE(robot->FindFieldByName("mode")->number(),7);
        QCOMPARE(robot->FindFieldByName("metadata_version")->number(),8);
        QCOMPARE(v1::AxisDefinition::descriptor()->FindFieldByName("axis_id")->number(),1);
        QCOMPARE(v1::AxisDefinition::descriptor()->FindFieldByName("kind")->number(),2);
        const auto* response=v1::GetCapabilitiesResponse::descriptor();
        const char* responseFields[]{"server_version","protocol_major","robots","features"};
        for (int n=0;n<4;++n) QCOMPARE(response->FindFieldByName(responseFields[n])->number(),n+1);
    }
    void methodsAndMutationContexts() {
        // Reference a management message so its descriptors are linked from the static library.
        v1::CreateTaskRequest request; request.mutable_context()->set_request_id("review");
        const auto* pool=google::protobuf::DescriptorPool::generated_pool();
        const std::pair<const char*,int> expected[]{{"AuthService",3},{"UserService",3},{"RobotService",5},
            {"RecipeService",4},{"TaskService",5},{"AlarmService",2},{"HistoryService",5},{"SimulatorService",3}};
        for (const auto& service:expected) {
            const auto* descriptor=pool->FindServiceByName(std::string("palletizing.v1.")+service.first);
            QVERIFY(descriptor); QCOMPARE(descriptor->method_count(),service.second);
            for (int n=0;n<descriptor->method_count();++n) {
                const auto* method=descriptor->method(n);
                const auto policy=domain::rpcPolicy(std::string("/")+std::string(descriptor->full_name())+"/"+std::string(method->name()));
                QVERIFY(policy.has_value());
                if (method->name()!="Login" && method->name()!="GetCapabilities") QVERIFY(policy->authenticationRequired);
                if (policy->mutating && method->name()!="Login") QVERIFY(method->input_type()->FindFieldByName("context"));
            }
        }
        const std::pair<const char*,const char*> mutations[]{
            {"AuthService","Logout"},{"UserService","CreateUser"},{"UserService","UpdateUser"},
            {"RobotService","UpdateRobotMetadata"},{"RecipeService","SaveRecipe"},{"RecipeService","ArchiveRecipe"},
            {"TaskService","CreateTask"},{"TaskService","ExecuteTaskCommand"},{"AlarmService","AcknowledgeAlarm"},
            {"SimulatorService","LoadScenario"},{"SimulatorService","InjectFault"},{"SimulatorService","ClearFault"}};
        for (const auto& method:mutations) {
            const auto* service=pool->FindServiceByName(std::string("palletizing.v1.")+method.first);
            const auto* descriptor=service->FindMethodByName(method.second); QVERIFY(descriptor);
            const auto* context=descriptor->input_type()->FindFieldByName("context");
            QVERIFY(context); QCOMPARE(context->message_type()->full_name(),std::string("palletizing.v1.MutationContext"));
            QVERIFY(!descriptor->input_type()->FindFieldByName("actor_user_id"));
            QVERIFY(!descriptor->input_type()->FindFieldByName("actor_role"));
        }
        const auto* subscription=pool->FindServiceByName("palletizing.v1.RobotService")->FindMethodByName("SubscribeRobot");
        QVERIFY(subscription->server_streaming()); QVERIFY(!subscription->client_streaming());
        QCOMPARE(v1::RobotStreamMessage::descriptor()->oneof_decl_count(),1);
        QVERIFY(v1::TelemetrySample::descriptor()->FindFieldByName("task_id"));
    }
    void roundTripPresenceAndLargeCounters() {
        v1::ExecuteTaskCommandRequest request;
        request.mutable_context()->set_request_id("req-001"); request.mutable_context()->set_expected_version(7);
        request.set_robot_id("robot-001"); request.set_task_id("task-001"); request.set_command(v1::TASK_COMMAND_PAUSE);
        v1::ExecuteTaskCommandRequest decoded;
        QVERIFY(decoded.ParseFromString(request.SerializeAsString()));
        QVERIFY(decoded.context().has_expected_version()); QCOMPARE(decoded.context().expected_version(),std::uint64_t(7));
        QCOMPARE(decoded.context().request_id(),std::string("req-001"));
        QVERIFY(!v1::MutationContext{}.has_expected_version());
        v1::TaskSnapshot task; task.mutable_left()->set_target_boxes(10000000000ULL);
        v1::TaskSnapshot copy; QVERIFY(copy.ParseFromString(task.SerializeAsString()));
        QCOMPARE(copy.left().target_boxes(),std::uint64_t(10000000000ULL));
        QVERIFY(!copy.has_ended_at_utc_ms());
    }
    void stateVocabularyMatchesDomain() {
        const domain::TaskStatus states[]{domain::TaskStatus::Queued,domain::TaskStatus::Running,domain::TaskStatus::Paused,
            domain::TaskStatus::Completed,domain::TaskStatus::Canceled,domain::TaskStatus::Failed};
        for (int i=0;i<6;++i) {
            const auto protoName=v1::TaskStatus_Name(static_cast<v1::TaskStatus>(i+1));
            QCOMPARE(protoName,std::string("TASK_STATUS_")+domain::statusName(states[i]));
        }
    }
};
QTEST_APPLESS_MAIN(ProtocolTest)
#include "protocol_test.moc"
