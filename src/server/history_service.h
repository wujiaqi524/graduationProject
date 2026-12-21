#pragma once
#include "server/history_catalog.h"
#include "palletizing/v1/management.grpc.pb.h"
namespace palletizing {
class HistoryService final:public v1::HistoryService::Service {
public:
    HistoryService(HistoryCatalog& catalog,AuthManager& auth):catalog_(catalog),auth_(auth){}
    grpc::Status QueryAudit(grpc::ServerContext*,const v1::QueryAuditRequest*,v1::QueryAuditResponse*) override;
    grpc::Status QueryEvents(grpc::ServerContext*,const v1::QueryEventsRequest*,v1::QueryEventsResponse*) override;
    grpc::Status QueryProduction(grpc::ServerContext*,const v1::QueryProductionRequest*,v1::QueryProductionResponse*) override;
    grpc::Status QueryTelemetry(grpc::ServerContext*,const v1::QueryTelemetryRequest*,v1::QueryTelemetryResponse*) override;
    grpc::Status GetProductionStatistics(grpc::ServerContext*,const v1::GetProductionStatisticsRequest*,v1::ProductionStatistics*) override;
private:HistoryCatalog& catalog_;AuthManager& auth_;
};
}
