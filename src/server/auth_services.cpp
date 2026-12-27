#include "server/auth_services.h"
namespace palletizing {
namespace {
AuthResult unexpected() {return {grpc::StatusCode::INTERNAL,v1::BUSINESS_CODE_STORAGE_FAILURE,"Authentication operation unavailable",{},{},0};}
template<class Reply,class Work>
grpc::Status authenticated(grpc::ServerContext* context,Reply* reply,Work work,const std::string& requestId={}) {
    try {
        RpcIdentity identity;const auto parsed=identityFromContext(context,&identity);if(!parsed.ok())return finishAuth(context,parsed);
        const auto result=work(identity);if(!result.ok())return finishAuth(context,result,requestId);
        if(!result.payload.isEmpty() && !reply->ParseFromArray(result.payload.constData(),int(result.payload.size())))return finishAuth(context,unexpected());
        return grpc::Status::OK;
    }catch(...){return finishAuth(context,unexpected());}
}
template<class Reply,class Work>
grpc::Status alarmAuthenticated(grpc::ServerContext* context,Reply* reply,Work work,const std::string& requestId={}) {
    try {RpcIdentity identity;const auto parsed=identityFromContext(context,&identity);if(!parsed.ok())return finishAuth(context,parsed);const auto result=work(identity);if(!result.ok())return finishAuth(context,result,requestId);if(!reply->ParseFromArray(result.payload.constData(),int(result.payload.size())))return finishAuth(context,unexpected());return grpc::Status::OK;}catch(...){return finishAuth(context,unexpected());}
}
}
grpc::Status guardedUnavailable(AuthManager& auth,grpc::ServerContext* context,const char* method) {
    v1::Empty ignored;
    return authenticated(context,&ignored,[&](const RpcIdentity& identity) {
        const auto allowed=auth.authorize(identity,method);if(!allowed.ok())return allowed;
        return AuthResult{grpc::StatusCode::UNIMPLEMENTED,v1::BUSINESS_CODE_UNSPECIFIED,"Business handler not implemented",{},{},0};
    });
}
grpc::Status AuthService::Login(grpc::ServerContext* context,const v1::LoginRequest* request,v1::LoginResponse* reply) {
    try {
        const auto result=auth_.login(*request,requestDeadline(context));if(!result.ok())return finishAuth(context,result);
        if(!reply->ParseFromArray(result.payload.constData(),int(result.payload.size())))return finishAuth(context,unexpected());
        return grpc::Status::OK;
    }catch(...){return finishAuth(context,unexpected());}
}
grpc::Status AuthService::Logout(grpc::ServerContext* context,const v1::LogoutRequest*,v1::Empty* reply) {
    return authenticated(context,reply,[&](const RpcIdentity& identity){return auth_.logout(identity);});
}
grpc::Status AuthService::GetCurrentUser(grpc::ServerContext* context,const v1::Empty*,v1::UserInfo* reply) {
    return authenticated(context,reply,[&](const RpcIdentity& identity){return auth_.authorize(identity,"/palletizing.v1.AuthService/GetCurrentUser");});
}
grpc::Status UserService::ListUsers(grpc::ServerContext* context,const v1::ListUsersRequest* request,v1::ListUsersResponse* reply) {
    return authenticated(context,reply,[&](const RpcIdentity& identity){return auth_.listUsers(identity,*request);});
}
grpc::Status UserService::CreateUser(grpc::ServerContext* context,const v1::CreateUserRequest* request,v1::CreateUserResponse* reply) {
    return authenticated(context,reply,[&](const RpcIdentity& identity){return auth_.createUser(identity,*request);},request->context().request_id());
}
grpc::Status UserService::UpdateUser(grpc::ServerContext* context,const v1::UpdateUserRequest* request,v1::UpdateUserResponse* reply) {
    return authenticated(context,reply,[&](const RpcIdentity& identity){return auth_.updateUser(identity,*request);},request->context().request_id());
}
grpc::Status ProtectedAlarmService::ListAlarms(grpc::ServerContext* context,const v1::ListAlarmsRequest* request,v1::ListAlarmsResponse* reply){return alarmAuthenticated(context,reply,[&](const RpcIdentity& id){return catalog_.list(id,*request);});}
grpc::Status ProtectedAlarmService::AcknowledgeAlarm(grpc::ServerContext* context,const v1::AcknowledgeAlarmRequest* request,v1::AcknowledgeAlarmResponse* reply){return alarmAuthenticated(context,reply,[&](const RpcIdentity& id){return catalog_.acknowledge(id,*request);},request->context().request_id());}
grpc::Status ProtectedSimulatorService::LoadScenario(grpc::ServerContext* context,const v1::LoadScenarioRequest* request,v1::MutationResult* reply){return alarmAuthenticated(context,reply,[&](const RpcIdentity& id){return catalog_.load(id,*request);},request->context().request_id());}
grpc::Status ProtectedSimulatorService::InjectFault(grpc::ServerContext* context,const v1::InjectFaultRequest* request,v1::MutationResult* reply){return alarmAuthenticated(context,reply,[&](const RpcIdentity& id){return catalog_.inject(id,*request);},request->context().request_id());}
grpc::Status ProtectedSimulatorService::ClearFault(grpc::ServerContext* context,const v1::ClearFaultRequest* request,v1::MutationResult* reply){return alarmAuthenticated(context,reply,[&](const RpcIdentity& id){return catalog_.clear(id,*request);},request->context().request_id());}
}
