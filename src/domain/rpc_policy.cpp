#include "domain/rpc_policy.h"
namespace palletizing::domain {
std::optional<RpcPolicy> rpcPolicy(std::string_view method) {
    struct Entry { std::string_view method; RpcPolicy policy; };
    static constexpr Entry entries[]{
        {"/palletizing.v1.AuthService/Login", {Permission::Read, false, true, false, false, false}},
        {"/palletizing.v1.AuthService/Logout", {Permission::Read, true, true, false, false, false}},
        {"/palletizing.v1.AuthService/GetCurrentUser", {Permission::Read, true, false, false, false, false}},
        {"/palletizing.v1.UserService/ListUsers", {Permission::ManageUsers, true, false, false, false, false}},
        {"/palletizing.v1.UserService/CreateUser", {Permission::ManageUsers, true, true, false, true, false}},
        {"/palletizing.v1.UserService/UpdateUser", {Permission::ManageUsers, true, true, true, true, false}},
        {"/palletizing.v1.RobotService/GetCapabilities", {Permission::Read, false, false, false, false, false}},
        {"/palletizing.v1.RobotService/ListRobots", {Permission::Read, true, false, false, false, false}},
        {"/palletizing.v1.RobotService/GetRobotSnapshot", {Permission::Read, true, false, false, false, false}},
        {"/palletizing.v1.RobotService/SubscribeRobot", {Permission::Read, true, false, false, false, false}},
        {"/palletizing.v1.RobotService/UpdateRobotMetadata", {Permission::ManageConnections, true, true, true, true, false}},
        {"/palletizing.v1.RecipeService/ListRecipes", {Permission::Read, true, false, false, false, false}},
        {"/palletizing.v1.RecipeService/GetRecipe", {Permission::Read, true, false, false, false, false}},
        {"/palletizing.v1.RecipeService/SaveRecipe", {Permission::EditRecipe, true, true, false, true, false}},
        {"/palletizing.v1.RecipeService/ArchiveRecipe", {Permission::EditRecipe, true, true, true, true, false}},
        {"/palletizing.v1.TaskService/GetTask", {Permission::Read, true, false, false, false, false}},
        {"/palletizing.v1.TaskService/ListTasks", {Permission::Read, true, false, false, false, false}},
        {"/palletizing.v1.TaskService/GetCommandResult", {Permission::Read, true, false, false, false, false}},
        {"/palletizing.v1.TaskService/CreateTask", {Permission::ControlTask, true, true, false, true, false}},
        {"/palletizing.v1.TaskService/ExecuteTaskCommand", {Permission::ControlTask, true, true, true, true, false}},
        {"/palletizing.v1.AlarmService/ListAlarms", {Permission::Read, true, false, false, false, false}},
        {"/palletizing.v1.AlarmService/AcknowledgeAlarm", {Permission::AcknowledgeAlarm, true, true, true, true, false}},
        {"/palletizing.v1.HistoryService/QueryEvents", {Permission::Read, true, false, false, false, false}},
        {"/palletizing.v1.HistoryService/QueryTelemetry", {Permission::Read, true, false, false, false, false}},
        {"/palletizing.v1.HistoryService/QueryAudit", {Permission::Read, true, false, false, false, false}},
        {"/palletizing.v1.HistoryService/QueryProduction", {Permission::Read, true, false, false, false, false}},
        {"/palletizing.v1.HistoryService/GetProductionStatistics", {Permission::Read, true, false, false, false, false}},
        {"/palletizing.v1.SimulatorService/LoadScenario", {Permission::InjectFault, true, true, false, true, true}},
        {"/palletizing.v1.SimulatorService/InjectFault", {Permission::InjectFault, true, true, false, true, true}},
        {"/palletizing.v1.SimulatorService/ClearFault", {Permission::InjectFault, true, true, true, true, true}},
    };
    for (const auto& entry : entries) if (entry.method == method) return entry.policy;
    return std::nullopt;
}
}
