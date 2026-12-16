#pragma once
#include "server/auth_manager.h"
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
class ProtectedRecipeService final : public v1::RecipeService::Service {
public:
    explicit ProtectedRecipeService(AuthManager& auth):auth_(auth){}
    grpc::Status ListRecipes(grpc::ServerContext* context,const v1::ListRecipesRequest*,v1::ListRecipesResponse*) override {return guardedUnavailable(auth_,context,"/palletizing.v1.RecipeService/ListRecipes");}
    grpc::Status GetRecipe(grpc::ServerContext* context,const v1::GetRecipeRequest*,v1::RecipeVersion*) override {return guardedUnavailable(auth_,context,"/palletizing.v1.RecipeService/GetRecipe");}
    grpc::Status SaveRecipe(grpc::ServerContext* context,const v1::SaveRecipeRequest*,v1::SaveRecipeResponse*) override {return guardedUnavailable(auth_,context,"/palletizing.v1.RecipeService/SaveRecipe");}
    grpc::Status ArchiveRecipe(grpc::ServerContext* context,const v1::ArchiveRecipeRequest*,v1::MutationResult*) override {return guardedUnavailable(auth_,context,"/palletizing.v1.RecipeService/ArchiveRecipe");}
private: AuthManager& auth_;
};
class ProtectedTaskService final : public v1::TaskService::Service {
public:
    explicit ProtectedTaskService(AuthManager& auth):auth_(auth){}
    grpc::Status CreateTask(grpc::ServerContext* context,const v1::CreateTaskRequest*,v1::CreateTaskResponse*) override {return guardedUnavailable(auth_,context,"/palletizing.v1.TaskService/CreateTask");}
    grpc::Status ExecuteTaskCommand(grpc::ServerContext* context,const v1::ExecuteTaskCommandRequest*,v1::ExecuteTaskCommandResponse*) override {return guardedUnavailable(auth_,context,"/palletizing.v1.TaskService/ExecuteTaskCommand");}
    grpc::Status GetTask(grpc::ServerContext* context,const v1::GetTaskRequest*,v1::TaskSnapshot*) override {return guardedUnavailable(auth_,context,"/palletizing.v1.TaskService/GetTask");}
    grpc::Status ListTasks(grpc::ServerContext* context,const v1::ListTasksRequest*,v1::ListTasksResponse*) override {return guardedUnavailable(auth_,context,"/palletizing.v1.TaskService/ListTasks");}
    grpc::Status GetCommandResult(grpc::ServerContext* context,const v1::GetCommandResultRequest*,v1::GetCommandResultResponse*) override {return guardedUnavailable(auth_,context,"/palletizing.v1.TaskService/GetCommandResult");}
private: AuthManager& auth_;
};
class ProtectedAlarmService final : public v1::AlarmService::Service {
public:
    explicit ProtectedAlarmService(AuthManager& auth):auth_(auth){}
    grpc::Status ListAlarms(grpc::ServerContext* context,const v1::ListAlarmsRequest*,v1::ListAlarmsResponse*) override {return guardedUnavailable(auth_,context,"/palletizing.v1.AlarmService/ListAlarms");}
    grpc::Status AcknowledgeAlarm(grpc::ServerContext* context,const v1::AcknowledgeAlarmRequest*,v1::AcknowledgeAlarmResponse*) override {return guardedUnavailable(auth_,context,"/palletizing.v1.AlarmService/AcknowledgeAlarm");}
private: AuthManager& auth_;
};
class ProtectedHistoryService final : public v1::HistoryService::Service {
public:
    explicit ProtectedHistoryService(AuthManager& auth):auth_(auth){}
    grpc::Status QueryEvents(grpc::ServerContext* context,const v1::QueryEventsRequest*,v1::QueryEventsResponse*) override {return guardedUnavailable(auth_,context,"/palletizing.v1.HistoryService/QueryEvents");}
    grpc::Status QueryTelemetry(grpc::ServerContext* context,const v1::QueryTelemetryRequest*,v1::QueryTelemetryResponse*) override {return guardedUnavailable(auth_,context,"/palletizing.v1.HistoryService/QueryTelemetry");}
    grpc::Status QueryAudit(grpc::ServerContext* context,const v1::QueryAuditRequest*,v1::QueryAuditResponse*) override {return guardedUnavailable(auth_,context,"/palletizing.v1.HistoryService/QueryAudit");}
    grpc::Status QueryProduction(grpc::ServerContext* context,const v1::QueryProductionRequest*,v1::QueryProductionResponse*) override {return guardedUnavailable(auth_,context,"/palletizing.v1.HistoryService/QueryProduction");}
    grpc::Status GetProductionStatistics(grpc::ServerContext* context,const v1::GetProductionStatisticsRequest*,v1::ProductionStatistics*) override {return guardedUnavailable(auth_,context,"/palletizing.v1.HistoryService/GetProductionStatistics");}
private: AuthManager& auth_;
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
