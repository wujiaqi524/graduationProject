#pragma once
#include "server/auth_manager.h"
#include "server/alarm_catalog.h"
#include "palletizing/v1/management.grpc.pb.h"
namespace palletizing {
grpc::Status guardedUnavailable(AuthManager&,grpc::ServerContext*,const char* fullMethod);
class AuthService final : public v1::AuthService::Service {
public:
    explicit AuthService(AuthManager& auth):auth_(auth){}
    grpc::Status Login(grpc::ServerContext*,const v1::LoginRequest*,v1::LoginResponse*) override;
    grpc::Status Logout(grpc::ServerContext*,const v1::LogoutRequest*,v1::Empty*) override;
    grpc::Status GetCurrentUser(grpc::ServerContext*,const v1::Empty*,v1::UserInfo*) override;
private: AuthManager& auth_;
};
class UserService final : public v1::UserService::Service {
public:
    explicit UserService(AuthManager& auth):auth_(auth){}
    grpc::Status ListUsers(grpc::ServerContext*,const v1::ListUsersRequest*,v1::ListUsersResponse*) override;
    grpc::Status CreateUser(grpc::ServerContext*,const v1::CreateUserRequest*,v1::CreateUserResponse*) override;
    grpc::Status UpdateUser(grpc::ServerContext*,const v1::UpdateUserRequest*,v1::UpdateUserResponse*) override;
private: AuthManager& auth_;
};
class ProtectedAlarmService final : public v1::AlarmService::Service {
public:
    ProtectedAlarmService(AuthManager& auth,AlarmCatalog& catalog):auth_(auth),catalog_(catalog){}
    grpc::Status ListAlarms(grpc::ServerContext*,const v1::ListAlarmsRequest*,v1::ListAlarmsResponse*) override;
    grpc::Status AcknowledgeAlarm(grpc::ServerContext*,const v1::AcknowledgeAlarmRequest*,v1::AcknowledgeAlarmResponse*) override;
private: AuthManager& auth_; AlarmCatalog& catalog_;
};
class ProtectedSimulatorService final : public v1::SimulatorService::Service {
public:
    explicit ProtectedSimulatorService(AuthManager& auth):auth_(auth){}
    grpc::Status LoadScenario(grpc::ServerContext* context,const v1::LoadScenarioRequest*,v1::MutationResult*) override {return guardedUnavailable(auth_,context,"/palletizing.v1.SimulatorService/LoadScenario");}
    grpc::Status InjectFault(grpc::ServerContext* context,const v1::InjectFaultRequest*,v1::MutationResult*) override {return guardedUnavailable(auth_,context,"/palletizing.v1.SimulatorService/InjectFault");}
    grpc::Status ClearFault(grpc::ServerContext* context,const v1::ClearFaultRequest*,v1::MutationResult*) override {return guardedUnavailable(auth_,context,"/palletizing.v1.SimulatorService/ClearFault");}
private: AuthManager& auth_;
};
}
