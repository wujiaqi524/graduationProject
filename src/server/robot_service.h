#pragma once
#include "palletizing/v1/robot.grpc.pb.h"
#include "server/robot_catalog.h"
#include "server/auth_manager.h"
#include "server/simulation_runtime.h"
namespace palletizing {
class RobotService final : public v1::RobotService::Service {
public:
    RobotService(AuthManager& auth,RobotCatalog& catalog,SimulationRuntime& simulation);
    grpc::Status GetCapabilities(grpc::ServerContext*, const v1::GetCapabilitiesRequest*,
                                 v1::GetCapabilitiesResponse*) override;
    grpc::Status ListRobots(grpc::ServerContext*,const v1::ListRobotsRequest*,v1::ListRobotsResponse*) override;
    grpc::Status GetRobotSnapshot(grpc::ServerContext*,const v1::GetRobotSnapshotRequest*,v1::RobotSnapshot*) override;
    grpc::Status UpdateRobotMetadata(grpc::ServerContext*,const v1::UpdateRobotMetadataRequest*,v1::UpdateRobotMetadataResponse*) override;
    grpc::Status SubscribeRobot(grpc::ServerContext*,const v1::SubscribeRobotRequest*,grpc::ServerWriter<v1::RobotStreamMessage>*) override;
private:
    AuthManager& auth_;
    RobotCatalog& catalog_;
    SimulationRuntime& simulation_;
};
}
