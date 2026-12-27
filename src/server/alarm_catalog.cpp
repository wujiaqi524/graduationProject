#include "server/alarm_catalog.h"
#include "server/history_query.h"
#include "server/sql_helpers.h"
#include <QJsonObject>
#include <limits>
namespace palletizing {
namespace {
using Code=grpc::StatusCode;
AuthResult failure(Code c,v1::BusinessCode b,const char* m,const QString& id={},quint64 version=0){return {c,b,m,{},id.toStdString(),version};}
AuthResult encoded(const google::protobuf::MessageLite& m){return {Code::OK,v1::BUSINESS_CODE_OK,{},QByteArray::fromStdString(m.SerializeAsString()),{},0};}
v1::Alarm row(QSqlQuery& q){
    v1::Alarm a;a.set_alarm_id(q.value(0).toString().toStdString());a.set_robot_id(q.value(1).toString().toStdString());a.set_task_id(q.value(2).toString().toStdString());a.set_code(q.value(3).toString().toStdString());
    const auto severity=q.value(4).toString();a.set_severity(severity=="INFO"?v1::ALARM_SEVERITY_INFO:severity=="WARNING"?v1::ALARM_SEVERITY_WARNING:severity=="ERROR"?v1::ALARM_SEVERITY_ERROR:v1::ALARM_SEVERITY_CRITICAL);
    a.set_blocking(q.value(5).toBool());a.set_occurred_at_utc_ms(q.value(6).toLongLong());a.set_version(q.value(9).toULongLong());
    if(!q.value(7).isNull()) a.set_acknowledged_at_utc_ms(q.value(7).toLongLong());
    if(!q.value(8).isNull()) a.set_acknowledged_by(q.value(8).toString().toStdString());
    if(!q.value(10).isNull()) a.set_recovered_at_utc_ms(q.value(10).toLongLong());
    return a;
}
bool validAlarmId(const std::string& id){return validHistoryId(id,false);}
}
AuthResult AlarmCatalog::list(const RpcIdentity& identity,const v1::ListAlarmsRequest& request){
    return auth_.queryAuthorized(identity,"/palletizing.v1.AlarmService/ListAlarms",[this,request](QSqlDatabase& db,const v1::UserInfo& principal,qint64){
        if(!validHistoryFilter(request.filter())||!validHistoryId(request.filter().robot_id())||request.filter().page().page_size()>200)return failure(Code::INVALID_ARGUMENT,v1::BUSINESS_CODE_INVALID_ARGUMENT,"Invalid alarm filters");
        const int size=request.filter().page().page_size()==0?50:int(request.filter().page().page_size());
        const auto binding=historyFilterBinding(request.filter(),QString::number(request.has_active()?int(request.active()):-1)+QString::number(request.has_acknowledged()?int(request.acknowledged()):-1));
        qint64 offset=0;
        if(!request.filter().page().page_token().empty()) { QJsonObject cursor; if(!auth_.decodeCursor(request.filter().page().page_token(),&cursor)||cursor["scope"]!="alarms:v1"||cursor["actor"]!=QString::fromStdString(principal.user_id())||cursor["size"].toInt()!=size||cursor["binding"].toString()!=binding||!cursor["offset"].isString()) return failure(Code::INVALID_ARGUMENT,v1::BUSINESS_CODE_INVALID_ARGUMENT,"Invalid alarm cursor"); bool ok=false;offset=cursor["offset"].toString().toLongLong(&ok);if(!ok||offset<0||offset>std::numeric_limits<qint64>::max()-size)return failure(Code::INVALID_ARGUMENT,v1::BUSINESS_CODE_INVALID_ARGUMENT,"Invalid alarm cursor"); }
        QString condition="1=1";QVariantList values;if(!request.filter().robot_id().empty()){condition+=" AND robot_id=?";values.push_back(QString::fromStdString(request.filter().robot_id()));}
        if(request.filter().time().has_from_utc_ms()){condition+=" AND occurred_at_ms>=?";values.push_back(QVariant::fromValue<qlonglong>(request.filter().time().from_utc_ms()));}
        if(request.filter().time().has_to_utc_ms()){condition+=" AND occurred_at_ms<?";values.push_back(QVariant::fromValue<qlonglong>(request.filter().time().to_utc_ms()));}
        if(request.has_active()) condition+=request.active()?" AND recovered_at_ms IS NULL":" AND recovered_at_ms IS NOT NULL";
        if(request.has_acknowledged()) condition+=request.acknowledged()?" AND acknowledged_at_ms IS NOT NULL":" AND acknowledged_at_ms IS NULL";
        values.push_back(size+1);values.push_back(offset);auto q=checkedQuery(db,"SELECT alarm_id,robot_id,coalesce(task_id,''),code,severity,blocking,occurred_at_ms,acknowledged_at_ms,coalesce(acknowledged_by,''),version,recovered_at_ms FROM alarms WHERE "+condition+" ORDER BY occurred_at_ms DESC,alarm_id DESC LIMIT ? OFFSET ?",values);
        v1::ListAlarmsResponse result;bool more=false;while(q.next()){if(result.alarms_size()==size){more=true;break;}if(q.value(6).toLongLong()<0||q.value(9).toLongLong()<1)return failure(Code::DATA_LOSS,v1::BUSINESS_CODE_STORAGE_FAILURE,"Stored alarm is invalid");*result.add_alarms()=row(q);}if(more)result.mutable_page()->set_next_page_token(auth_.signCursor({{"scope","alarms:v1"},{"actor",QString::fromStdString(principal.user_id())},{"size",size},{"binding",binding},{"offset",QString::number(offset+size)}}));return encoded(result);
    });
}
AuthResult AlarmCatalog::acknowledge(const RpcIdentity& identity,const v1::AcknowledgeAlarmRequest& request){
    const bool valid=validAlarmId(request.alarm_id())&&(request.expected_robot_id().empty()||validHistoryId(request.expected_robot_id(),false));QByteArray canonical;
    if(valid){canonical.append("palletizing.alarm-ack.v1\0",24);canonical.append(request.alarm_id().data(),qsizetype(request.alarm_id().size()));canonical.append('\0');canonical.append(request.expected_robot_id().data(),qsizetype(request.expected_robot_id().size()));}
    return auth_.mutatePublic(identity,"/palletizing.v1.AlarmService/AcknowledgeAlarm",request.context(),canonical,[request](QSqlDatabase& db,const v1::UserInfo& actor,qint64 now){
        const auto id=QString::fromStdString(request.alarm_id());auto q=checkedQuery(db,"SELECT alarm_id,robot_id,coalesce(task_id,''),code,severity,blocking,occurred_at_ms,acknowledged_at_ms,coalesce(acknowledged_by,''),version,recovered_at_ms FROM alarms WHERE alarm_id=?",{id});
        if(!q.next()) return PublicMutation{failure(Code::NOT_FOUND,v1::BUSINESS_CODE_NOT_FOUND,"Alarm not found",id),{{"alarm_id",id}}, {}};
        auto current=row(q);
        if(!request.expected_robot_id().empty()&&current.robot_id()!=request.expected_robot_id()) return PublicMutation{failure(Code::NOT_FOUND,v1::BUSINESS_CODE_NOT_FOUND,"Alarm robot mismatch",id),{{"alarm_id",id}}, {}};
        if(current.has_acknowledged_at_utc_ms()) return PublicMutation{failure(Code::ALREADY_EXISTS,v1::BUSINESS_CODE_INVALID_STATE,"Alarm already acknowledged",id,current.version()),{{"alarm_id",id}}, {}};
        if(current.version()>=quint64(std::numeric_limits<qint64>::max())) return PublicMutation{failure(Code::FAILED_PRECONDITION,v1::BUSINESS_CODE_INVALID_STATE,"Alarm version exhausted",id,current.version()),{}, {}};
        checkedQuery(db,"UPDATE alarms SET acknowledged_at_ms=?,acknowledged_by=?,version=version+1 WHERE alarm_id=? AND acknowledged_at_ms IS NULL",{now,QString::fromStdString(actor.user_id()),id});auto updated=checkedQuery(db,"SELECT alarm_id,robot_id,coalesce(task_id,''),code,severity,blocking,occurred_at_ms,acknowledged_at_ms,coalesce(acknowledged_by,''),version,recovered_at_ms FROM alarms WHERE alarm_id=?",{id});if(!updated.next())throw DatabaseFailure{};
        v1::AcknowledgeAlarmResponse response;*response.mutable_alarm()=row(updated);auto* mutation=response.mutable_result();mutation->set_entity_id(request.alarm_id());mutation->set_latest_version(current.version()+1);mutation->set_server_time_utc_ms(now);mutation->set_request_id(request.context().request_id());mutation->set_code(v1::BUSINESS_CODE_OK);auto result=encoded(response);result.entity=request.alarm_id();result.version=current.version()+1;return PublicMutation{result,{{"alarm_id",id},{"acknowledged_by",QString::fromStdString(actor.user_id())}},QString::fromStdString(current.robot_id()),QString::fromStdString(current.task_id())};
    },valid);
}
}
