#pragma once
#include "server/auth_crypto.h"
#include "server/database_executor.h"
#include "palletizing/v1/management.pb.h"
#include <grpcpp/server_context.h>
#include <grpcpp/support/status.h>
#include <chrono>
#include <functional>
#include <mutex>
#include <QVariantMap>
#include <QJsonObject>
namespace palletizing {
struct AuthOptions { int iterations=600000; qint64 sessionTtlMs=28800000; };
struct RpcIdentity { QByteArray tokenHash; qint64 deadlineMs=0; };
struct AuthResult {
    grpc::StatusCode code=grpc::StatusCode::OK;
    v1::BusinessCode business=v1::BUSINESS_CODE_OK;
    std::string message;
    QByteArray payload;
    std::string entity;
    quint64 version=0;
    bool ok() const { return code==grpc::StatusCode::OK; }
};
qint64 requestDeadline(grpc::ServerContext*);
AuthResult identityFromContext(grpc::ServerContext*,RpcIdentity*);
grpc::Status finishAuth(grpc::ServerContext*,const AuthResult&,const std::string& requestId={});
struct PublicMutation {AuthResult result;QJsonObject auditFields;QString robotId;QString taskId={};};
class AuthManager {
public:
    using Clock=std::function<qint64()>;
    AuthManager(DatabaseExecutor&,AuthKeys,AuthOptions={},Clock utcClock={},Clock monotonicClock={});
    AuthResult initializeAdmin(const std::string& username,const std::string& password,const std::string& displayName);
    AuthResult login(const v1::LoginRequest&,qint64 deadlineMs=0);
    AuthResult logout(const RpcIdentity&);
    AuthResult authorize(const RpcIdentity&,const std::string& fullMethod);
    // Both callbacks run on the DB actor inside its transaction, after a fresh session/role check.
    using AuthorizedQuery=std::function<AuthResult(QSqlDatabase&,const v1::UserInfo&,qint64)>;
    using PublicEdit=std::function<PublicMutation(QSqlDatabase&,const v1::UserInfo&,qint64)>;
    AuthResult queryAuthorized(const RpcIdentity&,const std::string& method,AuthorizedQuery);
    // For non-secret payloads only. Secret-bearing user commands keep their HMAC path.
    AuthResult mutatePublic(const RpcIdentity&,const std::string& method,const v1::MutationContext&,const QByteArray& canonical,PublicEdit,bool validPayload=true,bool requireExpectedVersion=false);
    std::string signCursor(QJsonObject) const;
    bool decodeCursor(const std::string&,QJsonObject*) const;
    AuthResult listUsers(const RpcIdentity&,const v1::ListUsersRequest&);
    AuthResult createUser(const RpcIdentity&,const v1::CreateUserRequest&);
    AuthResult updateUser(const RpcIdentity&,const v1::UpdateUserRequest&);
private:
    AuthResult work(DatabaseExecutor::Work,DatabaseWorkMode=DatabaseWorkMode::WriteTransaction);
    QVariantMap checkedUser(QSqlDatabase&,const RpcIdentity&,const std::string& method);
    void audit(QSqlDatabase&,const QString& actor,const QString& request,const QString& action,v1::BusinessCode,const QJsonObject& fields={},const QString& robotId={},const QString& taskId={});
    bool startLogin(const QString& username);
    void endLogin(const QString& username,bool success);
    DatabaseExecutor& database_;
    AuthKeys keys_;
    AuthOptions options_;
    Clock now_,steady_;
    QByteArray dummySalt_,dummyHash_;
    std::mutex limiterMutex_;
    struct Attempt {int failures=0;qint64 retryAt=0,lastUse=0;};
    QMap<QString,Attempt> attempts_;
    int activeLogins_=0;
    double loginBudget_=20;
    qint64 budgetAt_=0;
};
}
