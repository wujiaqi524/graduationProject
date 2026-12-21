#pragma once
#include "server/auth_manager.h"
#include "server/robot_configuration.h"
#include <QStringList>
namespace palletizing {
class TaskCatalog {
public:
    TaskCatalog(AuthManager&,const RobotConfiguration&);
    AuthResult create(const RpcIdentity&,const v1::CreateTaskRequest&);
    AuthResult get(const RpcIdentity&,const v1::GetTaskRequest&);
    AuthResult list(const RpcIdentity&,const v1::ListTasksRequest&);
private:
    AuthManager& auth_;
    QStringList activeRobots_;
};
}
