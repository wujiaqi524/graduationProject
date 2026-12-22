#pragma once
#include "server/auth_manager.h"
#include "server/robot_configuration.h"
#include <QStringList>
namespace palletizing {
struct TaskClockOptions {std::function<qint64()> utcClock,steadyClock;};
class TaskCatalog {
public:
    TaskCatalog(AuthManager&,const RobotConfiguration&,TaskClockOptions={});
    RuntimeResult recover(DatabaseExecutor&);
    AuthResult execute(const RpcIdentity&,const v1::ExecuteTaskCommandRequest&);
    AuthResult commandResult(const RpcIdentity&,const v1::GetCommandResultRequest&);
    AuthResult create(const RpcIdentity&,const v1::CreateTaskRequest&);
    AuthResult get(const RpcIdentity&,const v1::GetTaskRequest&);
    AuthResult list(const RpcIdentity&,const v1::ListTasksRequest&);
private:
    AuthManager& auth_;
    QStringList activeRobots_;
    std::function<qint64()> utc_,steady_;
    QString bootId_;
};
}
