#pragma once
#include "server/auth_manager.h"
#include "server/robot_configuration.h"
#include <QStringList>
#include "simulator/robot_adapter.h"
namespace palletizing {
struct TaskClockOptions {std::function<qint64()> utcClock,steadyClock;};
class TaskCatalog {
public:
    TaskCatalog(AuthManager&,const RobotConfiguration&,TaskClockOptions={});
    RuntimeResult recover(DatabaseExecutor&);
    // Internal actor-thread read; callers supply their own authorization/transaction.
    static v1::TaskSnapshot snapshotInTransaction(QSqlDatabase&,const std::string&,qint64 now);
    // Internal producer APIs; caller owns the actor transaction, no network exposure.
    AuthResult placeInTransaction(QSqlDatabase&,const simulation::Placement&,const QString& sourceBoot,qint64 utc,qint64 steady);
    AuthResult failInTransaction(QSqlDatabase&,const std::string& taskId,quint64 expectedVersion,const std::string& reason,qint64 utc,qint64 steady);
    qint64 checkpointInTransaction(QSqlDatabase&,const std::string& taskId,qint64 utc,qint64 steady,bool close=false,bool force=false);
    static void summarizeInTransaction(QSqlDatabase&,const v1::TaskSnapshot&);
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
