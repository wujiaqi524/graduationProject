#pragma once
#include "domain/models.h"
#include <optional>
#include <string_view>
namespace palletizing::domain {
struct RpcPolicy {
    Permission permission;
    bool authenticationRequired;
    bool mutating;
    bool expectedVersionRequired;
    bool persistedIdempotency;
    bool developerOnly;
};
// Unknown methods have no policy and must be denied; this table is not an auth interceptor.
std::optional<RpcPolicy> rpcPolicy(std::string_view fullMethod);
}
