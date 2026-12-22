#pragma once
#include "server/task_catalog.h"
#include "simulator/robot_adapter.h"
#include "palletizing/v1/robot.pb.h"
#include <map>
namespace palletizing {
// All model access is serialized by DatabaseExecutor. Model publication follows durable placement/checkpoint commits.
class SimulationRuntime {
public:
    SimulationRuntime(DatabaseExecutor&,AuthManager&,TaskCatalog&,const RobotConfiguration&,quint64 seed,bool commitPlacements=true);
    RuntimeResult initialize();
    RuntimeResult poll();
    AuthResult snapshot(const RpcIdentity&,const v1::GetRobotSnapshotRequest&);
private:
    struct RobotModel {
        ConfiguredRobot config;
        simulation::DeterministicAdapter adapter;
        quint64 sequence=0;
    };
    v1::RobotSnapshot observe(QSqlDatabase&,RobotModel&,qint64 utc,qint64 steady);
    DatabaseExecutor& database_;
    AuthManager& auth_;
    TaskCatalog& tasks_;
    std::map<QString,RobotModel> robots_;
    QString serverId_;
    bool commitPlacements_;
};
}
