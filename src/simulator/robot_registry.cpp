#include "simulator/robot_registry.h"
namespace palletizing {
std::vector<RobotIdentity> defaultSimulatedRobots() {
    return {{"robot-001", "仿真码垛机器人 01", "仿真产线 A", 6},
            {"robot-002", "仿真码垛机器人 02", "仿真产线 A", 6}};
}
}
