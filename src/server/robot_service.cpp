#include "server/robot_service.h"
#include "server/auth_services.h"
#include "common/version.h"
#include "simulator/robot_registry.h"
namespace palletizing {
RobotService::RobotService(AuthManager& auth) : auth_(auth),robots_(defaultSimulatedRobots()) {}
grpc::Status RobotService::GetCapabilities(grpc::ServerContext* context, const v1::GetCapabilitiesRequest* request,
                                           v1::GetCapabilitiesResponse* response) {
    if (request->robot_id().size() > 128)
        return finishAuth(context,{grpc::StatusCode::INVALID_ARGUMENT,v1::BUSINESS_CODE_INVALID_ARGUMENT,"robot_id exceeds 128 bytes",{},{},0});
    if (request->protocol_major() != 0 && request->protocol_major() != kProtocolMajor)
        return finishAuth(context,{grpc::StatusCode::FAILED_PRECONDITION,v1::BUSINESS_CODE_INVALID_ARGUMENT,"Unsupported protocol major",{},{},0});
    response->set_server_version(kServerVersion);
    response->set_protocol_major(kProtocolMajor);
    for (const auto& robot : robots_) {
        if (!request->robot_id().empty() && request->robot_id() != robot.id) continue;
        auto* result = response->add_robots();
        result->set_robot_id(robot.id);
        result->set_name(robot.name);
        result->set_group(robot.group);
        result->set_axis_count(robot.axisCount);
        result->set_simulated(true);
    }
    if (response->robots().empty()) return finishAuth(context,{grpc::StatusCode::NOT_FOUND,v1::BUSINESS_CODE_NOT_FOUND,"Unknown robot identity",{},{},0});
    response->add_features("get_capabilities");
    response->add_features("simulated_identity");
    response->add_features("auth_sessions");
    response->add_features("user_management");
    return grpc::Status::OK;
}
grpc::Status RobotService::ListRobots(grpc::ServerContext* context,const v1::ListRobotsRequest*,v1::ListRobotsResponse*) {return guardedUnavailable(auth_,context,"/palletizing.v1.RobotService/ListRobots");}
grpc::Status RobotService::GetRobotSnapshot(grpc::ServerContext* context,const v1::GetRobotSnapshotRequest*,v1::RobotSnapshot*) {return guardedUnavailable(auth_,context,"/palletizing.v1.RobotService/GetRobotSnapshot");}
grpc::Status RobotService::UpdateRobotMetadata(grpc::ServerContext* context,const v1::UpdateRobotMetadataRequest*,v1::UpdateRobotMetadataResponse*) {return guardedUnavailable(auth_,context,"/palletizing.v1.RobotService/UpdateRobotMetadata");}
grpc::Status RobotService::SubscribeRobot(grpc::ServerContext* context,const v1::SubscribeRobotRequest*,grpc::ServerWriter<v1::RobotStreamMessage>*) {return guardedUnavailable(auth_,context,"/palletizing.v1.RobotService/SubscribeRobot");}
}
