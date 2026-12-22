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
    // Internal actor-thread read; callers supply their own authorization/transaction.
    static v1::TaskSnapshot snapshotInTransaction(QSqlDatabase&,const std::string&,qint64 now);
    const QString& bootId() const {return bootId_;}
    qint64 utcNow() const {return utc_();}
    qint64 steadyNow() const {return steady_();}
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
