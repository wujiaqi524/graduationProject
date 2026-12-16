#include "palletizing/v1/management.grpc.pb.h"
#include "palletizing/v1/robot.grpc.pb.h"
#include <grpc/grpc.h>
#include <grpcpp/grpcpp.h>
#include <QCoreApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <atomic>
#include <future>
#include <vector>
#include <chrono>
#include <iostream>
#include <stdexcept>
using namespace palletizing;
using Code=grpc::StatusCode;
namespace {
std::atomic<int> checks{0};
void require(bool condition,const char* description){if(!condition)throw std::runtime_error(description);++checks;}
template<class Request,class Reply,class Callback>
std::string invoke(const char* method,const Request& request,Reply* reply,const std::string& token,Code expected,Callback callback){
    grpc::ClientContext context;context.set_deadline(std::chrono::system_clock::now()+std::chrono::seconds(2));
    context.AddMetadata("x-user-role","ADMIN");if(!token.empty())context.AddMetadata("authorization","Bearer "+token);
    const auto status=callback(&context,request,reply);
    if(status.error_code()!=expected)throw std::runtime_error(std::string(method)+" expected="+std::to_string(expected)+" actual="+std::to_string(status.error_code())+" "+status.error_message());
    ++checks;
    if(status.ok())return reply->SerializeAsString();
    const auto& metadata=context.GetServerTrailingMetadata();const auto detail=metadata.find("palletizing-error-bin");require(detail!=metadata.end(),"Missing robot error detail");return {detail->second.data(),detail->second.size()};
}
}
#define RPC(stub,method,request,reply,token,code) invoke(#method,request,&reply,token,code,[&](auto* c,const auto& q,auto* p){return stub->method(c,q,p);})
int main(int argc,char** argv){
    QCoreApplication app(argc,argv);if(argc!=2)return 2;
    struct Runtime{Runtime(){grpc_init();}~Runtime(){grpc_shutdown();}} runtime;
    try{
        std::string line;std::getline(std::cin,line);const auto input=QJsonDocument::fromJson(QByteArray::fromStdString(line)).object();
        const auto password=input["password"].toString().toStdString(),userPassword=input["user_password"].toString().toStdString();
        auto channel=grpc::CreateChannel(argv[1],grpc::InsecureChannelCredentials());auto robots=v1::RobotService::NewStub(channel);auto auth=v1::AuthService::NewStub(channel);auto users=v1::UserService::NewStub(channel);
        v1::LoginRequest login;login.set_username("robot-admin");login.set_password(password);v1::LoginResponse admin;RPC(auth,Login,login,admin,"",Code::OK);const auto token=admin.session_token();
        v1::GetCapabilitiesRequest request;v1::GetCapabilitiesResponse original;RPC(robots,GetCapabilities,request,original,"",Code::OK);
        require(original.robots_size()==3,"Configured robot count differs");require(original.robots(0).robot_id()=="robot-alpha" && original.robots(1).robot_id()=="robot-beta","Roster is not sorted");
        require(original.robots(1).mode()==v1::ROBOT_MODE_MANUAL && original.robots(1).axis_count()==2,"Configured mode/axes differ");
        require(original.robots(1).axes(0).kind()==v1::AXIS_KIND_LINEAR_MM,"Axis unit/kind differs");
        request.set_robot_id("robot-alpha");v1::GetCapabilitiesResponse single;RPC(robots,GetCapabilities,request,single,"",Code::OK);require(single.robots_size()==1,"Identity filter mixed devices");
        request.set_robot_id("robot-from-other-server");RPC(robots,GetCapabilities,request,single,"",Code::NOT_FOUND);request.clear_robot_id();request.set_protocol_major(2);RPC(robots,GetCapabilities,request,single,"",Code::FAILED_PRECONDITION);request.set_protocol_major(1);
        std::string roles[2];
        for(int i=0;i<2;++i){v1::CreateUserRequest create;create.mutable_context()->set_request_id(i==0?"create-operator":"create-viewer");create.set_username(i==0?"robot-operator":"robot-viewer");create.set_display_name("机器人只读验证");create.set_initial_password(userPassword);create.set_role(i==0?v1::ROLE_OPERATOR:v1::ROLE_VIEWER);v1::CreateUserResponse created;RPC(users,CreateUser,create,created,token,Code::OK);
            login.set_username(create.username());login.set_password(userPassword);v1::LoginResponse session;RPC(auth,Login,login,session,"",Code::OK);roles[i]=session.session_token();}
        v1::ListRobotsRequest list;list.set_group("产线A");list.mutable_page()->set_page_size(1);v1::ListRobotsResponse page;
        RPC(robots,ListRobots,list,page,token,Code::OK);require(page.robots_size()==1&&page.robots(0).robot_id()=="robot-alpha","First group page differs");const auto cursor=page.page().next_page_token();require(!cursor.empty(),"Expected next page cursor");
        list.mutable_page()->set_page_token(cursor);RPC(robots,ListRobots,list,page,token,Code::OK);require(page.robots_size()==1&&page.robots(0).robot_id()=="robot-gamma","Group pagination mixed devices");
        RPC(robots,ListRobots,list,page,roles[1],Code::INVALID_ARGUMENT);list.set_group("产线B");RPC(robots,ListRobots,list,page,token,Code::INVALID_ARGUMENT);list.clear_page();list.clear_group();
        for(const auto& role:roles){RPC(robots,ListRobots,list,page,role,Code::OK);require(page.robots_size()==3,"Read role cannot list all configured robots");}
        RPC(robots,ListRobots,list,page,"",Code::UNAUTHENTICATED);
        v1::UpdateRobotMetadataRequest edit;edit.set_robot_id("robot-alpha");edit.set_name("一号, \"改名\"");edit.set_group("装配 B");edit.mutable_context()->set_request_id("meta-once");edit.mutable_context()->set_expected_version(1);
        v1::UpdateRobotMetadataResponse updated;RPC(robots,UpdateRobotMetadata,edit,updated,"",Code::UNAUTHENTICATED);
        for(const auto& role:roles)RPC(robots,UpdateRobotMetadata,edit,updated,role,Code::PERMISSION_DENIED);
        const auto first=RPC(robots,UpdateRobotMetadata,edit,updated,token,Code::OK);require(updated.robot().version()==2 && updated.robot().name()==edit.name(),"Metadata result differs");
        std::vector<std::future<std::string>> concurrent;
        for(int i=0;i<12;++i)concurrent.push_back(std::async(std::launch::async,[&]{v1::UpdateRobotMetadataResponse repeated;return RPC(robots,UpdateRobotMetadata,edit,repeated,token,Code::OK);}));
        for(auto& pending:concurrent)require(pending.get()==first,"Concurrent replay changed receipt");
        auto altered=edit;altered.set_group("other");RPC(robots,UpdateRobotMetadata,altered,updated,token,Code::ALREADY_EXISTS);
        altered.mutable_context()->set_request_id("create-viewer");RPC(robots,UpdateRobotMetadata,altered,updated,token,Code::ALREADY_EXISTS);
        v1::CreateUserRequest cross;cross.mutable_context()->set_request_id("meta-once");cross.set_username("must-not-exist");cross.set_display_name("跨方法拒绝");cross.set_role(v1::ROLE_VIEWER);cross.set_initial_password(userPassword);v1::CreateUserResponse never;
        RPC(users,CreateUser,cross,never,token,Code::ALREADY_EXISTS);
        list.set_group("产线A");list.mutable_page()->set_page_size(1);list.mutable_page()->set_page_token(cursor);RPC(robots,ListRobots,list,page,token,Code::FAILED_PRECONDITION);
        altered=edit;altered.mutable_context()->set_request_id("stale-version");const auto stale=RPC(robots,UpdateRobotMetadata,altered,updated,token,Code::ABORTED);
        auto invalid=edit;invalid.mutable_context()->set_request_id("invalid-name");invalid.set_name("");RPC(robots,UpdateRobotMetadata,invalid,updated,token,Code::INVALID_ARGUMENT);
        auto clear=edit;clear.mutable_context()->set_request_id("clear-group");clear.mutable_context()->set_expected_version(2);clear.set_group("");RPC(robots,UpdateRobotMetadata,clear,updated,token,Code::OK);require(updated.robot().group().empty(),"Empty group not persisted");
        require(RPC(robots,UpdateRobotMetadata,altered,updated,token,Code::ABORTED)==stale,"Failed receipt changed after later commit");
        auto a=clear,b=clear;a.mutable_context()->set_request_id("race-a");b.mutable_context()->set_request_id("race-b");a.mutable_context()->set_expected_version(3);b.mutable_context()->set_expected_version(3);a.set_name("并发A");b.set_name("并发B");
        auto race=[&](const v1::UpdateRobotMetadataRequest& q){grpc::ClientContext c;c.set_deadline(std::chrono::system_clock::now()+std::chrono::seconds(2));c.AddMetadata("authorization","Bearer "+token);v1::UpdateRobotMetadataResponse r;return robots->UpdateRobotMetadata(&c,q,&r).error_code();};
        auto pending=std::async(std::launch::async,[&]{return race(a);});const auto right=race(b),left=pending.get();require((left==Code::OK&&right==Code::ABORTED)||(right==Code::OK&&left==Code::ABORTED),"Concurrent edits did not serialize");
        v1::GetCapabilitiesResponse saved;RPC(robots,GetCapabilities,request,saved,"",Code::OK);require(saved.robots(0).metadata_version()==4,"Metadata version advanced more than once");
        require(saved.robots(1).SerializeAsString()==original.robots(1).SerializeAsString()&&saved.robots(2).SerializeAsString()==original.robots(2).SerializeAsString(),"Unrelated robot changed");
        list.clear_group();list.mutable_page()->clear_page_token();RPC(robots,ListRobots,list,page,token,Code::OK);const auto restartCursor=page.page().next_page_token();
        std::cout<<"{\"phase\":\"restart_required\"}"<<std::endl;require(bool(std::getline(std::cin,line)),"Missing restart handshake");
        v1::GetCapabilitiesResponse reopened;RPC(robots,GetCapabilities,request,reopened,"",Code::OK);require(reopened.SerializeAsString()==saved.SerializeAsString(),"Restart replaced persisted metadata or identities");
        list.mutable_page()->set_page_token(restartCursor);RPC(robots,ListRobots,list,page,token,Code::OK);
        require(RPC(robots,UpdateRobotMetadata,edit,updated,token,Code::OK)==first,"Restart lost mutation receipt");
        v1::LogoutRequest logout;v1::Empty empty;RPC(auth,Logout,logout,empty,token,Code::OK);RPC(robots,ListRobots,list,page,token,Code::UNAUTHENTICATED);
        std::cout<<"{\"phase\":\"complete\",\"checks\":"<<checks.load()<<"}"<<std::endl;return 0;
    }catch(const std::exception& error){std::cerr<<error.what()<<std::endl;return 1;}
}
