#pragma once
#include "domain/robot.h"
#include <vector>
namespace palletizing {
// Stable bootstrap identities; task execution/telemetry are scheduled for S21-S24.
std::vector<RobotIdentity> defaultSimulatedRobots();
}
