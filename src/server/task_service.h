#pragma once
#include "server/task_catalog.h"
#include "palletizing/v1/management.grpc.pb.h"
namespace palletizing {
class TaskService final:public v1::TaskService::Service {
public:
    explicit TaskService(TaskCatalog& catalog,AuthManager& auth):catalog_(catalog),auth_(auth){}
    grpc::Status CreateTask(grpc::ServerContext*,const v1::CreateTaskRequest*,v1::CreateTaskResponse*) override;
    grpc::Status GetTask(grpc::ServerContext*,const v1::GetTaskRequest*,v1::TaskSnapshot*) override;
    grpc::Status ListTasks(grpc::ServerContext*,const v1::ListTasksRequest*,v1::ListTasksResponse*) override;
    grpc::Status ExecuteTaskCommand(grpc::ServerContext*,const v1::ExecuteTaskCommandRequest*,v1::ExecuteTaskCommandResponse*) override;
    grpc::Status GetCommandResult(grpc::ServerContext*,const v1::GetCommandResultRequest*,v1::GetCommandResultResponse*) override;
private:TaskCatalog& catalog_;AuthManager& auth_;
};
}
