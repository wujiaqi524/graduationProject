#pragma once
#include "server/auth_manager.h"
#include "palletizing/v1/management.pb.h"
namespace palletizing {
class AlarmCatalog {
public:
    explicit AlarmCatalog(AuthManager& auth):auth_(auth){}
    AuthResult list(const RpcIdentity&, const v1::ListAlarmsRequest&);
    AuthResult acknowledge(const RpcIdentity&, const v1::AcknowledgeAlarmRequest&);
private:
    AuthManager& auth_;
};
}
