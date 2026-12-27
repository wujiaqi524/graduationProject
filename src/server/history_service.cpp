#include "server/history_service.h"
#include "server/auth_services.h"
namespace palletizing {
namespace {
template<class Reply,class Callback>
grpc::Status invoke(grpc::ServerContext* context,Reply* reply,Callback callback){
    const AuthResult error{grpc::StatusCode::INTERNAL,v1::BUSINESS_CODE_STORAGE_FAILURE,"History operation unavailable",{},{},0};
    try{RpcIdentity identity;const auto parsed=identityFromContext(context,&identity);if(!parsed.ok())return finishAuth(context,parsed);
        const auto result=callback(identity);if(!result.ok())return finishAuth(context,result);
        if(!reply->ParseFromArray(result.payload.constData(),int(result.payload.size())))return finishAuth(context,error);
        return grpc::Status::OK;
    }catch(...){return finishAuth(context,error);}
}
}
grpc::Status HistoryService::QueryAudit(grpc::ServerContext* c,const v1::QueryAuditRequest* q,v1::QueryAuditResponse* r){return invoke(c,r,[&](const RpcIdentity& id){return catalog_.audit(id,*q);});}
grpc::Status HistoryService::QueryEvents(grpc::ServerContext* c,const v1::QueryEventsRequest* q,v1::QueryEventsResponse* r){return invoke(c,r,[&](const RpcIdentity& id){return catalog_.events(id,*q);});}
grpc::Status HistoryService::QueryProduction(grpc::ServerContext* c,const v1::QueryProductionRequest* q,v1::QueryProductionResponse* r){return invoke(c,r,[&](const RpcIdentity& id){return catalog_.production(id,*q);});}
grpc::Status HistoryService::QueryTelemetry(grpc::ServerContext* c,const v1::QueryTelemetryRequest* q,v1::QueryTelemetryResponse* r){return invoke(c,r,[&](const RpcIdentity& id){return catalog_.telemetry(id,*q);});}
grpc::Status HistoryService::GetProductionStatistics(grpc::ServerContext* c,const v1::GetProductionStatisticsRequest*,v1::ProductionStatistics*){return guardedUnavailable(auth_,c,"/palletizing.v1.HistoryService/GetProductionStatistics");}
}
