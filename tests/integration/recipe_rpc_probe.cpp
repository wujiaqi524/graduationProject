#include "palletizing/v1/management.grpc.pb.h"
#include <google/protobuf/util/json_util.h>
#include <grpc/grpc.h>
#include <grpcpp/grpcpp.h>
#include <QCoreApplication>
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>
#include <atomic>
#include <future>
#include <chrono>
#include <iostream>
#include <stdexcept>
#include <vector>
using namespace palletizing;
using Code=grpc::StatusCode;
namespace {
std::atomic<int> checks{0};
void require(bool value,const char* description){if(!value)throw std::runtime_error(description);++checks;}
template<class Request,class Reply,class Callback>
std::string call(const char* method,const Request& request,Reply* reply,const std::string& token,Code expected,Callback callback){
    grpc::ClientContext context;context.set_deadline(std::chrono::system_clock::now()+std::chrono::seconds(2));if(!token.empty())context.AddMetadata("authorization","Bearer "+token);context.AddMetadata("x-user-role","ADMIN");
    const auto status=callback(&context,request,reply);if(status.error_code()!=expected)throw std::runtime_error(std::string(method)+" expected="+std::to_string(expected)+" actual="+std::to_string(status.error_code())+" "+status.error_message());++checks;
    if(status.ok())return reply->SerializeAsString();
    const auto& trailing=context.GetServerTrailingMetadata();auto detail=trailing.find("palletizing-error-bin");require(detail!=trailing.end(),"Missing recipe error detail");return {detail->second.data(),detail->second.size()};
}
}
#define RPC(stub,method,q,r,token,code) call(#method,q,&r,token,code,[&](auto* context,const auto& request,auto* reply){return stub->method(context,request,reply);})
int main(int argc,char** argv){
    QCoreApplication app(argc,argv);if(argc!=2)return 2;struct Runtime{Runtime(){grpc_init();}~Runtime(){grpc_shutdown();}} runtime;
    try{
        std::string line;std::getline(std::cin,line);const auto input=QJsonDocument::fromJson(QByteArray::fromStdString(line)).object();auto channel=grpc::CreateChannel(argv[1],grpc::InsecureChannelCredentials());auto auth=v1::AuthService::NewStub(channel);auto users=v1::UserService::NewStub(channel);auto recipes=v1::RecipeService::NewStub(channel);
        v1::LoginRequest login;login.set_username("recipe-admin");login.set_password(input["password"].toString().toStdString());v1::LoginResponse admin;RPC(auth,Login,login,admin,"",Code::OK);
        std::string tokens[2];for(int i=0;i<2;++i){v1::CreateUserRequest user;user.mutable_context()->set_request_id(i==0?"operator":"viewer");user.set_username(i==0?"recipe-operator":"recipe-viewer");user.set_display_name("配方验证用户");user.set_initial_password(input["user_password"].toString().toStdString());user.set_role(i==0?v1::ROLE_OPERATOR:v1::ROLE_VIEWER);v1::CreateUserResponse made;RPC(users,CreateUser,user,made,admin.session_token(),Code::OK);login.set_username(user.username());login.set_password(user.initial_password());v1::LoginResponse session;RPC(auth,Login,login,session,"",Code::OK);tokens[i]=session.session_token();}
        const auto& token=tokens[0];const auto& viewer=tokens[1];const auto examples=input["examples"].toArray();require(examples.size()==2,"Expected two example recipes");v1::SaveRecipeRequest original;v1::SaveRecipeResponse first,second;
        for(int i=0;i<2;++i){v1::SaveRecipeRequest q;const auto text=QJsonDocument(examples[i].toObject()).toJson(QJsonDocument::Compact).toStdString();require(google::protobuf::util::JsonStringToMessage(text,&q).ok(),"Example recipe parse failed");q.mutable_context()->set_request_id(i==0?"create-a":"create-b");if(i==0){original=q;RPC(recipes,SaveRecipe,q,first,token,Code::OK);}else RPC(recipes,SaveRecipe,q,second,token,Code::OK);}
        const auto firstBody=first.SerializeAsString();std::vector<std::future<std::string>> repeats;
        for(int i=0;i<12;++i)repeats.push_back(std::async(std::launch::async,[&]{v1::SaveRecipeResponse result;return RPC(recipes,SaveRecipe,original,result,token,Code::OK);}));
        for(auto& pending:repeats)require(pending.get()==firstBody,"Concurrent create replay differs");
        auto invalid=original;invalid.set_name("另一个名称");v1::SaveRecipeResponse result;RPC(recipes,SaveRecipe,invalid,result,token,Code::ALREADY_EXISTS);
        for(int i=0;i<6;++i){invalid=original;invalid.mutable_context()->set_request_id("invalid-"+std::to_string(i));auto* p=invalid.mutable_parameters();if(i==0)p->set_box_length_mm(0);if(i==1)p->set_box_width_mm(-1);if(i==2)p->set_boxes_per_layer(10);if(i==3)p->set_max_height_mm(599);if(i==4)p->set_boxes_per_layer(0xffffffffu);if(i==5)p->set_rotate_boxes(true);RPC(recipes,SaveRecipe,invalid,result,token,Code::INVALID_ARGUMENT);}
        RPC(recipes,SaveRecipe,original,result,viewer,Code::PERMISSION_DENIED);RPC(recipes,SaveRecipe,original,result,"",Code::UNAUTHENTICATED);
        v1::ListRecipesRequest list;list.mutable_page()->set_page_size(1);v1::ListRecipesResponse page;RPC(recipes,ListRecipes,list,page,token,Code::OK);require(page.recipes_size()==1&&!page.page().next_page_token().empty(),"Missing recipe cursor");const auto cursor=page.page().next_page_token();list.mutable_page()->set_page_token(cursor);RPC(recipes,ListRecipes,list,page,token,Code::OK);RPC(recipes,ListRecipes,list,page,viewer,Code::INVALID_ARGUMENT);list.set_include_archived(true);RPC(recipes,ListRecipes,list,page,token,Code::INVALID_ARGUMENT);list.set_include_archived(false);
        v1::GetRecipeRequest get;get.set_recipe_id(first.recipe().recipe_id());get.set_version(1);v1::RecipeVersion old;RPC(recipes,GetRecipe,get,old,viewer,Code::OK);
        std::string json;google::protobuf::util::JsonPrintOptions print;print.preserve_proto_field_names=true;require(google::protobuf::util::MessageToJsonString(old,&json,print).ok(),"Snapshot JSON failed");const QJsonObject handshake{{"phase","snapshot_required"},{"snapshot",QJsonDocument::fromJson(QByteArray::fromStdString(json)).object()}};std::cout<<QJsonDocument(handshake).toJson(QJsonDocument::Compact).constData()<<std::endl;require(bool(std::getline(std::cin,line)),"Missing snapshot acknowledgement");
        auto edit=original;edit.set_recipe_id(first.recipe().recipe_id());edit.set_name("修改后版本");edit.mutable_context()->set_request_id("edit-a");edit.mutable_context()->set_expected_version(1);edit.mutable_parameters()->set_boxes_per_layer(8);RPC(recipes,SaveRecipe,edit,result,token,Code::OK);require(result.recipe().version()==2&&result.recipe().metadata_version()==2,"Save did not create new version");
        v1::RecipeVersion historical;RPC(recipes,GetRecipe,get,historical,viewer,Code::OK);require(historical.parameters().SerializeAsString()==old.parameters().SerializeAsString(),"Old parameters changed");RPC(recipes,ListRecipes,list,page,token,Code::FAILED_PRECONDITION);
        auto a=edit,b=edit;a.mutable_context()->set_request_id("race-a");b.mutable_context()->set_request_id("race-b");a.mutable_context()->set_expected_version(2);b.mutable_context()->set_expected_version(2);a.mutable_parameters()->set_cycle_ms(1700);b.mutable_parameters()->set_cycle_ms(1800);
        auto race=[&](const v1::SaveRecipeRequest& q){grpc::ClientContext c;c.set_deadline(std::chrono::system_clock::now()+std::chrono::seconds(2));c.AddMetadata("authorization","Bearer "+token);v1::SaveRecipeResponse r;return recipes->SaveRecipe(&c,q,&r).error_code();};auto pending=std::async(std::launch::async,[&]{return race(a);});const auto right=race(b),left=pending.get();require((left==Code::OK&&right==Code::ABORTED)||(right==Code::OK&&left==Code::ABORTED),"Concurrent recipe edit did not serialize");
        v1::ArchiveRecipeRequest archive;archive.set_recipe_id(first.recipe().recipe_id());archive.mutable_context()->set_request_id("create-a");archive.mutable_context()->set_expected_version(3);v1::MutationResult archived;RPC(recipes,ArchiveRecipe,archive,archived,token,Code::ALREADY_EXISTS);archive.mutable_context()->set_request_id("archive-a");RPC(recipes,ArchiveRecipe,archive,archived,viewer,Code::PERMISSION_DENIED);const auto archiveBody=RPC(recipes,ArchiveRecipe,archive,archived,token,Code::OK);require(archived.latest_version()==4,"Archive metadata version differs");require(RPC(recipes,ArchiveRecipe,archive,archived,token,Code::OK)==archiveBody,"Archive replay differs");
        auto blocked=edit;blocked.mutable_context()->set_request_id("edit-archived");blocked.mutable_context()->set_expected_version(4);RPC(recipes,SaveRecipe,blocked,result,token,Code::FAILED_PRECONDITION);RPC(recipes,GetRecipe,get,historical,viewer,Code::OK);require(historical.archived()&&historical.parameters().SerializeAsString()==old.parameters().SerializeAsString(),"Archive altered old parameters");
        list.clear_page();RPC(recipes,ListRecipes,list,page,viewer,Code::OK);require(page.recipes_size()==1,"Archived recipe remains selectable");list.set_include_archived(true);RPC(recipes,ListRecipes,list,page,viewer,Code::OK);require(page.recipes_size()==2,"Archived history missing");
        std::cout<<"{\"phase\":\"restart_required\"}"<<std::endl;require(bool(std::getline(std::cin,line)),"Missing restart acknowledgement");RPC(recipes,GetRecipe,get,historical,viewer,Code::OK);require(historical.parameters().SerializeAsString()==old.parameters().SerializeAsString(),"Restart changed old parameters");require(RPC(recipes,SaveRecipe,original,result,token,Code::OK)==firstBody,"Restart lost original create receipt");
        v1::LogoutRequest logout;v1::Empty empty;RPC(auth,Logout,logout,empty,token,Code::OK);RPC(recipes,GetRecipe,get,historical,token,Code::UNAUTHENTICATED);std::cout<<"{\"phase\":\"complete\",\"checks\":"<<checks.load()<<"}"<<std::endl;return 0;
    }catch(const std::exception& error){std::cerr<<error.what()<<std::endl;return 1;}
}
