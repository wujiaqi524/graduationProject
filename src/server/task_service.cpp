#include "server/task_service.h"
#include "server/auth_services.h"
namespace palletizing {
namespace {
template<class Reply,class Callback>
grpc::Status invoke(grpc::ServerContext* context,Reply* reply,Callback callback,const std::string& id={}){
    const AuthResult unexpected{grpc::StatusCode::INTERNAL,v1::BUSINESS_CODE_STORAGE_FAILURE,"Task operation unavailable",{},{},0};
    try{RpcIdentity identity;const auto parsed=identityFromContext(context,&identity);if(!parsed.ok())return finishAuth(context,parsed);
        const auto result=callback(identity);if(!result.ok())return finishAuth(context,result,id);
        if(!reply->ParseFromArray(result.payload.constData(),int(result.payload.size())))return finishAuth(context,unexpected);
        return grpc::Status::OK;
    }catch(...){return finishAuth(context,unexpected);}
}
}
grpc::Status TaskService::CreateTask(grpc::ServerContext* c,const v1::CreateTaskRequest* q,v1::CreateTaskResponse* r){return invoke(c,r,[&](const RpcIdentity& id){return catalog_.create(id,*q);},q->context().request_id());}
grpc::Status TaskService::GetTask(grpc::ServerContext* c,const v1::GetTaskRequest* q,v1::TaskSnapshot* r){return invoke(c,r,[&](const RpcIdentity& id){return catalog_.get(id,*q);});}
grpc::Status TaskService::ListTasks(grpc::ServerContext* c,const v1::ListTasksRequest* q,v1::ListTasksResponse* r){return invoke(c,r,[&](const RpcIdentity& id){return catalog_.list(id,*q);});}
grpc::Status TaskService::ExecuteTaskCommand(grpc::ServerContext* c,const v1::ExecuteTaskCommandRequest* q,v1::ExecuteTaskCommandResponse* r){return invoke(c,r,[&](const RpcIdentity& id){return catalog_.execute(id,*q);},q->context().request_id());}
grpc::Status TaskService::GetCommandResult(grpc::ServerContext* c,const v1::GetCommandResultRequest* q,v1::GetCommandResultResponse* r){return invoke(c,r,[&](const RpcIdentity& id){return catalog_.commandResult(id,*q);});}
}
