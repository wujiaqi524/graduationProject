#pragma once
#include <string>
namespace palletizing {
struct RobotIdentity {
    std::string id;
    std::string name;
    std::string group;
    unsigned axisCount;
};
}
