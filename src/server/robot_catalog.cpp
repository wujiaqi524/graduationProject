#include "server/robot_catalog.h"
#include "server/sql_helpers.h"
#include "common/version.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QStringList>
#include <algorithm>
#include <limits>
namespace palletizing {
namespace {
using Code=grpc::StatusCode;
const QString columns="robot_id,name,group_name,mode,axis_config_json,simulated,version";
constexpr auto updateMethod="/palletizing.v1.RobotService/UpdateRobotMetadata";
AuthResult failed(Code code,v1::BusinessCode business,const char* message,const QString& id={},quint64 version=0) {return {code,business,message,{},id.toStdString(),version};}
AuthResult success(const google::protobuf::MessageLite& message) {return {Code::OK,v1::BUSINESS_CODE_OK,{},QByteArray::fromStdString(message.SerializeAsString()),{},0};}
v1::RobotMode mode(const QString& value) {
    if(value=="AUTO")return v1::ROBOT_MODE_AUTO;
    if(value=="MANUAL")return v1::ROBOT_MODE_MANUAL;
    if(value=="MAINTENANCE")return v1::ROBOT_MODE_MAINTENANCE;
    throw DatabaseFailure{};
}
v1::RobotInfo info(QSqlQuery& query) {
    v1::RobotInfo robot;robot.set_robot_id(query.value(0).toString().toStdString());robot.set_name(query.value(1).toString().toStdString());robot.set_group(query.value(2).toString().toStdString());
    robot.set_mode(mode(query.value(3).toString()));
    const auto document=QJsonDocument::fromJson(query.value(4).toString().toUtf8());if(!document.isArray()||document.array().isEmpty()||document.array().size()>12)throw DatabaseFailure{};
    robot.set_axis_count(unsigned(document.array().size()));robot.set_simulated(query.value(5).toBool());robot.set_version(query.value(6).toULongLong());return robot;
}
void integer(QByteArray& out,quint64 value) {for(int n=7;n>=0;--n)out.append(char((value>>(n*8))&255));}
void frame(QByteArray& out,const QString& value) {const auto data=value.toUtf8();integer(out,quint64(data.size()));out.append(data);}
QJsonObject metadata(const v1::RobotInfo& robot) {
    return {{"name",QString::fromStdString(robot.name())},{"group",QString::fromStdString(robot.group())},{"version",QString::number(robot.version())}};
}
RuntimeResult storageFailure() {return RuntimeResult::failure(RuntimeCode::StorageFailure,"Robot registry storage unavailable");}
}
RobotCatalog::RobotCatalog(DatabaseExecutor& db,AuthManager& auth,RobotConfiguration configuration):database_(db),auth_(auth),configuration_(std::move(configuration)) {}
QString RobotCatalog::filter() const {QStringList placeholders;for(int n=0;n<configuration_.size();++n)placeholders.push_back("?");return "robot_id IN ("+placeholders.join(',')+")";}
QVariantList RobotCatalog::ids() const {QVariantList values;for(const auto& robot:configuration_)values.push_back(robot.id);return values;}
RuntimeResult RobotCatalog::initialize() {
    return database_.submit([this](QSqlDatabase& db) {
        try {
            if(configuration_.size()<2||configuration_.size()>32)return RuntimeResult::failure(RuntimeCode::InvalidConfiguration,"Invalid robot roster size");
            auto active=checkedQuery(db,"SELECT task_id FROM tasks WHERE status IN ('RUNNING','PAUSED') AND NOT ("+filter()+") LIMIT 1",ids());
            if(active.next())return RuntimeResult::failure(RuntimeCode::InvalidConfiguration,"Cannot remove a robot with an active task");
            for(const auto& robot:configuration_) {
                auto existing=checkedQuery(db,"SELECT mode,axis_config_json,simulated FROM robots WHERE robot_id=?",{robot.id});
                if(existing.next()) {
                    if(existing.value(0).toString()!=robot.mode||existing.value(1).toString()!=encodedAxes(robot)||existing.value(2).toInt()!=1)
                        return RuntimeResult::failure(RuntimeCode::InvalidConfiguration,"Robot hardware configuration differs from persisted registry");
                } else {
                    checkedQuery(db,"INSERT INTO robots(robot_id,name,group_name,mode,axis_config_json,simulated,version) VALUES(?,?,?,?,?,1,1)",
                        {robot.id,robot.name,robot.group.isNull()?QStringLiteral(""):robot.group,robot.mode,encodedAxes(robot)});
                }
            }
            return RuntimeResult::success(int(configuration_.size()));
        }catch(const DatabaseFailure&){return storageFailure();}
    }).get();
}
AuthResult RobotCatalog::capabilities(const v1::GetCapabilitiesRequest& request) {
    if(!request.robot_id().empty()&&!validRobotId(QString::fromStdString(request.robot_id())))return failed(Code::INVALID_ARGUMENT,v1::BUSINESS_CODE_INVALID_ARGUMENT,"Invalid expected robot identity");
    if(request.protocol_major()!=0&&request.protocol_major()!=kProtocolMajor)return failed(Code::FAILED_PRECONDITION,v1::BUSINESS_CODE_INVALID_ARGUMENT,"Unsupported protocol major");
    const auto result=database_.submit([this,request](QSqlDatabase& db) {
        try {
            v1::GetCapabilitiesResponse response;response.set_server_version(kServerVersion);response.set_protocol_major(kProtocolMajor);
            auto values=ids();QString condition=filter();
            if(!request.robot_id().empty()){condition+=" AND robot_id=?";values.push_back(QString::fromStdString(request.robot_id()));}
            auto query=checkedQuery(db,"SELECT "+columns+" FROM robots WHERE "+condition+" ORDER BY robot_id",values);
            while(query.next()) {
                const auto robot=info(query);auto* capability=response.add_robots();capability->set_robot_id(robot.robot_id());capability->set_name(robot.name());capability->set_group(robot.group());
                capability->set_axis_count(robot.axis_count());capability->set_simulated(robot.simulated());capability->set_mode(robot.mode());capability->set_metadata_version(robot.version());
                const auto axes=QJsonDocument::fromJson(query.value(4).toString().toUtf8()).array();
                for(const auto& value:axes) {
                    const auto axis=value.toObject();auto* output=capability->add_axes();output->set_axis_id(axis["axis_id"].toString().toStdString());
                    if(axis["kind"]=="ROTARY_DEG")output->set_kind(v1::AXIS_KIND_ROTARY_DEG);
                    else if(axis["kind"]=="LINEAR_MM")output->set_kind(v1::AXIS_KIND_LINEAR_MM);
                    else throw DatabaseFailure{};
                }
            }
            for(const auto* feature:{"get_capabilities","simulated_identity","auth_sessions","user_management","robot_registry","robot_list","robot_metadata","recipe_versions","history_audit","history_events","history_production","task_creation","task_queries","task_commands","task_command_results","robot_snapshot","simulation_motion_preview","simulation_production","task_terminal_summaries","run_checkpoints"})response.add_features(feature);
            return RuntimeResult::success(QByteArray::fromStdString(response.SerializeAsString()));
        }catch(const DatabaseFailure&){return storageFailure();}
    },DatabaseWorkMode::ReadOnly).get();
    if(!result.ok())return failed(result.code==RuntimeCode::QueueFull?Code::RESOURCE_EXHAUSTED:Code::UNAVAILABLE,v1::BUSINESS_CODE_STORAGE_FAILURE,"Robot registry storage unavailable");
    v1::GetCapabilitiesResponse response;
    const auto data=result.value.toByteArray();if(!response.ParseFromArray(data.constData(),int(data.size())))return failed(Code::INTERNAL,v1::BUSINESS_CODE_STORAGE_FAILURE,"Robot response unavailable");
    if(response.robots().empty())return failed(Code::NOT_FOUND,v1::BUSINESS_CODE_NOT_FOUND,"Expected robot identity is not registered at this endpoint");
    return success(response);
}
AuthResult RobotCatalog::list(const RpcIdentity& identity,const v1::ListRobotsRequest& request) {
    return auth_.queryAuthorized(identity,"/palletizing.v1.RobotService/ListRobots",[this,request](QSqlDatabase& db,const v1::UserInfo& principal,qint64) {
        const auto group=QString::fromStdString(request.group());const auto size=request.page().page_size()==0?50:request.page().page_size();
        if(size>200||!validRobotText(group,true))return failed(Code::INVALID_ARGUMENT,v1::BUSINESS_CODE_INVALID_ARGUMENT,"Invalid robot list filters");
        auto all=checkedQuery(db,"SELECT "+columns+" FROM robots WHERE "+filter()+" ORDER BY robot_id",ids());QByteArray roster;
        while(all.next()){for(int i:{0,1,2,3,4})frame(roster,all.value(i).toString());integer(roster,all.value(6).toULongLong());}
        const auto revision=QString::fromLatin1(sha256(roster).toHex());QString after=QStringLiteral("");
        if(!request.page().page_token().empty()) {
            QJsonObject cursor;
            if(!auth_.decodeCursor(request.page().page_token(),&cursor)||cursor.size()!=7||cursor["scope"]!="robots:v1"||cursor["actor"].toString()!=QString::fromStdString(principal.user_id())||
               cursor["size"].toInt()!=int(size)||cursor["group"].toString()!=group||!cursor["after"].isString()||!validRobotId(cursor["after"].toString()))
                return failed(Code::INVALID_ARGUMENT,v1::BUSINESS_CODE_INVALID_ARGUMENT,"Invalid robot list cursor");
            if(cursor["revision"].toString()!=revision)return failed(Code::FAILED_PRECONDITION,v1::BUSINESS_CODE_RESYNC_REQUIRED,"Robot registry changed; restart pagination");
            after=cursor["after"].toString();
        }
        auto values=ids();values.push_back(after);QString condition=filter()+" AND robot_id>?";
        if(!request.group().empty()){condition+=" AND group_name=?";values.push_back(group);}
        values.push_back(int(size)+1);auto query=checkedQuery(db,"SELECT "+columns+" FROM robots WHERE "+condition+" ORDER BY robot_id LIMIT ?",values);
        v1::ListRobotsResponse response;QString last;
        while(query.next()) {
            if(response.robots_size()==int(size)) {
                response.mutable_page()->set_next_page_token(auth_.signCursor({{"scope","robots:v1"},{"actor",QString::fromStdString(principal.user_id())},{"size",int(size)},{"group",group},{"after",last},{"revision",revision}}));break;
            }
            const auto robot=info(query);last=QString::fromStdString(robot.robot_id());*response.add_robots()=robot;
        }
        return success(response);
    });
}
AuthResult RobotCatalog::update(const RpcIdentity& identity,const v1::UpdateRobotMetadataRequest& request) {
    const auto id=QString::fromStdString(request.robot_id()),name=QString::fromStdString(request.name()),group=request.group().empty()?QStringLiteral(""):QString::fromStdString(request.group());
    const bool valid=validRobotId(id)&&validRobotText(name)&&validRobotText(group,true);
    QByteArray canonical;
    if(valid){frame(canonical,"palletizing.robot-metadata.v1");frame(canonical,QString::fromLatin1(updateMethod));frame(canonical,id);frame(canonical,name);frame(canonical,group);integer(canonical,request.context().has_expected_version());integer(canonical,request.context().expected_version());}
    return auth_.mutatePublic(identity,updateMethod,request.context(),canonical,[this,request,id,name,group](QSqlDatabase& db,const v1::UserInfo&,qint64 time) {
        auto values=ids();values.push_back(id);auto query=checkedQuery(db,"SELECT "+columns+" FROM robots WHERE "+filter()+" AND robot_id=?",values);
        if(!query.next())return PublicMutation{failed(Code::NOT_FOUND,v1::BUSINESS_CODE_NOT_FOUND,"Robot not registered at this endpoint",id),{{"requested_robot_id",id}},QString{}};
        const auto before=info(query);const auto version=before.version();
        if(version!=request.context().expected_version())return PublicMutation{failed(Code::ABORTED,v1::BUSINESS_CODE_VERSION_CONFLICT,"Robot metadata version conflict",id,version),{{"before",metadata(before)}},id};
        if(version>=quint64(std::numeric_limits<qint64>::max()))return PublicMutation{failed(Code::FAILED_PRECONDITION,v1::BUSINESS_CODE_INVALID_STATE,"Robot metadata version exhausted",id,version),{{"before",metadata(before)}},id};
        checkedQuery(db,"UPDATE robots SET name=?,group_name=?,version=version+1 WHERE robot_id=?",{name,group,id});
        auto updated=checkedQuery(db,"SELECT "+columns+" FROM robots WHERE robot_id=?",{id});if(!updated.next())throw DatabaseFailure{};
        const auto after=info(updated);v1::UpdateRobotMetadataResponse response;*response.mutable_robot()=after;
        auto* result=response.mutable_result();result->set_entity_id(request.robot_id());result->set_latest_version(after.version());result->set_server_time_utc_ms(time);result->set_request_id(request.context().request_id());result->set_code(v1::BUSINESS_CODE_OK);
        auto reply=success(response);reply.entity=request.robot_id();reply.version=after.version();return PublicMutation{reply,{{"before",metadata(before)},{"after",metadata(after)}},id};
    },valid);
}
}
