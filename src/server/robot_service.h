#pragma once
#include "palletizing/v1/robot.grpc.pb.h"
#include "domain/robot.h"
#include "server/auth_manager.h"
#include <vector>
namespace palletizing {
class RobotService final : public v1::RobotService::Service {
public:
    explicit RobotService(AuthManager& auth);
    grpc::Status GetCapabilities(grpc::ServerContext*, const v1::GetCapabilitiesRequest*,
                                 v1::GetCapabilitiesResponse*) override;
    grpc::Status ListRobots(grpc::ServerContext*,const v1::ListRobotsRequest*,v1::ListRobotsResponse*) override;
    grpc::Status GetRobotSnapshot(grpc::ServerContext*,const v1::GetRobotSnapshotRequest*,v1::RobotSnapshot*) override;
    grpc::Status UpdateRobotMetadata(grpc::ServerContext*,const v1::UpdateRobotMetadataRequest*,v1::UpdateRobotMetadataResponse*) override;
    grpc::Status SubscribeRobot(grpc::ServerContext*,const v1::SubscribeRobotRequest*,grpc::ServerWriter<v1::RobotStreamMessage>*) override;
private:
    AuthManager& auth_;
    const std::vector<RobotIdentity> robots_;
};
}
