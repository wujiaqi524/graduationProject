#include "server/task_catalog.h"
#include "server/sql_helpers.h"
#include "server/history_query.h"
#include <google/protobuf/util/json_util.h>
#include <QJsonDocument>
#include <QUuid>
#include <algorithm>
#include <limits>
namespace palletizing {
namespace {
using Code=grpc::StatusCode;
AuthResult failure(Code code,v1::BusinessCode business,const char* message){return {code,business,message,{},{},0};}
AuthResult snapshotResult(const v1::TaskSnapshot& t,const QString& record={}){return {Code::OK,v1::BUSINESS_CODE_OK,{},QByteArray::fromStdString(t.SerializeAsString()),record.toStdString(),t.version()};}
QString json(const v1::TaskSnapshot& t){std::string text;google::protobuf::util::JsonPrintOptions options;options.preserve_proto_field_names=true;if(!google::protobuf::util::MessageToJsonString(t,&text,options).ok()||text.size()>16384)throw DatabaseFailure{};return QString::fromStdString(text);}
QString uuid(){return QUuid::createUuid().toString(QUuid::WithoutBraces);}
QString addEvent(QSqlDatabase& db,const v1::TaskSnapshot& t,const QString& kind,qint64 utc,const QString& payload={}){
    const auto id=uuid();checkedQuery(db,"INSERT INTO business_events(event_id,robot_id,task_id,kind,payload_json,occurred_at_ms) VALUES(?,?,?,?,?,?)",{id,QString::fromStdString(t.robot_id()),QString::fromStdString(t.task_id()),kind,payload.isEmpty()?json(t):payload,utc});return id;
}
void audit(QSqlDatabase& db,const v1::TaskSnapshot& t,const QString& action,qint64 utc){checkedQuery(db,"INSERT INTO operation_logs(actor_id,request_id,robot_id,task_id,action,before_after_json,result_code,occurred_at_ms) VALUES(NULL,NULL,?,?,?,?,?,?)",{QString::fromStdString(t.robot_id()),QString::fromStdString(t.task_id()),action,json(t),QString::number(int(v1::BUSINESS_CODE_OK)),utc});}
bool reasonValid(const std::string& reason){if(reason.empty()||reason.size()>1024)return false;const auto text=QString::fromStdString(reason).toUcs4();if(text.size()>256)return false;for(auto c:text)if(c==0xfffd||(c>=0xd800&&c<=0xdfff)||(c<32&&c!='\n'&&c!='\r'&&c!='\t')||c==127)return false;return true;}
}
qint64 TaskCatalog::checkpointInTransaction(QSqlDatabase& db,const std::string& taskId,qint64 utc,qint64 steady,bool close,bool force){
    if(utc<0||steady<0)throw DatabaseFailure{};
    auto q=checkedQuery(db,"SELECT s.segment_id,s.started_at_ms,s.checkpoint_at_ms,s.boot_id,s.started_steady_ms,s.duration_ms,t.created_at_ms,t.started_at_ms FROM task_run_segments s JOIN tasks t ON t.task_id=s.task_id WHERE s.task_id=? AND s.ended_at_ms IS NULL AND t.status='RUNNING'",{QString::fromStdString(taskId)});
    if(!q.next()||q.value(3).toString()!=bootId_||q.value(4).isNull()||q.value(4).toLongLong()<0||q.value(4).toLongLong()>steady||q.value(5).toLongLong()<0)throw DatabaseFailure{};
    const qint64 elapsed=steady-q.value(4).toLongLong();if(elapsed<q.value(5).toLongLong())throw DatabaseFailure{};
    const qint64 timestamp=std::max({utc,q.value(1).toLongLong(),q.value(2).toLongLong(),q.value(6).toLongLong(),q.value(7).toLongLong()});
    if(close||force||elapsed-q.value(5).toLongLong()>=1000){
        auto changed=checkedQuery(db,"UPDATE task_run_segments SET duration_ms=?,checkpoint_at_ms=?,ended_at_ms=? WHERE segment_id=?",{elapsed,timestamp,close?QVariant(timestamp):QVariant{},q.value(0)});if(changed.numRowsAffected()!=1)throw DatabaseFailure{};
    }
    return timestamp;
}
void TaskCatalog::summarizeInTransaction(QSqlDatabase& db,const v1::TaskSnapshot& t){
    if(!t.has_ended_at_utc_ms()||(t.status()!=v1::TASK_STATUS_COMPLETED&&t.status()!=v1::TASK_STATUS_CANCELED&&t.status()!=v1::TASK_STATUS_FAILED))throw DatabaseFailure{};
    const auto completed=t.left().completed_boxes()+t.right().completed_boxes(),target=t.left().target_boxes()+t.right().target_boxes();
    const int pallets=int(t.left().target().enabled()&&t.left().complete())+int(t.right().target().enabled()&&t.right().complete());
    checkedQuery(db,"INSERT INTO task_summaries(task_id,robot_id,status,task_version,left_boxes,right_boxes,completed_boxes,target_boxes,completed_pallets,effective_run_ms,natural_elapsed_ms,ended_at_ms,reason) VALUES(?,?,?,?,?,?,?,?,?,?,?,?,?)",{QString::fromStdString(t.task_id()),QString::fromStdString(t.robot_id()),QString::fromLatin1(domain::statusName(static_cast<domain::TaskStatus>(int(t.status())-1))),qint64(t.version()),qint64(t.left().completed_boxes()),qint64(t.right().completed_boxes()),qint64(completed),qint64(target),pallets,qint64(t.effective_run_ms()),qint64(t.natural_elapsed_ms()),qint64(t.ended_at_utc_ms()),QString::fromStdString(t.reason())});
}
AuthResult TaskCatalog::placeInTransaction(QSqlDatabase& db,const simulation::Placement& p,const QString& sourceBoot,qint64 utc,qint64 steady){
    const auto maximum=quint64(std::numeric_limits<qint64>::max());
    if(!validHistoryId(p.robotId,false)||!validHistoryId(p.taskId,false)||!validHistoryId(sourceBoot.toStdString(),false)||p.sequence==0||p.sequence>maximum||p.expectedVersion==0||p.expectedVersion>maximum||p.sideBox==0||p.sideBox>10000000000ULL||p.layer==0||p.layer>10000||p.indexInLayer>=1000000||utc<0||steady<0)return failure(Code::INVALID_ARGUMENT,v1::BUSINESS_CODE_INVALID_ARGUMENT,"Invalid placement callback");
    const auto id=QString::fromStdString(p.taskId),robotId=QString::fromStdString(p.robotId);const QString side=p.left?"LEFT":"RIGHT";
    auto prior=checkedQuery(db,"SELECT record_id,robot_id,side,pallet_delta,source_boot_id,expected_task_version,side_box,layer_index,box_index_in_layer FROM production_records WHERE task_id=? AND placement_seq=?",{id,qint64(p.sequence)});
    if(prior.next()){
        if(prior.value(4).isNull())throw DatabaseFailure{}; // A legacy row cannot certify a producer callback.
        if(prior.value(1).toString()!=robotId||prior.value(2).toString()!=side||prior.value(3).toBool()!=p.palletComplete||prior.value(4).toString()!=sourceBoot||prior.value(5).toULongLong()!=p.expectedVersion||prior.value(6).toULongLong()!=p.sideBox||prior.value(7).toUInt()!=p.layer||prior.value(8).toUInt()!=p.indexInLayer)return failure(Code::ALREADY_EXISTS,v1::BUSINESS_CODE_REQUEST_ID_REUSED,"Placement sequence payload differs");
        return snapshotResult(snapshotInTransaction(db,p.taskId,utc),prior.value(0).toString());
    }
    if(sourceBoot!=bootId_||!activeRobots_.contains(robotId))return failure(Code::FAILED_PRECONDITION,v1::BUSINESS_CODE_INVALID_STATE,"Placement producer is no longer active");
    const auto before=snapshotInTransaction(db,p.taskId,utc);
    if(before.robot_id()!=p.robotId)return failure(Code::INVALID_ARGUMENT,v1::BUSINESS_CODE_INVALID_ARGUMENT,"Placement robot differs");
    if(before.version()!=p.expectedVersion)return failure(Code::ABORTED,v1::BUSINESS_CODE_VERSION_CONFLICT,"Placement task version differs");
    if(before.status()!=v1::TASK_STATUS_RUNNING)return failure(Code::FAILED_PRECONDITION,v1::BUSINESS_CODE_INVALID_STATE,"Task is not running");
    auto mode=checkedQuery(db,"SELECT mode,EXISTS(SELECT 1 FROM alarms WHERE robot_id=? AND blocking=1 AND recovered_at_ms IS NULL) FROM robots WHERE robot_id=?",{robotId,robotId});if(!mode.next())throw DatabaseFailure{};
    if(mode.value(0).toString()!="AUTO")return failure(Code::FAILED_PRECONDITION,v1::BUSINESS_CODE_WRONG_MODE,"Placement requires automatic mode");
    if(mode.value(1).toBool())return failure(Code::FAILED_PRECONDITION,v1::BUSINESS_CODE_BLOCKING_ALARM,"Placement is blocked by an alarm");
    const auto& l=before.left();const auto& r=before.right();const auto& target=p.left?l:r;const auto total=l.completed_boxes()+r.completed_boxes();const bool leftAvailable=l.target().enabled()&&!l.complete(),rightAvailable=r.target().enabled()&&!r.complete();const bool expectedLeft=leftAvailable&&(!rightAvailable||((total+1)%2==1));const auto bpl=quint64(before.recipe_snapshot().parameters().boxes_per_layer());
    if((!leftAvailable&&!rightAvailable)||p.sequence!=total+1||p.left!=expectedLeft||!target.target().enabled()||target.complete()||p.sideBox!=target.completed_boxes()+1||p.layer!=target.completed_boxes()/bpl+1||p.indexInLayer!=target.completed_boxes()%bpl||p.palletComplete!=(p.sideBox==target.target_boxes()))return failure(Code::FAILED_PRECONDITION,v1::BUSINESS_CODE_INVALID_STATE,"Placement is not the next box");
    const bool complete=total+1==l.target_boxes()+r.target_boxes();if(complete&&before.version()>=maximum)throw DatabaseFailure{};
    const auto timestamp=checkpointInTransaction(db,p.taskId,utc,steady,complete,true);
    auto changed=checkedQuery(db,"UPDATE task_pallets SET completed_boxes=completed_boxes+1 WHERE task_id=? AND side=? AND completed_boxes=?",{id,side,qint64(target.completed_boxes())});if(changed.numRowsAffected()!=1)throw DatabaseFailure{};
    if(complete){changed=checkedQuery(db,"UPDATE tasks SET status='COMPLETED',version=version+1,ended_at_ms=?,reason='' WHERE task_id=? AND version=? AND status='RUNNING'",{timestamp,id,qint64(before.version())});if(changed.numRowsAffected()!=1)throw DatabaseFailure{};}
    const auto after=snapshotInTransaction(db,p.taskId,timestamp);
    const QJsonObject placement{{"placement_seq",QString::number(p.sequence)},{"side",side},{"side_box",QString::number(p.sideBox)},{"layer",int(p.layer)},{"index_in_layer",int(p.indexInLayer)},{"pallet_complete",p.palletComplete},{"completed_boxes",QString::number(total+1)},{"task_version",QString::number(after.version())}};
    const auto eventId=addEvent(db,after,"BOX_PLACED",timestamp,QString::fromUtf8(QJsonDocument(placement).toJson(QJsonDocument::Compact)));const auto record=uuid();
    checkedQuery(db,"INSERT INTO production_records(record_id,task_id,robot_id,side,placement_seq,box_delta,pallet_delta,completed_at_ms,event_id,source_boot_id,expected_task_version,side_box,layer_index,box_index_in_layer) VALUES(?,?,?,?,?,1,?,?,?,?,?,?,?,?)",{record,id,robotId,side,qint64(p.sequence),int(p.palletComplete),timestamp,eventId,sourceBoot,qint64(p.expectedVersion),qint64(p.sideBox),int(p.layer),int(p.indexInLayer)});
    if(p.palletComplete)addEvent(db,after,"PALLET_COMPLETED",timestamp);
    if(complete){summarizeInTransaction(db,after);addEvent(db,after,"TASK_COMPLETED",timestamp);audit(db,after,"TASK_COMPLETED",timestamp);}
    return snapshotResult(after,record);
}
AuthResult TaskCatalog::failInTransaction(QSqlDatabase& db,const std::string& taskId,quint64 expectedVersion,const std::string& reason,qint64 utc,qint64 steady){
    if(!validHistoryId(taskId,false)||!reasonValid(reason)||expectedVersion==0||expectedVersion>quint64(std::numeric_limits<qint64>::max())||utc<0||steady<0)return failure(Code::INVALID_ARGUMENT,v1::BUSINESS_CODE_INVALID_ARGUMENT,"Invalid task failure");
    const auto before=snapshotInTransaction(db,taskId,utc);
    domain::TransitionConditions conditions;conditions.expectedVersion=expectedVersion;conditions.actualVersion=before.version();const auto decision=domain::decideTransition(static_cast<domain::TaskStatus>(int(before.status())-1),domain::TaskAction::Fail,conditions);
    if(!decision.accepted())return failure(decision.error==domain::Error::VersionConflict?Code::ABORTED:Code::FAILED_PRECONDITION,decision.error==domain::Error::VersionConflict?v1::BUSINESS_CODE_VERSION_CONFLICT:v1::BUSINESS_CODE_INVALID_STATE,"Task failure transition rejected");
    qint64 timestamp=std::max<qint64>(utc,before.started_at_utc_ms());
    if(before.status()==v1::TASK_STATUS_RUNNING)timestamp=checkpointInTransaction(db,taskId,utc,steady,true,true);
    else {auto q=checkedQuery(db,"SELECT coalesce(max(checkpoint_at_ms),0) FROM task_run_segments WHERE task_id=?",{QString::fromStdString(taskId)});if(!q.next())throw DatabaseFailure{};timestamp=std::max(timestamp,q.value(0).toLongLong());}
    auto changed=checkedQuery(db,"UPDATE tasks SET status='FAILED',version=version+1,ended_at_ms=?,reason=? WHERE task_id=? AND version=?",{timestamp,QString::fromStdString(reason),QString::fromStdString(taskId),qint64(before.version())});if(changed.numRowsAffected()!=1)throw DatabaseFailure{};
    const auto after=snapshotInTransaction(db,taskId,timestamp);summarizeInTransaction(db,after);addEvent(db,after,"TASK_FAILED",timestamp);audit(db,after,"TASK_FAILED",timestamp);return snapshotResult(after);
}
}
