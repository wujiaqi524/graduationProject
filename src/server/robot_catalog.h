#pragma once
#include "server/auth_manager.h"
#include "server/robot_configuration.h"
#include "palletizing/v1/robot.pb.h"
namespace palletizing {
class RobotCatalog {
public:
    RobotCatalog(DatabaseExecutor&,AuthManager&,RobotConfiguration);
    RuntimeResult initialize();
    AuthResult capabilities(const v1::GetCapabilitiesRequest&);
    AuthResult list(const RpcIdentity&,const v1::ListRobotsRequest&);
    AuthResult update(const RpcIdentity&,const v1::UpdateRobotMetadataRequest&);
    int size() const {return int(configuration_.size());}
private:
    QString filter() const;
    QVariantList ids() const;
    DatabaseExecutor& database_;
    AuthManager& auth_;
    const RobotConfiguration configuration_;
};
}
