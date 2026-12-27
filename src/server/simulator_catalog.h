#pragma once
#include "server/auth_manager.h"
#include "palletizing/v1/management.pb.h"
namespace palletizing {
class SimulatorCatalog { public: explicit SimulatorCatalog(AuthManager& auth):auth_(auth){} AuthResult load(const RpcIdentity&,const v1::LoadScenarioRequest&); AuthResult inject(const RpcIdentity&,const v1::InjectFaultRequest&); AuthResult clear(const RpcIdentity&,const v1::ClearFaultRequest&); private: AuthManager& auth_; };
}
