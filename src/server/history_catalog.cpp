#include "server/history_catalog.h"
#include "server/sql_helpers.h"
#include <limits>
#include <QSqlError>
#include <google/protobuf/util/json_util.h>
namespace palletizing {
namespace {
using Code=grpc::StatusCode;
AuthResult fail(Code code,v1::BusinessCode business,const char* message){return {code,business,message,{},{},0};}
AuthResult invalid(){return fail(Code::INVALID_ARGUMENT,v1::BUSINESS_CODE_INVALID_ARGUMENT,"Invalid history filters");}
AuthResult malformed(){return fail(Code::DATA_LOSS,v1::BUSINESS_CODE_STORAGE_FAILURE,"Stored history record is invalid");}
AuthResult tooLarge(){return fail(Code::RESOURCE_EXHAUSTED,v1::BUSINESS_CODE_STORAGE_FAILURE,"Stored history payload exceeds limit");}
AuthResult result(const google::protobuf::MessageLite& message){return {Code::OK,v1::BUSINESS_CODE_OK,{},QByteArray::fromStdString(message.SerializeAsString()),{},0};}
qint64 high(QSqlDatabase& db,const QString& table,const QString& sequence){auto q=checkedQuery(db,"SELECT coalesce(max("+sequence+"),0) FROM "+table);if(!q.next())throw DatabaseFailure{};return q.value(0).toLongLong();}
bool matchingTask(QSqlDatabase& db,const v1::HistoryFilter& filter){
    if(filter.robot_id().empty()||filter.task_id().empty())return true;
    auto q=checkedQuery(db,"SELECT robot_id FROM tasks WHERE task_id=?",{QString::fromStdString(filter.task_id())});return !q.next()||q.value(0).toString()==QString::fromStdString(filter.robot_id());
}
void filters(QString& condition,QVariantList& values,const v1::HistoryFilter& filter,const QString& timestamp){
    if(!filter.robot_id().empty()){condition+=" AND robot_id=?";values.push_back(QString::fromStdString(filter.robot_id()));}
    if(!filter.task_id().empty()){condition+=" AND task_id=?";values.push_back(QString::fromStdString(filter.task_id()));}
    if(filter.time().has_from_utc_ms()){condition+=" AND "+timestamp+">=?";values.push_back(qint64(filter.time().from_utc_ms()));}
    if(filter.time().has_to_utc_ms()){condition+=" AND "+timestamp+"<?";values.push_back(qint64(filter.time().to_utc_ms()));}
}
bool safeText(const QString& value,int max,bool empty=true){return (empty||!value.isEmpty())&&value.toUtf8().size()<=max;}
}
AuthResult HistoryCatalog::audit(const RpcIdentity& identity,const v1::QueryAuditRequest& request){
    return auth_.queryAuthorized(identity,"/palletizing.v1.HistoryService/QueryAudit",[this,request](QSqlDatabase& db,const v1::UserInfo& principal,qint64){
        if(!validHistoryFilter(request.filter())||!validHistoryId(request.actor_id())||!validHistoryRequestId(request.request_id())||!matchingTask(db,request.filter()))return invalid();
        const QString scope="history-audit:v1";const auto binding=historyFilterBinding(request.filter(),QString::fromStdString(request.actor_id())+'\n'+QString::fromStdString(request.request_id()));HistoryPage page;
        const auto opened=openHistoryPage(auth_,request.filter().page(),scope,principal.user_id(),binding,0,high(db,"operation_logs","log_id"),&page);if(!opened.ok())return opened;
        QString condition="log_id>? AND log_id<=?";QVariantList values{page.after,page.high};filters(condition,values,request.filter(),"occurred_at_ms");
        if(!request.actor_id().empty()){condition+=" AND actor_id=?";values.push_back(QString::fromStdString(request.actor_id()));}
        if(!request.request_id().empty()){condition+=" AND request_id=?";values.push_back(QString::fromStdString(request.request_id()));}values.push_back(page.size+1);
        auto q=checkedQuery(db,"SELECT log_id,actor_id,request_id,robot_id,task_id,action,substr(CAST(before_after_json AS BLOB),1,16385),result_code,occurred_at_ms FROM operation_logs WHERE "+condition+" ORDER BY log_id LIMIT ?",values);
        v1::QueryAuditResponse response;qint64 last=page.after;int budget=4096;bool more=false;
        while(q.next()){
            if(response.entries_size()==page.size){more=true;break;}
            if(q.value(6).toByteArray().size()>kHistoryPayloadBytes)return tooLarge();
            QByteArray json;if(!filteredHistoryJson(q.value(6).toByteArray(),true,&json))return malformed();
            bool codeOk=false;const auto code=q.value(7).toString().toInt(&codeOk);
            if(!codeOk||!v1::BusinessCode_IsValid(code)||q.value(8).toLongLong()<0||!safeText(q.value(5).toString(),256,false))return malformed();
            v1::AuditEntry entry;entry.set_log_id(q.value(0).toULongLong());entry.set_actor_id(q.value(1).toString().toStdString());entry.set_request_id(q.value(2).toString().toStdString());entry.set_robot_id(q.value(3).toString().toStdString());entry.set_task_id(q.value(4).toString().toStdString());entry.set_action(q.value(5).toString().toStdString());entry.set_before_after_json_utf8(json.toStdString());entry.set_result(static_cast<v1::BusinessCode>(code));entry.set_occurred_at_utc_ms(q.value(8).toLongLong());
            if(!safeText(q.value(1).toString(),128)||!safeText(q.value(2).toString(),128)||!safeText(q.value(3).toString(),128)||!safeText(q.value(4).toString(),128))return malformed();
            const int bytes=int(entry.ByteSizeLong())+16;if(budget+bytes>kHistoryPageBytes){more=true;break;}budget+=bytes;last=q.value(0).toLongLong();*response.add_entries()=std::move(entry);
        }
        if(q.lastError().isValid())throw DatabaseFailure{};
        if(more)response.mutable_page()->set_next_page_token(nextHistoryPage(auth_,page,scope,principal.user_id(),last));
        return result(response);
    });
}
AuthResult HistoryCatalog::events(const RpcIdentity& identity,const v1::QueryEventsRequest& request){
    return auth_.queryAuthorized(identity,"/palletizing.v1.HistoryService/QueryEvents",[this,request](QSqlDatabase& db,const v1::UserInfo& principal,qint64){
        if(!validHistoryFilter(request.filter())||request.after_event_seq()>quint64(std::numeric_limits<qint64>::max())||!matchingTask(db,request.filter()))return invalid();
        const QString scope="history-events:v1";const auto binding=historyFilterBinding(request.filter(),QString::number(request.after_event_seq()));HistoryPage page;
        const auto opened=openHistoryPage(auth_,request.filter().page(),scope,principal.user_id(),binding,qint64(request.after_event_seq()),high(db,"business_events","event_seq"),&page);if(!opened.ok())return opened;
        QString condition="event_seq>? AND event_seq<=?";QVariantList values{page.after,page.high};filters(condition,values,request.filter(),"occurred_at_ms");values.push_back(page.size+1);
        auto q=checkedQuery(db,"SELECT event_seq,event_id,robot_id,task_id,kind,substr(CAST(payload_json AS BLOB),1,16385),occurred_at_ms FROM business_events WHERE "+condition+" ORDER BY event_seq LIMIT ?",values);
        v1::QueryEventsResponse response;qint64 last=page.after;int budget=4096;bool more=false;
        while(q.next()){
            if(response.events_size()==page.size){more=true;break;}
            if(q.value(5).toByteArray().size()>kHistoryPayloadBytes)return tooLarge();
            QByteArray json;if(!filteredHistoryJson(q.value(5).toByteArray(),false,&json))return malformed();
            if(q.value(6).toLongLong()<0||!safeText(q.value(1).toString(),128,false)||!safeText(q.value(2).toString(),128)||!safeText(q.value(3).toString(),128)||!safeText(q.value(4).toString(),128,false))return malformed();
            v1::BusinessEvent event;event.set_event_seq(q.value(0).toULongLong());event.set_event_id(q.value(1).toString().toStdString());event.set_robot_id(q.value(2).toString().toStdString());event.set_task_id(q.value(3).toString().toStdString());event.set_kind(q.value(4).toString().toStdString());event.set_payload_json_utf8(json.toStdString());event.set_occurred_at_utc_ms(q.value(6).toLongLong());
            const int bytes=int(event.ByteSizeLong())+16;if(budget+bytes>kHistoryPageBytes){more=true;break;}budget+=bytes;last=q.value(0).toLongLong();*response.add_events()=std::move(event);
        }
        if(q.lastError().isValid())throw DatabaseFailure{};
        if(more)response.mutable_page()->set_next_page_token(nextHistoryPage(auth_,page,scope,principal.user_id(),last));
        return result(response);
    });
}
AuthResult HistoryCatalog::production(const RpcIdentity& identity,const v1::QueryProductionRequest& request){
    return auth_.queryAuthorized(identity,"/palletizing.v1.HistoryService/QueryProduction",[this,request](QSqlDatabase& db,const v1::UserInfo& principal,qint64){
        if(!validHistoryFilter(request.filter())||!matchingTask(db,request.filter()))return invalid();
        const QString scope="history-production:v1";const auto binding=historyFilterBinding(request.filter());HistoryPage page;
        const auto opened=openHistoryPage(auth_,request.filter().page(),scope,principal.user_id(),binding,0,high(db,"production_records","rowid"),&page);if(!opened.ok())return opened;
        QString condition="rowid>? AND rowid<=?";QVariantList values{page.after,page.high};filters(condition,values,request.filter(),"completed_at_ms");values.push_back(page.size+1);
        auto q=checkedQuery(db,"SELECT rowid,record_id,task_id,robot_id,side,placement_seq,box_delta,pallet_delta,completed_at_ms,event_id FROM production_records WHERE "+condition+" ORDER BY rowid LIMIT ?",values);
        v1::QueryProductionResponse response;qint64 last=page.after;int budget=4096;bool more=false;
        while(q.next()){
            if(response.records_size()==page.size){more=true;break;}
            const auto side=q.value(4).toString();if(side!="LEFT"&&side!="RIGHT")return malformed();
            if(q.value(5).toLongLong()<1||q.value(6).toInt()!=1||q.value(7).toInt()<0||q.value(7).toInt()>1||q.value(8).toLongLong()<0)return malformed();
            for(int column:{1,2,3,9})if(!safeText(q.value(column).toString(),128,false))return malformed();
            v1::ProductionRecord record;record.set_record_id(q.value(1).toString().toStdString());record.set_task_id(q.value(2).toString().toStdString());record.set_robot_id(q.value(3).toString().toStdString());record.set_side(side=="LEFT"?v1::PALLET_SIDE_LEFT:v1::PALLET_SIDE_RIGHT);record.set_placement_seq(q.value(5).toULongLong());record.set_box_delta(1);record.set_pallet_delta(q.value(7).toUInt());record.set_completed_at_utc_ms(q.value(8).toLongLong());record.set_event_id(q.value(9).toString().toStdString());
            const int bytes=int(record.ByteSizeLong())+16;if(budget+bytes>kHistoryPageBytes){more=true;break;}budget+=bytes;last=q.value(0).toLongLong();*response.add_records()=std::move(record);
        }
        if(q.lastError().isValid())throw DatabaseFailure{};
        if(more)response.mutable_page()->set_next_page_token(nextHistoryPage(auth_,page,scope,principal.user_id(),last));
        return result(response);
    });
}
AuthResult HistoryCatalog::telemetry(const RpcIdentity& identity,const v1::QueryTelemetryRequest& request){
    return auth_.queryAuthorized(identity,"/palletizing.v1.HistoryService/QueryTelemetry",[this,request](QSqlDatabase& db,const v1::UserInfo& principal,qint64){
        if(!validHistoryFilter(request.filter())||!validHistoryId(request.filter().robot_id()))return invalid();
        const int size=request.filter().page().page_size()==0?50:int(request.filter().page().page_size());if(size>200)return invalid();
        const auto binding=historyFilterBinding(request.filter());qint64 offset=0;
        if(!request.filter().page().page_token().empty()){QJsonObject cursor;if(!auth_.decodeCursor(request.filter().page().page_token(),&cursor)||cursor["scope"]!="telemetry:v1"||cursor["actor"]!=QString::fromStdString(principal.user_id())||cursor["size"].toInt()!=size||cursor["binding"].toString()!=binding||!cursor["offset"].isString())return invalid();bool ok=false;offset=cursor["offset"].toString().toLongLong(&ok);if(!ok||offset<0||offset>std::numeric_limits<qint64>::max()-size)return invalid();}
        QString condition="1=1";QVariantList values;if(!request.filter().robot_id().empty()){condition+=" AND robot_id=?";values.push_back(QString::fromStdString(request.filter().robot_id()));}
        if(request.filter().time().has_from_utc_ms()){condition+=" AND sampled_at_ms>=?";values.push_back(QVariant::fromValue<qlonglong>(request.filter().time().from_utc_ms()));}
        if(request.filter().time().has_to_utc_ms()){condition+=" AND sampled_at_ms<?";values.push_back(QVariant::fromValue<qlonglong>(request.filter().time().to_utc_ms()));}
        values.push_back(size+1);values.push_back(offset);auto q=checkedQuery(db,"SELECT robot_id,boot_id,sample_seq,sampled_at_ms,substr(CAST(state_payload_json AS BLOB),1,16385) FROM telemetry_samples WHERE "+condition+" ORDER BY sampled_at_ms,sample_seq LIMIT ? OFFSET ?",values);
        v1::QueryTelemetryResponse response;bool more=false;while(q.next()){if(response.samples_size()==size){more=true;break;}if(q.value(4).toByteArray().size()>kHistoryPayloadBytes)return tooLarge();v1::RobotSnapshot snapshot;if(!google::protobuf::util::JsonStringToMessage(q.value(4).toByteArray().toStdString(),&snapshot).ok())return malformed();if(snapshot.robot().robot_id()!=q.value(0).toString().toStdString()||snapshot.boot_id()!=q.value(1).toString().toStdString()||snapshot.sample_seq()!=q.value(2).toULongLong())return malformed();auto* sample=response.add_samples();sample->set_robot_id(snapshot.robot().robot_id());sample->set_boot_id(snapshot.boot_id());sample->set_sample_seq(snapshot.sample_seq());sample->set_sampled_at_utc_ms(q.value(3).toLongLong());sample->set_state(snapshot.state());sample->set_speed_mm_per_s(snapshot.speed_mm_per_s());sample->set_task_id(snapshot.has_active_task()?snapshot.active_task().task_id():"");for(const auto& axis:snapshot.axes())*sample->add_axes()=axis;if(snapshot.has_active_task()){*sample->mutable_left()=snapshot.active_task().left();*sample->mutable_right()=snapshot.active_task().right();}}
        if(more) response.mutable_page()->set_next_page_token(auth_.signCursor({{"scope","telemetry:v1"},{"actor",QString::fromStdString(principal.user_id())},{"size",size},{"binding",binding},{"offset",QString::number(offset+size)}}));
        return result(response);
    });
}
AuthResult HistoryCatalog::statistics(const RpcIdentity& identity,const v1::GetProductionStatisticsRequest& request){
    return auth_.queryAuthorized(identity,"/palletizing.v1.HistoryService/GetProductionStatistics",[request](QSqlDatabase& db,const v1::UserInfo&,qint64){
        if(!validHistoryId(request.robot_id(),true)||(request.time().has_from_utc_ms()&&request.time().from_utc_ms()<0)||(request.time().has_to_utc_ms()&&request.time().to_utc_ms()<0)||(request.time().has_from_utc_ms()&&request.time().has_to_utc_ms()&&request.time().from_utc_ms()>request.time().to_utc_ms()))return invalid();
        QString production="1=1",summary="1=1";QVariantList values,summaryValues;if(!request.robot_id().empty()){production+=" AND robot_id=?";values.push_back(QString::fromStdString(request.robot_id()));summary+=" AND robot_id=?";summaryValues.push_back(QString::fromStdString(request.robot_id()));}
        if(request.time().has_from_utc_ms()){production+=" AND completed_at_ms>=?";values.push_back(QVariant::fromValue<qlonglong>(request.time().from_utc_ms()));summary+=" AND ended_at_ms>=?";summaryValues.push_back(QVariant::fromValue<qlonglong>(request.time().from_utc_ms()));}if(request.time().has_to_utc_ms()){production+=" AND completed_at_ms<?";values.push_back(QVariant::fromValue<qlonglong>(request.time().to_utc_ms()));summary+=" AND ended_at_ms<?";summaryValues.push_back(QVariant::fromValue<qlonglong>(request.time().to_utc_ms()));}
        auto p=checkedQuery(db,"SELECT coalesce(sum(box_delta),0) FROM production_records WHERE "+production,values);auto s=checkedQuery(db,"SELECT coalesce(sum(CASE WHEN status='COMPLETED' THEN completed_boxes ELSE 0 END),0),coalesce(sum(CASE WHEN status IN ('CANCELED','FAILED') THEN completed_boxes ELSE 0 END),0),coalesce(sum(completed_pallets),0),count(*),coalesce(sum(effective_run_ms),0),coalesce(sum(natural_elapsed_ms),0) FROM task_summaries WHERE "+summary,summaryValues);if(!p.next()||!s.next())throw DatabaseFailure{};v1::ProductionStatistics stats;stats.set_actual_boxes(p.value(0).toULongLong());stats.set_completed_task_boxes(s.value(0).toULongLong());stats.set_partial_task_boxes(s.value(1).toULongLong());stats.set_completed_pallets(s.value(2).toULongLong());stats.set_terminal_tasks(s.value(3).toULongLong());stats.set_task_effective_run_ms(s.value(4).toULongLong());stats.set_task_natural_elapsed_ms(s.value(5).toULongLong());return result(stats);
    });
}
}
