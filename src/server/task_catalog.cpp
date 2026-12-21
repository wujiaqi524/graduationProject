#include "server/task_catalog.h"
#include "server/recipe_catalog.h"
#include "server/history_query.h"
#include "server/sql_helpers.h"
#include "domain/models.h"
#include <google/protobuf/util/json_util.h>
#include <QJsonDocument>
#include <QSqlError>
#include <QUuid>
#include <algorithm>
#include <limits>
namespace palletizing {
namespace {
using Code=grpc::StatusCode;
constexpr auto createMethod="/palletizing.v1.TaskService/CreateTask";
const QString columns="t.task_id,t.robot_id,t.recipe_id,t.recipe_version,substr(CAST(t.recipe_snapshot_json AS BLOB),1,8193),t.boxes_per_layer,t.status,t.version,t.created_by,t.created_at_ms,t.started_at_ms,t.ended_at_ms,substr(CAST(t.reason AS BLOB),1,1025),t.source_task_id,l.enabled,l.target_layers,l.completed_boxes,l.boxes_per_layer,r.enabled,r.target_layers,r.completed_boxes,r.boxes_per_layer,coalesce((SELECT sum(duration_ms) FROM task_run_segments s WHERE s.task_id=t.task_id),0)";
const QString joined=" FROM tasks t LEFT JOIN task_pallets l ON l.task_id=t.task_id AND l.side='LEFT' LEFT JOIN task_pallets r ON r.task_id=t.task_id AND r.side='RIGHT' ";
AuthResult failure(Code code,v1::BusinessCode business,const char* message){return {code,business,message,{},{},0};}
AuthResult invalid(){return failure(Code::INVALID_ARGUMENT,v1::BUSINESS_CODE_INVALID_ARGUMENT,"Invalid task request");}
AuthResult result(const google::protobuf::MessageLite& value){return {Code::OK,v1::BUSINESS_CODE_OK,{},QByteArray::fromStdString(value.SerializeAsString()),{},0};}
void integer(QByteArray& out,quint64 value){for(int i=7;i>=0;--i)out.append(char((value>>(8*i))&255));}
void frame(QByteArray& out,const std::string& value){integer(out,value.size());out.append(value.data(),qsizetype(value.size()));}
QString statusName(int status){static const QStringList names{"","QUEUED","RUNNING","PAUSED","COMPLETED","CANCELED","FAILED"};return status>=1&&status<names.size()?names[status]:QString{};}
v1::TaskStatus statusValue(const QString& value){for(int i=1;i<=6;++i)if(statusName(i)==value)return static_cast<v1::TaskStatus>(i);throw DatabaseFailure{};}
bool targetShape(const v1::PalletTarget& target){return target.enabled()?target.target_layers()>=1&&target.target_layers()<=10000:target.target_layers()==0;}
bool validTargets(const v1::RecipeParameters& p,const v1::PalletTarget& l,const v1::PalletTarget& r){
    return validRecipeParameters(p)&&targetShape(l)&&targetShape(r)&&(l.enabled()||r.enabled())&&
        (!l.enabled()||quint64(l.target_layers())*quint64(p.box_height_mm())<=quint64(p.max_height_mm()))&&
        (!r.enabled()||quint64(r.target_layers())*quint64(p.box_height_mm())<=quint64(p.max_height_mm()));
}
QString revision(QSqlDatabase& db){auto q=checkedQuery(db,"SELECT value FROM bootstrap_settings WHERE key='tasks_revision'");if(!q.next())throw DatabaseFailure{};bool ok=false;const auto n=q.value(0).toString().toLongLong(&ok);if(!ok||n<0||QString::number(n)!=q.value(0).toString())throw DatabaseFailure{};return QString::number(n);}
void pallet(QSqlQuery& q,int offset,quint32 bpl,v1::PalletProgress* out){
    for(int i=offset;i<offset+4;++i)if(q.value(i).isNull())throw DatabaseFailure{};
    if(q.value(offset+3).toUInt()!=bpl||q.value(offset+2).toLongLong()<0)throw DatabaseFailure{};
    const domain::PalletTarget target{q.value(offset).toBool(),q.value(offset+1).toUInt()};const auto p=domain::calculatePalletProgress(target,bpl,q.value(offset+2).toULongLong());if(!p)throw DatabaseFailure{};
    out->mutable_target()->set_enabled(target.enabled);out->mutable_target()->set_target_layers(target.targetLayers);out->set_target_boxes(p->targetBoxes);out->set_completed_boxes(p->completedBoxes);out->set_completed_layers(p->completedLayers);out->set_current_layer(p->currentLayer);out->set_boxes_in_current_layer(p->boxesInCurrentLayer);out->set_complete(p->complete);
}
v1::TaskSnapshot row(QSqlQuery& q,qint64 now){
    v1::TaskSnapshot value;v1::RecipeVersion recipe;const auto json=q.value(4).toByteArray();
    if(json.size()>8192||!decodeRecipeSnapshot(QString::fromUtf8(json),&recipe)||recipe.recipe_id()!=q.value(2).toString().toStdString()||recipe.version()!=q.value(3).toULongLong()||recipe.parameters().boxes_per_layer()!=q.value(5).toUInt())throw DatabaseFailure{};
    value.set_task_id(q.value(0).toString().toStdString());value.set_robot_id(q.value(1).toString().toStdString());*value.mutable_recipe_snapshot()=recipe;value.set_status(statusValue(q.value(6).toString()));
    if(!validHistoryId(value.task_id(),false)||!validHistoryId(value.robot_id(),false)||q.value(7).toLongLong()<1||q.value(9).toLongLong()<0||q.value(22).toLongLong()<0)throw DatabaseFailure{};
    value.set_version(q.value(7).toULongLong());value.set_created_by(q.value(8).toString().toStdString());value.set_created_at_utc_ms(q.value(9).toLongLong());value.set_effective_run_ms(q.value(22).toULongLong());
    if(!validHistoryId(value.created_by(),false))throw DatabaseFailure{};
    if(!q.value(10).isNull()){if(q.value(10).toLongLong()<value.created_at_utc_ms())throw DatabaseFailure{};value.set_started_at_utc_ms(q.value(10).toLongLong());}
    if(!q.value(11).isNull()){if(q.value(11).toLongLong()<(value.has_started_at_utc_ms()?value.started_at_utc_ms():value.created_at_utc_ms()))throw DatabaseFailure{};value.set_ended_at_utc_ms(q.value(11).toLongLong());}
    const auto reason=q.value(12).toByteArray();if(reason.size()>1024)throw DatabaseFailure{};value.set_reason(reason.toStdString());value.set_source_task_id(q.value(13).toString().toStdString());if(!validHistoryId(value.source_task_id()))throw DatabaseFailure{};
    if(value.has_started_at_utc_ms())value.set_natural_elapsed_ms(quint64(std::max<qint64>(0,(value.has_ended_at_utc_ms()?value.ended_at_utc_ms():now)-value.started_at_utc_ms())));
    pallet(q,14,recipe.parameters().boxes_per_layer(),value.mutable_left());pallet(q,18,recipe.parameters().boxes_per_layer(),value.mutable_right());if(!validTargets(recipe.parameters(),value.left().target(),value.right().target()))throw DatabaseFailure{};
    return value;
}
AuthResult read(QSqlDatabase& db,const std::string& id,const std::string& expected,qint64 now){
    auto q=checkedQuery(db,"SELECT "+columns+joined+"WHERE t.task_id=?",{QString::fromStdString(id)});
    if(!q.next()){if(q.lastError().isValid())throw DatabaseFailure{};return failure(Code::NOT_FOUND,v1::BUSINESS_CODE_NOT_FOUND,"Task not found");}
    if(!expected.empty()&&expected!=q.value(1).toString().toStdString())return invalid();
    return result(row(q,now));
}
QJsonObject taskJson(const v1::TaskSnapshot& task){std::string text;google::protobuf::util::JsonPrintOptions options;options.preserve_proto_field_names=true;if(!google::protobuf::util::MessageToJsonString(task,&text,options).ok())throw DatabaseFailure{};const auto json=QJsonDocument::fromJson(QByteArray::fromStdString(text));if(!json.isObject()||text.size()>16384)throw DatabaseFailure{};return json.object();}
}
TaskCatalog::TaskCatalog(AuthManager& auth,const RobotConfiguration& robots):auth_(auth){for(const auto& robot:robots)activeRobots_.append(robot.id);}
AuthResult TaskCatalog::create(const RpcIdentity& identity,const v1::CreateTaskRequest& request){
    const bool valid=validHistoryId(request.robot_id(),false)&&validHistoryId(request.recipe_id(),false)&&validHistoryId(request.source_task_id())&&request.recipe_version()>0&&request.recipe_version()<=quint64(std::numeric_limits<qint64>::max())&&targetShape(request.left())&&targetShape(request.right())&&(request.left().enabled()||request.right().enabled());
    QByteArray canonical;if(valid){frame(canonical,"palletizing.task-create.v1");frame(canonical,createMethod);frame(canonical,request.robot_id());frame(canonical,request.recipe_id());integer(canonical,request.recipe_version());for(const auto* side:{&request.left(),&request.right()}){integer(canonical,side->enabled());integer(canonical,side->target_layers());}frame(canonical,request.source_task_id());}
    return auth_.mutatePublic(identity,createMethod,request.context(),canonical,[this,request](QSqlDatabase& db,const v1::UserInfo& actor,qint64 now){
        revision(db);const auto robot=QString::fromStdString(request.robot_id());auto known=checkedQuery(db,"SELECT 1 FROM robots WHERE robot_id=?",{robot});const auto target=known.next()?robot:QString{};
        const auto reject=[&](AuthResult value){return PublicMutation{value,{{"requested_robot_id",robot},{"recipe_id",QString::fromStdString(request.recipe_id())}},target,{}};};
        if(target.isEmpty()||!activeRobots_.contains(robot))return reject(failure(Code::NOT_FOUND,v1::BUSINESS_CODE_NOT_FOUND,"Active robot not found"));
        const auto snap=RecipeCatalog::snapshotForTask(db,request.recipe_id(),request.recipe_version());if(!snap.ok())return reject(snap);
        v1::RecipeVersion recipe;if(!recipe.ParseFromArray(snap.payload.constData(),int(snap.payload.size())))throw DatabaseFailure{};
        if(!validTargets(recipe.parameters(),request.left(),request.right()))return reject(invalid());
        if(!request.source_task_id().empty()){
            auto source=checkedQuery(db,"SELECT robot_id,status FROM tasks WHERE task_id=?",{QString::fromStdString(request.source_task_id())});
            if(!source.next())return reject(failure(Code::NOT_FOUND,v1::BUSINESS_CODE_NOT_FOUND,"Source task not found"));
            if(source.value(0).toString()!=robot)return reject(invalid());
            if(source.value(1).toString()!="COMPLETED"&&source.value(1).toString()!="CANCELED"&&source.value(1).toString()!="FAILED")return reject(failure(Code::FAILED_PRECONDITION,v1::BUSINESS_CODE_INVALID_STATE,"Source task must be terminal"));
        }
        const auto id=QUuid::createUuid().toString(QUuid::WithoutBraces);const auto snapshot=encodeRecipeSnapshot(recipe);
        checkedQuery(db,"INSERT INTO tasks(task_id,robot_id,recipe_id,recipe_version,recipe_snapshot_json,boxes_per_layer,status,created_by,source_task_id,created_at_ms) VALUES(?,?,?,?,?,?,'QUEUED',?,?,?)",{id,robot,QString::fromStdString(recipe.recipe_id()),qint64(recipe.version()),snapshot,int(recipe.parameters().boxes_per_layer()),QString::fromStdString(actor.user_id()),request.source_task_id().empty()?QVariant{}:QVariant(QString::fromStdString(request.source_task_id())),now});
        int i=0;for(const auto* side:{&request.left(),&request.right()})checkedQuery(db,"INSERT INTO task_pallets(task_id,side,enabled,target_layers,boxes_per_layer) VALUES(?,?,?,?,?)",{id,i++==0?"LEFT":"RIGHT",int(side->enabled()),int(side->target_layers()),int(recipe.parameters().boxes_per_layer())});
        const auto stored=read(db,id.toStdString(),request.robot_id(),now);if(!stored.ok())throw DatabaseFailure{};v1::CreateTaskResponse reply;if(!reply.mutable_task()->ParseFromArray(stored.payload.constData(),int(stored.payload.size())))throw DatabaseFailure{};
        const auto after=taskJson(reply.task());const auto payload=QString::fromUtf8(QJsonDocument(after).toJson(QJsonDocument::Compact));
        checkedQuery(db,"INSERT INTO business_events(event_id,robot_id,task_id,kind,payload_json,occurred_at_ms) VALUES(?,?,?,'TASK_CREATED',?,?)",{QUuid::createUuid().toString(QUuid::WithoutBraces),robot,id,payload,now});
        auto* mutation=reply.mutable_result();mutation->set_entity_id(id.toStdString());mutation->set_latest_version(1);mutation->set_server_time_utc_ms(now);mutation->set_request_id(request.context().request_id());mutation->set_code(v1::BUSINESS_CODE_OK);
        auto value=result(reply);value.entity=id.toStdString();value.version=1;return PublicMutation{value,{{"after",after}},robot,id};
    },valid);
}
AuthResult TaskCatalog::get(const RpcIdentity& identity,const v1::GetTaskRequest& request){return auth_.queryAuthorized(identity,"/palletizing.v1.TaskService/GetTask",[request](QSqlDatabase& db,const v1::UserInfo&,qint64 now){if(!validHistoryId(request.task_id(),false)||!validHistoryId(request.expected_robot_id()))return invalid();return read(db,request.task_id(),request.expected_robot_id(),now);});}
AuthResult TaskCatalog::list(const RpcIdentity& identity,const v1::ListTasksRequest& request){
    return auth_.queryAuthorized(identity,"/palletizing.v1.TaskService/ListTasks",[this,request](QSqlDatabase& db,const v1::UserInfo& actor,qint64 now){
        if(!validHistoryFilter(request.filter())||request.filter().page().page_size()>200||request.statuses_size()>6)return invalid();
        QStringList statuses;for(const auto status:request.statuses()){const auto name=statusName(status);if(name.isEmpty())return invalid();if(!statuses.contains(name))statuses.append(name);}statuses.sort();
        const auto& filter=request.filter();const auto& page=filter.page();const int size=page.page_size()==0?50:int(page.page_size());const auto version=revision(db);const auto binding=historyFilterBinding(filter,statuses.join(','));QString after=QStringLiteral("");
        if(!filter.task_id().empty()&&!filter.robot_id().empty()){auto q=checkedQuery(db,"SELECT robot_id FROM tasks WHERE task_id=?",{QString::fromStdString(filter.task_id())});if(q.next()&&q.value(0).toString()!=QString::fromStdString(filter.robot_id()))return invalid();}
        if(!page.page_token().empty()){
            QJsonObject cursor;if(!auth_.decodeCursor(page.page_token(),&cursor)||cursor.size()!=7||cursor["scope"]!="tasks:id-asc:v1"||cursor["actor"].toString()!=QString::fromStdString(actor.user_id())||cursor["size"].toInt()!=size||cursor["binding"].toString()!=binding||!validHistoryId(cursor["after"].toString().toStdString(),false))return invalid();
            if(cursor["revision"].toString()!=version)return failure(Code::FAILED_PRECONDITION,v1::BUSINESS_CODE_RESYNC_REQUIRED,"Tasks changed; restart pagination");
            after=cursor["after"].toString();
        }
        QString condition="t.task_id>?";QVariantList values{after};if(!filter.robot_id().empty()){condition+=" AND t.robot_id=?";values.append(QString::fromStdString(filter.robot_id()));}if(!filter.task_id().empty()){condition+=" AND t.task_id=?";values.append(QString::fromStdString(filter.task_id()));}
        if(filter.time().has_from_utc_ms()){condition+=" AND t.created_at_ms>=?";values.append(qint64(filter.time().from_utc_ms()));}if(filter.time().has_to_utc_ms()){condition+=" AND t.created_at_ms<?";values.append(qint64(filter.time().to_utc_ms()));}
        if(!statuses.isEmpty()){QStringList placeholders;for(const auto& status:statuses){placeholders.append("?");values.append(status);}condition+=" AND t.status IN ("+placeholders.join(',')+")";}values.append(size+1);
        auto q=checkedQuery(db,"SELECT "+columns+joined+"WHERE "+condition+" ORDER BY t.task_id LIMIT ?",values);v1::ListTasksResponse reply;QString last;int budget=4096;bool more=false;
        while(q.next()){if(reply.tasks_size()==size){more=true;break;}const auto task=row(q,now);const auto bytes=int(task.ByteSizeLong())+16;if(budget+bytes>kHistoryPageBytes){more=true;break;}budget+=bytes;last=QString::fromStdString(task.task_id());*reply.add_tasks()=task;}
        if(q.lastError().isValid())throw DatabaseFailure{};
        if(more)reply.mutable_page()->set_next_page_token(auth_.signCursor({{"scope","tasks:id-asc:v1"},{"actor",QString::fromStdString(actor.user_id())},{"size",size},{"binding",binding},{"after",last},{"revision",version}}));
        return result(reply);
    });
}
}
