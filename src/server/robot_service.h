#pragma once
#include "palletizing/v1/robot.grpc.pb.h"
#include "domain/robot.h"
#include <vector>
namespace palletizing {
class RobotService final : public v1::RobotService::Service {
public:
    RobotService();
    grpc::Status GetCapabilities(grpc::ServerContext*, const v1::GetCapabilitiesRequest*,
                                 v1::GetCapabilitiesResponse*) override;
private:
    const std::vector<RobotIdentity> robots_;
};
}
