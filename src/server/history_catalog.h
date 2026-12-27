#pragma once
#include "server/history_query.h"
namespace palletizing {
class HistoryCatalog {
public:
    explicit HistoryCatalog(AuthManager& auth):auth_(auth){}
    AuthResult audit(const RpcIdentity&,const v1::QueryAuditRequest&);
    AuthResult events(const RpcIdentity&,const v1::QueryEventsRequest&);
    AuthResult production(const RpcIdentity&,const v1::QueryProductionRequest&);
    AuthResult telemetry(const RpcIdentity&,const v1::QueryTelemetryRequest&);
    AuthResult statistics(const RpcIdentity&,const v1::GetProductionStatisticsRequest&);
private:AuthManager& auth_;
};
}
