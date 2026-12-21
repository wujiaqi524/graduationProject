#include "server/auth_manager.h"
#include "server/sql_helpers.h"
#include "domain/rpc_policy.h"
#include <openssl/crypto.h>
#include <QDateTime>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSqlQuery>
#include <QUuid>
#include <algorithm>
#include <limits>
#include <stdexcept>
namespace palletizing {
namespace {
using Code=grpc::StatusCode;
constexpr auto kCreate="/palletizing.v1.UserService/CreateUser";
constexpr auto kUpdate="/palletizing.v1.UserService/UpdateUser";
const QString userColumns="user_id,username,display_name,role,enabled,auth_version,version";
using StorageError=DatabaseFailure;
QSqlQuery sql(QSqlDatabase& db,const QString& text,const QVariantList& values={}) {return checkedQuery(db,text,values);}

QByteArray bytes(const google::protobuf::MessageLite& message) { return QByteArray::fromStdString(message.SerializeAsString()); }
QVariantMap envelope(Code code=Code::OK,v1::BusinessCode business=v1::BUSINESS_CODE_OK,const QString& message={},
                     const QByteArray& payload={},const QString& entity={},quint64 version=0) {
    return {{"code",int(code)},{"business",int(business)},{"message",message},{"payload",payload.isNull()?QByteArray(""):payload},{"entity",entity.isNull()?QStringLiteral(""):entity},{"version",QVariant::fromValue(version)}};
}
RuntimeResult response(const QVariantMap& body) {return RuntimeResult::success(body);}
AuthResult unpack(const QVariantMap& body) {
    return {static_cast<Code>(body["code"].toInt()),static_cast<v1::BusinessCode>(body["business"].toInt()),body["message"].toString().toStdString(),
            body["payload"].toByteArray(),body["entity"].toString().toStdString(),body["version"].toULongLong()};
}
QVariantMap denied() {return envelope(Code::UNAUTHENTICATED,v1::BUSINESS_CODE_SESSION_EXPIRED,"Authentication required or session expired");}
QVariantMap invalidCredentials() {return envelope(Code::UNAUTHENTICATED,v1::BUSINESS_CODE_PERMISSION_DENIED,"Invalid credentials");}
QVariantMap invalid() {return envelope(Code::INVALID_ARGUMENT,v1::BUSINESS_CODE_INVALID_ARGUMENT,"Invalid request fields");}
QVariantMap userRow(QSqlQuery& q) {
    const char* names[]{"user_id","username","display_name","role","enabled","auth_version","version"};QVariantMap row;
    for(int i=0;i<7;++i)row[names[i]]=q.value(i);
    return row;
}
v1::Role protoRole(const QString& role) {
    if(role=="ADMIN")return v1::ROLE_ADMIN;
    if(role=="OPERATOR")return v1::ROLE_OPERATOR;
    if(role=="VIEWER")return v1::ROLE_VIEWER;
    return v1::ROLE_UNSPECIFIED;
}
QString roleName(v1::Role role) {
    if(role==v1::ROLE_ADMIN)return "ADMIN";
    if(role==v1::ROLE_OPERATOR)return "OPERATOR";
    if(role==v1::ROLE_VIEWER)return "VIEWER";
    return {};
}
v1::UserInfo userInfo(const QVariantMap& row) {
    v1::UserInfo info;info.set_user_id(row["user_id"].toString().toStdString());info.set_username(row["username"].toString().toStdString());
    info.set_display_name(row["display_name"].toString().toStdString());info.set_role(protoRole(row["role"].toString()));
    info.set_enabled(row["enabled"].toBool());info.set_auth_version(row["auth_version"].toULongLong());info.set_version(row["version"].toULongLong());return info;
}
QJsonObject securitySummary(const v1::UserInfo& user) {
    return {{"role",roleName(user.role())},{"enabled",user.enabled()},{"auth_version",QString::number(user.auth_version())},{"version",QString::number(user.version())}};
}
bool requestIdValid(const std::string& id) {
    if(id.empty()||id.size()>128)return false;
    for(const unsigned char c:id)if(!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='_'||c=='.'||c==':'||c=='-'))return false;
    return true;
}
bool contextValid(const v1::MutationContext& c,bool edit) {
    if(!requestIdValid(c.request_id())||c.has_expected_version()!=edit)return false;
    return !edit || (c.expected_version()>0 && c.expected_version()<quint64(std::numeric_limits<qint64>::max()));
}
void number(QByteArray& out,quint64 value) {for(int n=7;n>=0;--n)out.append(char((value>>(n*8))&255));}
void frame(QByteArray& out,const std::string& value) {number(out,value.size());out.append(value.data(),qsizetype(value.size()));}
QByteArray canonical(const v1::CreateUserRequest& r) {
    QByteArray out;frame(out,"palletizing.user-mutation.v1");frame(out,kCreate);number(out,r.context().has_expected_version());number(out,r.context().expected_version());
    frame(out,r.username());frame(out,r.display_name());frame(out,r.initial_password());number(out,r.role());return out;
}
QByteArray canonical(const v1::UpdateUserRequest& r) {
    QByteArray out;frame(out,"palletizing.user-mutation.v1");frame(out,kUpdate);number(out,r.context().has_expected_version());number(out,r.context().expected_version());frame(out,r.user_id());
    number(out,r.has_role());number(out,r.role());number(out,r.has_enabled());number(out,r.enabled());
    number(out,r.has_new_password());frame(out,r.new_password());number(out,r.has_display_name());frame(out,r.display_name());return out;
}
struct Replay {bool found=false;QVariantMap body;};
Replay replay(QSqlDatabase& db,const QString& actor,const std::string& request,const char* method,const QMap<QString,QByteArray>& fingerprints,const QString& algorithm="HMAC-SHA256") {
    auto q=sql(db,"SELECT method,payload_hash,payload_hash_algorithm,payload_hash_key_id,canonical_version,grpc_code,result_code,result_body,entity_id,entity_version FROM command_results WHERE user_id=? AND request_id=?",{actor,QString::fromStdString(request)});
    if(!q.next())return {};
    if(q.value(0).toString()!=QString::fromLatin1(method))return {true,envelope(Code::ALREADY_EXISTS,v1::BUSINESS_CODE_REQUEST_ID_REUSED,"Request ID already used for different content")};
        const auto storedAlgorithm=q.value(2).toString();
    if(storedAlgorithm!=algorithm)return {true,envelope(Code::ALREADY_EXISTS,v1::BUSINESS_CODE_REQUEST_ID_REUSED,"Request ID already used for different content")};
    const auto key=q.value(3).toString();
    if(!fingerprints.contains(key))return {true,envelope(Code::FAILED_PRECONDITION,v1::BUSINESS_CODE_STORAGE_FAILURE,"Required idempotency key unavailable")};
    if(q.value(0).toString()!=QString::fromLatin1(method)||q.value(2).toString()!=algorithm||q.value(4).toInt()!=1||!constantTimeEqual(q.value(1).toByteArray(),fingerprints[key]))
        return {true,envelope(Code::ALREADY_EXISTS,v1::BUSINESS_CODE_REQUEST_ID_REUSED,"Request ID already used for different content")};
    bool ok=false;const int business=q.value(6).toString().toInt(&ok);const int code=q.value(5).toInt();
    if(!ok || !v1::BusinessCode_IsValid(business) || code<0 || code>16)throw StorageError{};
    if(code!=0) {
        v1::ErrorDetail detail;const auto body=q.value(7).toByteArray();
        if(!detail.ParseFromArray(body.constData(),int(body.size())) || int(detail.code())!=business)throw StorageError{};
        return {true,envelope(static_cast<Code>(code),static_cast<v1::BusinessCode>(business),QString::fromStdString(detail.message()),{},q.value(8).toString(),q.value(9).toULongLong())};
    }
    return {true,envelope(Code::OK,static_cast<v1::BusinessCode>(business),{},q.value(7).toByteArray(),q.value(8).toString(),q.value(9).toULongLong())};
}
void storeResult(QSqlDatabase& db,const QString& actor,const std::string& request,const char* method,const AuthKeys& keys,
                 const QMap<QString,QByteArray>& fingerprints,const QVariantMap& body,qint64 time,const QString& algorithm="HMAC-SHA256") {
    auto payload=body["payload"].toByteArray();
    if(body["code"].toInt()!=0) {
        v1::ErrorDetail detail;detail.set_code(static_cast<v1::BusinessCode>(body["business"].toInt()));detail.set_message(body["message"].toString().toStdString());
        detail.set_request_id(request);detail.set_entity_id(body["entity"].toString().toStdString());detail.set_latest_version(body["version"].toULongLong());payload=bytes(detail);
    }
    sql(db,"INSERT INTO command_results(user_id,request_id,method,payload_hash,payload_hash_algorithm,payload_hash_key_id,canonical_version,result_code,grpc_code,result_body,entity_id,entity_version,server_time_ms) VALUES(?,?,?,?,?,?,?,?,?,?,?,?,?)",
        {actor,QString::fromStdString(request),QString::fromLatin1(method),fingerprints[algorithm=="SHA256"?QString{}:keys.activeId()],algorithm,algorithm=="SHA256"?QVariant(QMetaType::fromType<QString>()):QVariant(keys.activeId()),1,QString::number(body["business"].toInt()),body["code"],payload,body["entity"],body["version"].toLongLong(),time});
}
void mutation(v1::MutationResult* result,const QString& id,quint64 version,qint64 time,const std::string& request) {
    result->set_entity_id(id.toStdString());result->set_latest_version(version);result->set_server_time_utc_ms(time);result->set_request_id(request);result->set_code(v1::BUSINESS_CODE_OK);
}
}
qint64 requestDeadline(grpc::ServerContext* context) {
    const auto deadline=context->deadline();
    return deadline==std::chrono::system_clock::time_point::max()?std::numeric_limits<qint64>::max():
        std::chrono::duration_cast<std::chrono::milliseconds>(deadline.time_since_epoch()).count();
}
AuthResult identityFromContext(grpc::ServerContext* context,RpcIdentity* identity) {
    const auto& metadata=context->client_metadata();const auto range=metadata.equal_range("authorization");
    if(range.first==range.second)return unpack(denied());
    auto next=range.first;++next;if(next!=range.second)return unpack(denied());
    const auto raw=range.first->second;if(raw.size()!=50)return unpack(denied());
    const QByteArray header(raw.data(),qsizetype(raw.size()));if(!header.startsWith("Bearer "))return unpack(denied());
    const auto token=header.mid(7);
    for(const auto c:token)if(!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='-'||c=='_'))return unpack(denied());
    identity->tokenHash=sha256(token);
    identity->deadlineMs=requestDeadline(context);
    return {};
}
grpc::Status finishAuth(grpc::ServerContext* context,const AuthResult& result,const std::string& request) {
    if(result.ok())return grpc::Status::OK;
    v1::ErrorDetail detail;detail.set_code(result.business);detail.set_message(result.message);
    if(requestIdValid(request))detail.set_request_id(request);
    detail.set_entity_id(result.entity);detail.set_latest_version(result.version);
    detail.set_retryable(result.code==Code::RESOURCE_EXHAUSTED||result.code==Code::UNAVAILABLE);
    context->AddTrailingMetadata("palletizing-error-bin",detail.SerializeAsString());return {result.code,result.message};
}
AuthManager::AuthManager(DatabaseExecutor& database,AuthKeys keys,AuthOptions options,Clock clock,Clock monotonic)
    :database_(database),keys_(std::move(keys)),options_(options),now_(std::move(clock)),steady_(std::move(monotonic)),dummySalt_(secureRandom(16)),dummyHash_(secureRandom(32)) {
    if(options.iterations<600000 || options.iterations>5000000 || options.sessionTtlMs<1000 || options.sessionTtlMs>86400000)throw std::runtime_error("Invalid authentication options");
    if(!now_)now_=[] {return QDateTime::currentMSecsSinceEpoch();};
    if(!steady_)steady_=[] {return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();};
    budgetAt_=steady_();
}
AuthResult AuthManager::work(DatabaseExecutor::Work callback,DatabaseWorkMode mode) {
    auto result=database_.submit([callback=std::move(callback)](QSqlDatabase& db) {
        try{return callback(db);}catch(const StorageError&){return RuntimeResult::failure(RuntimeCode::StorageFailure,"Database operation failed");}
    },mode).get();
    if(result.ok())return unpack(result.value.toMap());
    if(result.code==RuntimeCode::QueueFull)return unpack(envelope(Code::RESOURCE_EXHAUSTED,v1::BUSINESS_CODE_STORAGE_FAILURE,"Database queue full"));
    return unpack(envelope(result.code==RuntimeCode::ExecutionFailure?Code::INTERNAL:Code::UNAVAILABLE,v1::BUSINESS_CODE_STORAGE_FAILURE,"Authentication storage unavailable"));
}
void AuthManager::audit(QSqlDatabase& db,const QString& actor,const QString& request,const QString& action,v1::BusinessCode result,const QJsonObject& fields,const QString& robotId,const QString& taskId) {
    sql(db,"INSERT INTO operation_logs(actor_id,request_id,action,before_after_json,result_code,occurred_at_ms,robot_id,task_id) VALUES(?,?,?,?,?,?,?,?)",
        {actor.isEmpty()?QVariant(QMetaType::fromType<QString>()):QVariant(actor),request.isEmpty()?QVariant(QMetaType::fromType<QString>()):QVariant(request),action,
         QString::fromUtf8(QJsonDocument(fields).toJson(QJsonDocument::Compact)),QString::number(int(result)),now_(),robotId.isEmpty()?QVariant(QMetaType::fromType<QString>()):QVariant(robotId),taskId.isEmpty()?QVariant(QMetaType::fromType<QString>()):QVariant(taskId)});
}
QVariantMap AuthManager::checkedUser(QSqlDatabase& db,const RpcIdentity& identity,const std::string& method) {
    if(identity.deadlineMs>0 && identity.deadlineMs<=now_())return envelope(Code::DEADLINE_EXCEEDED,v1::BUSINESS_CODE_INVALID_ARGUMENT,"Request deadline elapsed");
    if(identity.tokenHash.size()!=32)return denied();
    auto q=sql(db,"SELECT u.user_id,u.username,u.display_name,u.role,u.enabled,u.auth_version,u.version FROM sessions s JOIN users u ON u.user_id=s.user_id WHERE s.token_hash=? AND s.revoked=0 AND s.expires_at_ms>? AND u.enabled=1 AND s.auth_version=u.auth_version",{identity.tokenHash,now_()});
    if(!q.next())return denied();
    const auto user=userRow(q);
    const auto policy=domain::rpcPolicy(method);const auto role=user["role"].toString();
    const auto domainRole=role=="ADMIN"?domain::Role::Admin:role=="OPERATOR"?domain::Role::Operator:domain::Role::Viewer;
    if(protoRole(role)==v1::ROLE_UNSPECIFIED || !policy || !policy->authenticationRequired || !domain::isAuthorized(domainRole,policy->permission)) {
        audit(db,user["user_id"].toString(),{},QString::fromStdString(method)+":DENIED",v1::BUSINESS_CODE_PERMISSION_DENIED);
        return envelope(Code::PERMISSION_DENIED,v1::BUSINESS_CODE_PERMISSION_DENIED,"Permission denied");
    }
    auto result=envelope();result["user"]=user;result["payload"]=bytes(userInfo(user));return result;
}
AuthResult AuthManager::authorize(const RpcIdentity& identity,const std::string& method) {
    // Uses the same actor boundary as mutations; denied authenticated attempts are audited.
    return work([this,identity,method](QSqlDatabase& db){return response(checkedUser(db,identity,method));});
}
AuthResult AuthManager::queryAuthorized(const RpcIdentity& identity,const std::string& method,AuthorizedQuery callback) {
    return work([this,identity,method,callback=std::move(callback)](QSqlDatabase& db) {
        const auto checked=checkedUser(db,identity,method);if(checked["code"].toInt()!=0)return response(checked);
        const auto result=callback(db,userInfo(checked["user"].toMap()),now_());
        return response(envelope(result.code,result.business,QString::fromStdString(result.message),result.payload,QString::fromStdString(result.entity),result.version));
    });
}
AuthResult AuthManager::mutatePublic(const RpcIdentity& identity,const std::string& method,const v1::MutationContext& context,const QByteArray& canonical,PublicEdit callback,bool validPayload,bool requireExpectedVersion) {
    const auto allowed=authorize(identity,method);if(!allowed.ok())return allowed;
    const auto policy=domain::rpcPolicy(method);
    // Do not let a future caller accidentally hash an account password without a private key.
    if(!validPayload || !policy || !policy->persistedIdempotency || method.find("/palletizing.v1.UserService/")==0 || canonical.size()>8192 ||
       !contextValid(context,policy->expectedVersionRequired||requireExpectedVersion))return unpack(invalid());
    const QMap<QString,QByteArray> fingerprints{{QString{},sha256(canonical)}};
    return work([this,identity,method,context,fingerprints,callback=std::move(callback)](QSqlDatabase& db) {
        const auto checked=checkedUser(db,identity,method);if(checked["code"].toInt()!=0)return response(checked);
        const auto principal=userInfo(checked["user"].toMap());const auto actor=QString::fromStdString(principal.user_id());
        const auto cached=replay(db,actor,context.request_id(),method.c_str(),fingerprints,"SHA256");if(cached.found)return response(cached.body);
        const auto effect=callback(db,principal,now_());const auto& result=effect.result;
        const auto body=envelope(result.code,result.business,QString::fromStdString(result.message),result.payload,QString::fromStdString(result.entity),result.version);
        audit(db,actor,QString::fromStdString(context.request_id()),QString::fromStdString(method),result.business,effect.auditFields,effect.robotId,effect.taskId);
        storeResult(db,actor,context.request_id(),method.c_str(),keys_,fingerprints,body,now_(),"SHA256");return response(body);
    });
}
std::string AuthManager::signCursor(QJsonObject object) const {
    object["key"]=keys_.activeId();const auto encoded=QJsonDocument(object).toJson(QJsonDocument::Compact);
    return (encoded.toBase64(QByteArray::Base64UrlEncoding|QByteArray::OmitTrailingEquals)+'.'+hmac256(keys_.key(keys_.activeId()),encoded).toHex()).toStdString();
}
bool AuthManager::decodeCursor(const std::string& token,QJsonObject* output) const {
    if(!output||token.empty()||token.size()>2048)return false;
    const auto parts=QByteArray::fromStdString(token).split('.');
    if(parts.size()!=2||parts[1].size()!=64||QByteArray::fromHex(parts[1]).toHex()!=parts[1])return false;
    const auto decoded=QByteArray::fromBase64(parts[0],QByteArray::Base64UrlEncoding|QByteArray::AbortOnBase64DecodingErrors);
    if(decoded.toBase64(QByteArray::Base64UrlEncoding|QByteArray::OmitTrailingEquals)!=parts[0])return false;
    const auto document=QJsonDocument::fromJson(decoded);if(!document.isObject())return false;
    const auto object=document.object();const auto key=keys_.key(object["key"].toString());
    if(key.isEmpty()||!constantTimeEqual(QByteArray::fromHex(parts[1]),hmac256(key,decoded)))return false;
    *output=object;return true;
}
bool AuthManager::startLogin(const QString& username) {
    std::lock_guard<std::mutex> lock(limiterMutex_);const auto time=steady_();
    loginBudget_=std::min(20.0,loginBudget_+double(std::max(qint64(0),time-budgetAt_))*0.002);budgetAt_=time;
    if(activeLogins_>=2 || loginBudget_<1)return false;
    if(attempts_.contains(username) && attempts_[username].retryAt>time)return false;
    if(!attempts_.contains(username) && attempts_.size()>=1024) {
        auto oldest=attempts_.begin();for(auto i=attempts_.begin();i!=attempts_.end();++i)if(i->lastUse<oldest->lastUse)oldest=i;
        attempts_.erase(oldest);
    }
    attempts_[username].lastUse=time;loginBudget_-=1;++activeLogins_;return true;
}
void AuthManager::endLogin(const QString& username,bool success) {
    std::lock_guard<std::mutex> lock(limiterMutex_);--activeLogins_;
    auto& state=attempts_[username];if(success){state.failures=0;state.retryAt=0;return;}
    state.failures=std::min(state.failures+1,8);if(state.failures>=3)state.retryAt=steady_()+std::min(qint64(30000),qint64(1000)<<(state.failures-3));
}
AuthResult AuthManager::initializeAdmin(const std::string& username,const std::string& password,const std::string& display) {
    if(!validUsername(username)||!validPassword(password)||!validDisplayName(display))return unpack(invalid());
    if(!keys_.available())return unpack(envelope(Code::FAILED_PRECONDITION,v1::BUSINESS_CODE_STORAGE_FAILURE,"Authentication key unavailable"));
    const auto salt=secureRandom(16),hash=passwordDigest(QByteArray::fromStdString(password),salt,options_.iterations);
    return work([this,username,display,salt,hash](QSqlDatabase& db) {
        auto count=sql(db,"SELECT count(*) FROM users");if(!count.next())throw StorageError{};
        if(count.value(0).toInt()!=0)return response(envelope(Code::FAILED_PRECONDITION,v1::BUSINESS_CODE_INVALID_STATE,"Administrator initialization already completed"));
        const auto id=QUuid::createUuid().toString(QUuid::WithoutBraces);
        sql(db,"INSERT INTO users(user_id,username,display_name,password_hash,salt,kdf_algorithm,kdf_iterations,role,created_at_ms) VALUES(?,?,?,?,?,'PBKDF2-HMAC-SHA256',?,'ADMIN',?)",
            {id,QString::fromStdString(username),QString::fromStdString(display),hash,salt,options_.iterations,now_()});
        audit(db,id,{},"ADMIN_INITIALIZED",v1::BUSINESS_CODE_OK,{{"target_user_id",id}});
        auto q=sql(db,"SELECT "+userColumns+" FROM users WHERE user_id=?",{id});if(!q.next())throw StorageError{};
        return response(envelope(Code::OK,v1::BUSINESS_CODE_OK,{},bytes(userInfo(userRow(q)))));
    });
}
AuthResult AuthManager::login(const v1::LoginRequest& request,qint64 deadlineMs) {
    if(!validUsername(request.username()) || request.password().size()>512)return unpack(invalidCredentials());
    const auto name=QString::fromStdString(request.username()).toLower();
    if(!startLogin(name))return unpack(envelope(Code::RESOURCE_EXHAUSTED,v1::BUSINESS_CODE_PERMISSION_DENIED,"Login temporarily limited"));
    bool succeeded=false;
    struct End {AuthManager* self;const QString& name;bool& success;~End(){self->endLogin(name,success);}} end{this,name,succeeded};
    QVariantMap credential;
    const auto read=work([&](QSqlDatabase& db) {
        auto q=sql(db,"SELECT user_id,password_hash,salt,kdf_iterations,auth_version,kdf_algorithm FROM users WHERE username=? COLLATE NOCASE",{name});
        if(q.next())credential={{"user_id",q.value(0)},{"hash",q.value(1)},{"salt",q.value(2)},{"iterations",q.value(3)},{"auth_version",q.value(4)},{"algorithm",q.value(5)}};
        return response(envelope());
    },DatabaseWorkMode::ReadOnly);
    if(!read.ok())return read;
    const bool exists=!credential.isEmpty();
    const auto salt=exists?credential["salt"].toByteArray():dummySalt_;
    const auto hash=exists?credential["hash"].toByteArray():dummyHash_;
    const int iterations=exists?credential["iterations"].toInt():options_.iterations;
    if(iterations<600000 || iterations>5000000 || salt.size()<16 || salt.size()>64 || hash.size()!=32 || (exists && credential["algorithm"].toString()!="PBKDF2-HMAC-SHA256"))
        return unpack(envelope(Code::UNAVAILABLE,v1::BUSINESS_CODE_STORAGE_FAILURE,"Credential parameters unavailable"));
    const auto derived=passwordDigest(QByteArray::fromStdString(request.password()),salt,iterations);
    const bool correct=constantTimeEqual(derived,hash) && exists;
    const auto token=secureRandom(32).toBase64(QByteArray::Base64UrlEncoding|QByteArray::OmitTrailingEquals);
    const auto tokenHash=sha256(token);const auto expiry=now_()+options_.sessionTtlMs;
    auto result=work([this,correct,credential,tokenHash,expiry,deadlineMs](QSqlDatabase& db) {
        if(deadlineMs>0 && deadlineMs<=now_())return response(envelope(Code::DEADLINE_EXCEEDED,v1::BUSINESS_CODE_INVALID_ARGUMENT,"Request deadline elapsed"));
        if(!correct) {audit(db,{},{},"AUTH_LOGIN_FAILURE",v1::BUSINESS_CODE_PERMISSION_DENIED);return response(invalidCredentials());}
        auto q=sql(db,"SELECT "+userColumns+" FROM users WHERE user_id=? AND enabled=1 AND auth_version=? AND password_hash=?",
                   {credential["user_id"],credential["auth_version"],credential["hash"]});
        if(!q.next()){audit(db,{},{},"AUTH_LOGIN_FAILURE",v1::BUSINESS_CODE_PERMISSION_DENIED);return response(invalidCredentials());}
        const auto row=userRow(q);const auto time=now_();if(expiry<=time)return response(invalidCredentials());
        sql(db,"INSERT INTO sessions(session_id,token_hash,user_id,auth_version,created_at_ms,expires_at_ms) VALUES(?,?,?,?,?,?)",
            {QUuid::createUuid().toString(QUuid::WithoutBraces),tokenHash,row["user_id"],row["auth_version"],time,expiry});
        audit(db,row["user_id"].toString(),{},"AUTH_LOGIN_SUCCESS",v1::BUSINESS_CODE_OK);
        return response(envelope(Code::OK,v1::BUSINESS_CODE_OK,{},bytes(userInfo(row))));
    });
    if(result.ok()) {
        v1::LoginResponse reply;reply.set_session_token(token.toStdString());reply.set_expires_at_utc_ms(expiry);
        if(!reply.mutable_user()->ParseFromArray(result.payload.constData(),int(result.payload.size())))return unpack(envelope(Code::INTERNAL,v1::BUSINESS_CODE_STORAGE_FAILURE,"Response unavailable"));
        result.payload=bytes(reply);succeeded=true;
    }
    return result;
}
AuthResult AuthManager::logout(const RpcIdentity& identity) {
    return work([this,identity](QSqlDatabase& db) {
        const auto checked=checkedUser(db,identity,"/palletizing.v1.AuthService/Logout");if(checked["code"].toInt()!=0)return response(checked);
        sql(db,"UPDATE sessions SET revoked=1 WHERE token_hash=?",{identity.tokenHash});
        audit(db,checked["user"].toMap()["user_id"].toString(),{},"AUTH_LOGOUT",v1::BUSINESS_CODE_OK);return response(envelope());
    });
}
AuthResult AuthManager::listUsers(const RpcIdentity& identity,const v1::ListUsersRequest& request) {
    return work([this,identity,request](QSqlDatabase& db) {
        const auto checked=checkedUser(db,identity,"/palletizing.v1.UserService/ListUsers");if(checked["code"].toInt()!=0)return response(checked);
        const auto actor=checked["user"].toMap()["user_id"].toString();const auto size=request.page().page_size()==0?50:request.page().page_size();
        if(size>200 || request.page().page_token().size()>2048)return response(invalid());
        QString after=QStringLiteral(""); qint64 high=0;
        if(request.page().page_token().empty()) {auto q=sql(db,"SELECT coalesce(max(rowid),0) FROM users");if(!q.next())throw StorageError{};high=q.value(0).toLongLong();}
        else {
            const auto token=QByteArray::fromStdString(request.page().page_token());const auto parts=token.split('.');if(parts.size()!=2 || parts[1].size()!=64 || QByteArray::fromHex(parts[1]).toHex()!=parts[1])return response(invalid());
            const auto decoded=QByteArray::fromBase64(parts[0],QByteArray::Base64UrlEncoding|QByteArray::AbortOnBase64DecodingErrors);
            if(decoded.toBase64(QByteArray::Base64UrlEncoding|QByteArray::OmitTrailingEquals)!=parts[0])return response(invalid());
            const auto object=QJsonDocument::fromJson(decoded).object();const auto key=keys_.key(object["key"].toString());
            bool ok=false;high=object["high"].toString().toLongLong(&ok);after=object["after"].toString();
            if(!ok || object.size()!=6 || high<0 || after.size()>64 || object["scope"].toString()!="users:v1" || object["actor"].toString()!=actor || object["size"].toInt()!=int(size) || key.isEmpty() ||
               !constantTimeEqual(QByteArray::fromHex(parts[1]),hmac256(key,decoded)))return response(invalid());
        }
        auto q=sql(db,"SELECT "+userColumns+" FROM users WHERE rowid<=? AND user_id>? ORDER BY user_id LIMIT ?",{high,after,int(size)+1});
        v1::ListUsersResponse result;QString last;
        while(q.next()) {
            if(result.users_size()==int(size)) {
                const QJsonObject cursor{{"scope","users:v1"},{"actor",actor},{"size",int(size)},{"high",QString::number(high)},{"after",last},{"key",keys_.activeId()}};
                const auto data=QJsonDocument(cursor).toJson(QJsonDocument::Compact);
                result.mutable_page()->set_next_page_token((data.toBase64(QByteArray::Base64UrlEncoding|QByteArray::OmitTrailingEquals)+'.'+hmac256(keys_.key(keys_.activeId()),data).toHex()).toStdString());break;
            }
            auto row=userRow(q);last=row["user_id"].toString();*result.add_users()=userInfo(row);
        }
        return response(envelope(Code::OK,v1::BUSINESS_CODE_OK,{},bytes(result)));
    });
}
AuthResult AuthManager::createUser(const RpcIdentity& identity,const v1::CreateUserRequest& request) {
    const auto allowed=authorize(identity,kCreate);if(!allowed.ok())return allowed;
    if(!contextValid(request.context(),false)||!validUsername(request.username())||!validDisplayName(request.display_name())||!validPassword(request.initial_password())||roleName(request.role()).isEmpty())return unpack(invalid());
    auto data=canonical(request);const auto fingerprints=keys_.fingerprints(data);OPENSSL_cleanse(data.data(),std::size_t(data.size()));data.clear();
    const auto salt=secureRandom(16),hash=passwordDigest(QByteArray::fromStdString(request.initial_password()),salt,options_.iterations);
    return work([this,identity,request,fingerprints,salt,hash](QSqlDatabase& db) {
        const auto checked=checkedUser(db,identity,kCreate);if(checked["code"].toInt()!=0)return response(checked);
        const auto actor=checked["user"].toMap()["user_id"].toString();const auto cached=replay(db,actor,request.context().request_id(),kCreate,fingerprints);if(cached.found)return response(cached.body);
        const auto id=QUuid::createUuid().toString(QUuid::WithoutBraces);QVariantMap result;QJsonObject auditFields;
        auto existing=sql(db,"SELECT user_id FROM users WHERE username=? COLLATE NOCASE",{QString::fromStdString(request.username())});
        if(existing.next())result=envelope(Code::ALREADY_EXISTS,v1::BUSINESS_CODE_INVALID_ARGUMENT,"Username unavailable");
        else {
            sql(db,"INSERT INTO users(user_id,username,display_name,password_hash,salt,kdf_algorithm,kdf_iterations,role,created_at_ms) VALUES(?,?,?,?,?,'PBKDF2-HMAC-SHA256',?,?,?)",
                {id,QString::fromStdString(request.username()),QString::fromStdString(request.display_name()),hash,salt,options_.iterations,roleName(request.role()),now_()});
            auto q=sql(db,"SELECT "+userColumns+" FROM users WHERE user_id=?",{id});if(!q.next())throw StorageError{};
            v1::CreateUserResponse reply;*reply.mutable_user()=userInfo(userRow(q));mutation(reply.mutable_result(),id,1,now_(),request.context().request_id());
            result=envelope(Code::OK,v1::BUSINESS_CODE_OK,{},bytes(reply),id,1);
            auditFields["after"]=securitySummary(reply.user());
        }
        auditFields["target_user_id"]=result["entity"].toString();
        audit(db,actor,QString::fromStdString(request.context().request_id()),"USER_CREATE",static_cast<v1::BusinessCode>(result["business"].toInt()),auditFields);
        storeResult(db,actor,request.context().request_id(),kCreate,keys_,fingerprints,result,now_());return response(result);
    });
}
AuthResult AuthManager::updateUser(const RpcIdentity& identity,const v1::UpdateUserRequest& request) {
    const auto allowed=authorize(identity,kUpdate);if(!allowed.ok())return allowed;
    if(!contextValid(request.context(),true)||request.user_id().empty()||request.user_id().size()>64 ||
       (request.has_role()&&roleName(request.role()).isEmpty())||(request.has_new_password()&&!validPassword(request.new_password())) ||
       (request.has_display_name()&&!validDisplayName(request.display_name())) ||
       (!request.has_role()&&!request.has_enabled()&&!request.has_new_password()&&!request.has_display_name()))return unpack(invalid());
    auto data=canonical(request);const auto fingerprints=keys_.fingerprints(data);OPENSSL_cleanse(data.data(),std::size_t(data.size()));data.clear();
    QByteArray salt,hash;if(request.has_new_password()){salt=secureRandom(16);hash=passwordDigest(QByteArray::fromStdString(request.new_password()),salt,options_.iterations);}
    return work([this,identity,request,fingerprints,salt,hash](QSqlDatabase& db) {
        const auto checked=checkedUser(db,identity,kUpdate);if(checked["code"].toInt()!=0)return response(checked);
        const auto actor=checked["user"].toMap()["user_id"].toString();const auto cached=replay(db,actor,request.context().request_id(),kUpdate,fingerprints);if(cached.found)return response(cached.body);
        const auto id=QString::fromStdString(request.user_id());auto q=sql(db,"SELECT "+userColumns+" FROM users WHERE user_id=?",{id});QVariantMap result;QJsonObject auditFields{{"target_user_id",id},{"password_changed",false}};
        if(!q.next())result=envelope(Code::NOT_FOUND,v1::BUSINESS_CODE_NOT_FOUND,"User not found");
        else {
            auto row=userRow(q);auditFields["before"]=securitySummary(userInfo(row));const auto version=row["version"].toLongLong();const auto authVersion=row["auth_version"].toLongLong();
            const auto role=request.has_role()?roleName(request.role()):row["role"].toString();const bool enabled=request.has_enabled()?request.enabled():row["enabled"].toBool();
            const bool authChanged=request.has_new_password() || role!=row["role"].toString() || enabled!=row["enabled"].toBool();
            bool lastAdmin=false;
            if(row["role"].toString()=="ADMIN" && row["enabled"].toBool() && (!enabled || role!="ADMIN")) {
                auto admins=sql(db,"SELECT count(*) FROM users WHERE role='ADMIN' AND enabled=1");if(!admins.next())throw StorageError{};lastAdmin=admins.value(0).toInt()<=1;
            }
            if(quint64(version)!=request.context().expected_version())result=envelope(Code::ABORTED,v1::BUSINESS_CODE_VERSION_CONFLICT,"User version conflict",{},id,quint64(version));
            else if(lastAdmin || version==std::numeric_limits<qint64>::max() || (authChanged && authVersion==std::numeric_limits<qint64>::max()))
                result=envelope(Code::FAILED_PRECONDITION,v1::BUSINESS_CODE_INVALID_STATE,"Cannot remove last enabled administrator or advance version",{},id,quint64(version));
            else {
                sql(db,"UPDATE users SET role=?,enabled=?,display_name=?,auth_version=auth_version+?,version=version+1 WHERE user_id=?",
                    {role,int(enabled),request.has_display_name()?QString::fromStdString(request.display_name()):row["display_name"],int(authChanged),id});
                if(request.has_new_password())sql(db,"UPDATE users SET password_hash=?,salt=?,kdf_iterations=? WHERE user_id=?",{hash,salt,options_.iterations,id});
                if(authChanged)sql(db,"UPDATE sessions SET revoked=1 WHERE user_id=?",{id});
                auto updated=sql(db,"SELECT "+userColumns+" FROM users WHERE user_id=?",{id});if(!updated.next())throw StorageError{};
                v1::UpdateUserResponse reply;*reply.mutable_user()=userInfo(userRow(updated));mutation(reply.mutable_result(),id,quint64(version+1),now_(),request.context().request_id());
                result=envelope(Code::OK,v1::BUSINESS_CODE_OK,{},bytes(reply),id,quint64(version+1));
                auditFields["after"]=securitySummary(reply.user());auditFields["password_changed"]=request.has_new_password();auditFields["display_name_changed"]=request.has_display_name()&&QString::fromStdString(request.display_name())!=row["display_name"].toString();
            }
        }
        audit(db,actor,QString::fromStdString(request.context().request_id()),"USER_UPDATE",static_cast<v1::BusinessCode>(result["business"].toInt()),auditFields);
        storeResult(db,actor,request.context().request_id(),kUpdate,keys_,fingerprints,result,now_());return response(result);
    });
}
}
