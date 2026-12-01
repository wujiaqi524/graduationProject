#include "server/robot_service.h"
#include "common/version.h"
#include "simulator/robot_registry.h"
namespace palletizing {
RobotService::RobotService() : robots_(defaultSimulatedRobots()) {}
grpc::Status RobotService::GetCapabilities(grpc::ServerContext*, const v1::GetCapabilitiesRequest* request,
                                           v1::GetCapabilitiesResponse* response) {
    if (request->robot_id().size() > 128)
        return {grpc::StatusCode::INVALID_ARGUMENT, "robot_id exceeds 128 bytes"};
    if (request->protocol_major() != 0 && request->protocol_major() != kProtocolMajor)
        return {grpc::StatusCode::FAILED_PRECONDITION, "Unsupported protocol major"};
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
    if (response->robots().empty()) return {grpc::StatusCode::NOT_FOUND, "Unknown robot identity"};
    response->add_features("get_capabilities");
    response->add_features("simulated_identity");
    return grpc::Status::OK;
}
}
