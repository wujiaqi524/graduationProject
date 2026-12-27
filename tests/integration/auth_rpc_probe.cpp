#include "palletizing/v1/management.grpc.pb.h"
#include "palletizing/v1/robot.grpc.pb.h"
#include <grpc/grpc.h>
#include <grpcpp/grpcpp.h>
#include <QCoreApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <chrono>
#include <iostream>
#include <stdexcept>
using namespace palletizing;
using Code=grpc::StatusCode;
namespace {
int checks=0;
void require(bool value,const char* description) {if(!value)throw std::runtime_error(description);++checks;}
template<class Request,class Reply,class Fn>
std::string call(const char* method,const Request& request,Reply* reply,const std::string& token,Code expected,Fn fn,bool duplicate=false) {
    grpc::ClientContext context;context.set_deadline(std::chrono::system_clock::now()+std::chrono::seconds(2));
    context.AddMetadata("x-user-role","ADMIN");context.AddMetadata("x-user-id","forged-administrator");
    if(!token.empty())context.AddMetadata("authorization","Bearer "+token);
    if(duplicate)context.AddMetadata("authorization","Bearer "+token);
    const auto started=std::chrono::steady_clock::now();
    const auto status=fn(&context,request,reply);
    const auto elapsed=std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now()-started).count();
    if(status.error_code()!=expected)throw std::runtime_error(std::string(method)+" expected code="+std::to_string(expected)+" actual="+std::to_string(status.error_code())+" elapsed_ms="+std::to_string(elapsed)+" "+status.error_message());
    ++checks;
    if(!status.ok()) {
        const auto& metadata=context.GetServerTrailingMetadata();const auto found=metadata.find("palletizing-error-bin");
        require(found!=metadata.end(),"Missing structured error metadata");v1::ErrorDetail detail;
        require(detail.ParseFromArray(found->second.data(),int(found->second.size())),"Invalid structured error metadata");
        require(detail.message()==status.error_message(),"Mismatched error message");return detail.SerializeAsString();
    }
    return reply->SerializeAsString();
}
}
#define RPC(stub,method,request,reply,token,code) call(#method,request,&reply,token,code,[&](grpc::ClientContext* c,const auto& q,auto* p){return stub->method(c,q,p);})
int main(int argc,char** argv) {
    QCoreApplication application(argc,argv);if(argc!=2)return 2;
    struct Runtime {Runtime(){grpc_init();}~Runtime(){grpc_shutdown();}} runtime;
    try {
        std::string line;std::getline(std::cin,line);const auto secrets=QJsonDocument::fromJson(QByteArray::fromStdString(line)).object();
        const auto adminPassword=secrets["admin_password"].toString().toStdString();
        const auto userPassword=secrets["user_password"].toString().toStdString();
        const auto changedPassword=secrets["changed_password"].toString().toStdString();
        auto channel=grpc::CreateChannel(argv[1],grpc::InsecureChannelCredentials());
        auto auth=v1::AuthService::NewStub(channel);auto users=v1::UserService::NewStub(channel);
        auto robots=v1::RobotService::NewStub(channel);auto recipes=v1::RecipeService::NewStub(channel);auto tasks=v1::TaskService::NewStub(channel);
        auto alarms=v1::AlarmService::NewStub(channel);auto history=v1::HistoryService::NewStub(channel);auto simulator=v1::SimulatorService::NewStub(channel);
        v1::Empty empty;v1::UserInfo profile;
        RPC(auth,GetCurrentUser,empty,profile,"",Code::UNAUTHENTICATED);
        v1::LoginRequest login;login.set_username("ADMIN-CASE");login.set_password("invalid password");v1::LoginResponse bad;
        RPC(auth,Login,login,bad,"",Code::UNAUTHENTICATED);
        login.set_password(adminPassword);v1::LoginResponse admin;RPC(auth,Login,login,admin,"",Code::OK);
        require(admin.session_token().size()==43 && admin.user().role()==v1::ROLE_ADMIN,"Invalid admin login");
        const auto adminToken=admin.session_token();RPC(auth,GetCurrentUser,empty,profile,adminToken,Code::OK);
        call("duplicate metadata",empty,&profile,adminToken,Code::UNAUTHENTICATED,[&](auto* c,const auto& q,auto* p){return auth->GetCurrentUser(c,q,p);},true);
        RPC(auth,GetCurrentUser,empty,profile,std::string(43,'x'),Code::UNAUTHENTICATED);
        v1::CreateUserRequest create;create.mutable_context()->set_request_id("create-operator");create.set_username("operator-one");create.set_display_name("操作员");create.set_initial_password(userPassword);create.set_role(v1::ROLE_OPERATOR);
        v1::CreateUserResponse opCreated;const auto createdWire=RPC(users,CreateUser,create,opCreated,adminToken,Code::OK);
        v1::CreateUserResponse repeated;require(RPC(users,CreateUser,create,repeated,adminToken,Code::OK)==createdWire,"Create replay differs");
        auto altered=create;altered.set_initial_password(changedPassword);RPC(users,CreateUser,altered,repeated,adminToken,Code::ALREADY_EXISTS);
        create.mutable_context()->set_request_id("create-viewer");create.set_username("viewer-one");create.set_display_name("只读用户");create.set_role(v1::ROLE_VIEWER);
        v1::CreateUserResponse viewerCreated;RPC(users,CreateUser,create,viewerCreated,adminToken,Code::OK);
        login.set_username("operator-one");login.set_password(userPassword);v1::LoginResponse op;RPC(auth,Login,login,op,"",Code::OK);
        login.set_username("viewer-one");v1::LoginResponse viewer;RPC(auth,Login,login,viewer,"",Code::OK);
        const std::string tokens[]{adminToken,op.session_token(),viewer.session_token(),""};
        for(int role=0;role<4;++role) {
            const auto& token=tokens[role];
            const auto alarmReadCode=role==3?Code::UNAUTHENTICATED:Code::OK;
            const auto alarmOperateCode=role==3?Code::UNAUTHENTICATED:role==2?Code::PERMISSION_DENIED:Code::INVALID_ARGUMENT;
            const auto telemetryCode=role==3?Code::UNAUTHENTICATED:Code::OK;
            const auto statisticsCode=role==3?Code::UNAUTHENTICATED:Code::OK;
            const auto faultCode=role==3?Code::UNAUTHENTICATED:role==0?Code::INVALID_ARGUMENT:Code::PERMISSION_DENIED;
            const auto adminCode=role==3?Code::UNAUTHENTICATED:role==0?Code::UNIMPLEMENTED:Code::PERMISSION_DENIED;
            {v1::ListRobotsRequest request;v1::ListRobotsResponse reply;RPC(robots,ListRobots,request,reply,token,role==3?Code::UNAUTHENTICATED:Code::OK);}
            {v1::GetRobotSnapshotRequest request;v1::RobotSnapshot reply;RPC(robots,GetRobotSnapshot,request,reply,token,role==3?Code::UNAUTHENTICATED:Code::INVALID_ARGUMENT);}
            {v1::UpdateRobotMetadataRequest request;v1::UpdateRobotMetadataResponse reply;RPC(robots,UpdateRobotMetadata,request,reply,token,role==3?Code::UNAUTHENTICATED:role==0?Code::INVALID_ARGUMENT:Code::PERMISSION_DENIED);}
            {v1::ListRecipesRequest request;v1::ListRecipesResponse reply;RPC(recipes,ListRecipes,request,reply,token,role==3?Code::UNAUTHENTICATED:Code::OK);}
            {v1::GetRecipeRequest request;v1::RecipeVersion reply;RPC(recipes,GetRecipe,request,reply,token,role==3?Code::UNAUTHENTICATED:Code::INVALID_ARGUMENT);}
            {v1::SaveRecipeRequest request;v1::SaveRecipeResponse reply;RPC(recipes,SaveRecipe,request,reply,token,role==3?Code::UNAUTHENTICATED:role==2?Code::PERMISSION_DENIED:Code::INVALID_ARGUMENT);}
            {v1::ArchiveRecipeRequest request;v1::MutationResult reply;RPC(recipes,ArchiveRecipe,request,reply,token,role==3?Code::UNAUTHENTICATED:role==2?Code::PERMISSION_DENIED:Code::INVALID_ARGUMENT);}
            {v1::CreateTaskRequest request;v1::CreateTaskResponse reply;RPC(tasks,CreateTask,request,reply,token,role==3?Code::UNAUTHENTICATED:role==2?Code::PERMISSION_DENIED:Code::INVALID_ARGUMENT);}
            {v1::ExecuteTaskCommandRequest request;v1::ExecuteTaskCommandResponse reply;RPC(tasks,ExecuteTaskCommand,request,reply,token,role==3?Code::UNAUTHENTICATED:role==2?Code::PERMISSION_DENIED:Code::INVALID_ARGUMENT);}
            {v1::GetTaskRequest request;v1::TaskSnapshot reply;RPC(tasks,GetTask,request,reply,token,role==3?Code::UNAUTHENTICATED:Code::INVALID_ARGUMENT);}
            {v1::ListTasksRequest request;v1::ListTasksResponse reply;RPC(tasks,ListTasks,request,reply,token,role==3?Code::UNAUTHENTICATED:Code::OK);}
            {v1::GetCommandResultRequest request;v1::GetCommandResultResponse reply;RPC(tasks,GetCommandResult,request,reply,token,role==3?Code::UNAUTHENTICATED:Code::INVALID_ARGUMENT);}
            {v1::ListAlarmsRequest request;v1::ListAlarmsResponse reply;RPC(alarms,ListAlarms,request,reply,token,alarmReadCode);}
            {v1::AcknowledgeAlarmRequest request;v1::AcknowledgeAlarmResponse reply;RPC(alarms,AcknowledgeAlarm,request,reply,token,alarmOperateCode);}
            {v1::QueryEventsRequest request;v1::QueryEventsResponse reply;RPC(history,QueryEvents,request,reply,token,role==3?Code::UNAUTHENTICATED:Code::OK);}
            {v1::QueryTelemetryRequest request;v1::QueryTelemetryResponse reply;RPC(history,QueryTelemetry,request,reply,token,telemetryCode);}
            {v1::QueryAuditRequest request;v1::QueryAuditResponse reply;RPC(history,QueryAudit,request,reply,token,role==3?Code::UNAUTHENTICATED:Code::OK);}
            {v1::QueryProductionRequest request;v1::QueryProductionResponse reply;RPC(history,QueryProduction,request,reply,token,role==3?Code::UNAUTHENTICATED:Code::OK);}
            {v1::GetProductionStatisticsRequest request;v1::ProductionStatistics reply;RPC(history,GetProductionStatistics,request,reply,token,statisticsCode);}
            {v1::LoadScenarioRequest request;v1::MutationResult reply;RPC(simulator,LoadScenario,request,reply,token,adminCode);}
            {v1::InjectFaultRequest request;v1::MutationResult reply;RPC(simulator,InjectFault,request,reply,token,faultCode);}
            {v1::ClearFaultRequest request;v1::MutationResult reply;RPC(simulator,ClearFault,request,reply,token,faultCode);}
            {
                grpc::ClientContext context;context.set_deadline(std::chrono::system_clock::now()+std::chrono::seconds(2));
                if(!token.empty())context.AddMetadata("authorization","Bearer "+token);
                v1::SubscribeRobotRequest request;request.set_robot_id("robot-001");v1::RobotStreamMessage frame;
                auto stream=robots->SubscribeRobot(&context,request);const bool got=stream->Read(&frame);const auto status=stream->Finish();
                if(role==3)require(!got&&status.error_code()==Code::UNAUTHENTICATED,"Subscription authentication policy differs");
                else if(!(got&&frame.has_snapshot()&&status.error_code()==Code::OK))throw std::runtime_error("Subscription failed got="+std::to_string(got)+" code="+std::to_string(status.error_code())+" message="+status.error_message());
            }
            v1::CreateUserResponse forbidden;RPC(users,CreateUser,create,forbidden,token,role==0?Code::OK:role==3?Code::UNAUTHENTICATED:Code::PERMISSION_DENIED);
            v1::ListUsersRequest list;v1::ListUsersResponse listed;RPC(users,ListUsers,list,listed,token,role==0?Code::OK:role==3?Code::UNAUTHENTICATED:Code::PERMISSION_DENIED);
        }
        v1::ListUsersRequest list;list.mutable_page()->set_page_size(1);v1::ListUsersResponse page;
        RPC(users,ListUsers,list,page,adminToken,Code::OK);require(page.users_size()==1 && !page.page().next_page_token().empty(),"Missing pagination cursor");
        list.mutable_page()->set_page_token(page.page().next_page_token());RPC(users,ListUsers,list,page,adminToken,Code::OK);
        list.mutable_page()->set_page_token("tampered");RPC(users,ListUsers,list,page,adminToken,Code::INVALID_ARGUMENT);
        v1::UpdateUserRequest update;update.set_user_id(opCreated.user().user_id());update.mutable_context()->set_request_id("display-only");update.mutable_context()->set_expected_version(1);update.set_display_name("改名操作员");
        v1::UpdateUserResponse changed;RPC(users,UpdateUser,update,changed,adminToken,Code::OK);
        RPC(auth,GetCurrentUser,empty,profile,op.session_token(),Code::OK);require(profile.auth_version()==1 && profile.version()==2,"Display change invalidated auth");
        update.mutable_context()->set_request_id("stale-version");const auto conflict=RPC(users,UpdateUser,update,changed,adminToken,Code::ABORTED);
        require(RPC(users,UpdateUser,update,changed,adminToken,Code::ABORTED)==conflict,"Conflict replay differs");
        update.clear_display_name();update.set_role(v1::ROLE_VIEWER);update.mutable_context()->set_request_id("demote-operator");update.mutable_context()->set_expected_version(2);
        RPC(users,UpdateUser,update,changed,adminToken,Code::OK);RPC(auth,GetCurrentUser,empty,profile,op.session_token(),Code::UNAUTHENTICATED);
        login.set_username("operator-one");login.set_password(userPassword);RPC(auth,Login,login,op,"",Code::OK);
        v1::CreateTaskRequest task;v1::CreateTaskResponse taskReply;RPC(tasks,CreateTask,task,taskReply,op.session_token(),Code::PERMISSION_DENIED);
        update.clear_role();update.set_new_password(changedPassword);update.mutable_context()->set_request_id("change-password");update.mutable_context()->set_expected_version(3);
        RPC(users,UpdateUser,update,changed,adminToken,Code::OK);RPC(auth,GetCurrentUser,empty,profile,op.session_token(),Code::UNAUTHENTICATED);
        RPC(auth,Login,login,bad,"",Code::UNAUTHENTICATED);login.set_password(changedPassword);RPC(auth,Login,login,op,"",Code::OK);
        update.clear_new_password();update.set_enabled(false);update.mutable_context()->set_request_id("disable");update.mutable_context()->set_expected_version(4);
        RPC(users,UpdateUser,update,changed,adminToken,Code::OK);RPC(auth,GetCurrentUser,empty,profile,op.session_token(),Code::UNAUTHENTICATED);
        RPC(auth,Login,login,bad,"",Code::UNAUTHENTICATED);
        update.set_user_id(admin.user().user_id());update.mutable_context()->set_request_id("last-admin");update.mutable_context()->set_expected_version(1);
        RPC(users,UpdateUser,update,changed,adminToken,Code::FAILED_PRECONDITION);
        update.set_user_id(viewer.user().user_id());update.mutable_context()->set_request_id("viewer-forged-update");
        RPC(users,UpdateUser,update,changed,viewer.session_token(),Code::PERMISSION_DENIED);
        v1::LogoutRequest logout;v1::Empty loggedOut;RPC(auth,Logout,logout,loggedOut,viewer.session_token(),Code::OK);
        RPC(auth,GetCurrentUser,empty,profile,viewer.session_token(),Code::UNAUTHENTICATED);
        std::cout<<"{\"phase\":\"restart_required\"}"<<std::endl;
        require(bool(std::getline(std::cin,line)),"Missing restart handshake");
        // The parent has restarted the server on the same endpoint; tokens remain in memory only.
        RPC(auth,GetCurrentUser,empty,profile,adminToken,Code::OK);
        auto original=create;original.mutable_context()->set_request_id("create-operator");original.set_username("operator-one");original.set_display_name("操作员");original.set_role(v1::ROLE_OPERATOR);
        require(RPC(users,CreateUser,original,repeated,adminToken,Code::OK)==createdWire,"Restart replay differs");
        RPC(auth,Logout,logout,loggedOut,adminToken,Code::OK);RPC(auth,GetCurrentUser,empty,profile,adminToken,Code::UNAUTHENTICATED);
        std::cout<<"{\"phase\":\"complete\",\"checks\":"<<checks<<"}"<<std::endl;return 0;
    }catch(const std::exception& error){std::cerr<<error.what()<<std::endl;return 1;}
}
