#include "server/robot_service.h"
#include "server/auth_services.h"
namespace palletizing {
namespace {
AuthResult unexpected() {return {grpc::StatusCode::INTERNAL,v1::BUSINESS_CODE_STORAGE_FAILURE,"Robot operation unavailable",{},{},0};}
template<class Reply,class Callback>
grpc::Status invoke(grpc::ServerContext* context,Reply* reply,Callback callback,const std::string& request={}) {
    try {
        RpcIdentity identity;const auto parsed=identityFromContext(context,&identity);if(!parsed.ok())return finishAuth(context,parsed);
        const auto result=callback(identity);if(!result.ok())return finishAuth(context,result,request);
        if(!reply->ParseFromArray(result.payload.constData(),int(result.payload.size())))return finishAuth(context,unexpected());
        return grpc::Status::OK;
    }catch(...){return finishAuth(context,unexpected());}
}
}
RobotService::RobotService(AuthManager& auth,RobotCatalog& catalog,SimulationRuntime& simulation):auth_(auth),catalog_(catalog),simulation_(simulation) {}
grpc::Status RobotService::GetCapabilities(grpc::ServerContext* context,const v1::GetCapabilitiesRequest* request,v1::GetCapabilitiesResponse* response) {
    try {
        const auto result=catalog_.capabilities(*request);if(!result.ok())return finishAuth(context,result);
        if(!response->ParseFromArray(result.payload.constData(),int(result.payload.size())))return finishAuth(context,unexpected());
        return grpc::Status::OK;
    }catch(...){return finishAuth(context,unexpected());}
}
grpc::Status RobotService::ListRobots(grpc::ServerContext* context,const v1::ListRobotsRequest* request,v1::ListRobotsResponse* response) {
    return invoke(context,response,[&](const RpcIdentity& identity){return catalog_.list(identity,*request);});
}
grpc::Status RobotService::UpdateRobotMetadata(grpc::ServerContext* context,const v1::UpdateRobotMetadataRequest* request,v1::UpdateRobotMetadataResponse* response) {
    return invoke(context,response,[&](const RpcIdentity& identity){return catalog_.update(identity,*request);},request->context().request_id());
}
grpc::Status RobotService::GetRobotSnapshot(grpc::ServerContext* context,const v1::GetRobotSnapshotRequest* request,v1::RobotSnapshot* response) {return invoke(context,response,[&](const RpcIdentity& identity){return simulation_.snapshot(identity,*request);});}
grpc::Status RobotService::SubscribeRobot(grpc::ServerContext* context,const v1::SubscribeRobotRequest*,grpc::ServerWriter<v1::RobotStreamMessage>*) {return guardedUnavailable(auth_,context,"/palletizing.v1.RobotService/SubscribeRobot");}
}
