#pragma once
#include "domain/robot.h"
#include <cstdint>
#include <optional>
#include <string>
#include <vector>
namespace palletizing::domain {
using Version = std::uint64_t;
using UtcMillis = std::int64_t;
enum class Role { Admin, Operator, Viewer };
enum class Permission { Read, ManageConnections, ManageUsers, EditRecipe, ControlTask, AcknowledgeAlarm, InjectFault };
bool isAuthorized(Role, Permission);
enum class TaskStatus { Queued, Running, Paused, Completed, Canceled, Failed };
enum class TaskAction { Start, Pause, Resume, Cancel, Complete, Fail, RestartRecovery };
enum class Error { None, InvalidArgument, InvalidState, VersionConflict, RobotBusy, WrongMode,
                   BlockingAlarm, TargetNotReached, PermissionDenied };
const char* statusName(TaskStatus);
const char* errorName(Error);
bool isTerminal(TaskStatus);
struct TransitionConditions {
    Version expectedVersion = 1;
    Version actualVersion = 1;
    bool automaticMode = true;
    bool blockingAlarm = false;
    bool otherActiveTask = false;
    bool targetReached = false;
};
struct TransitionDecision {
    Error error;
    TaskStatus next;
    Version nextVersion;
    bool accepted() const { return error == Error::None; }
};
// Pure rules only: authentication, idempotency, serialization and SQL commit belong to the server.
TransitionDecision decideTransition(TaskStatus, TaskAction, const TransitionConditions&);
struct RecipeParameters {
    std::int32_t boxLengthMm = 400, boxWidthMm = 300, boxHeightMm = 200;
    std::int32_t palletLengthMm = 1200, palletWidthMm = 1000;
    std::int32_t boxesPerLayer = 9, defaultLayers = 3, maxHeightMm = 2000;
    std::int32_t cycleMs = 1000;
    bool rotateBoxes = false; // Explicitly persisted in the task recipe snapshot.
};
struct GridLayout { std::uint64_t capacity; bool rotateBoxes; };
GridLayout bestGridLayout(const RecipeParameters&);
Error validateRecipe(const RecipeParameters&);
struct RecipeVersion {
    std::string recipeId, name;
    Version version = 1;
    RecipeParameters parameters;
};
struct PalletTarget { bool enabled = true; std::uint32_t targetLayers = 1; };
Error validateTargets(const RecipeParameters&, PalletTarget left, PalletTarget right);
struct PalletProgress {
    bool enabled = false, complete = false;
    std::uint64_t targetBoxes = 0, completedBoxes = 0;
    std::uint32_t completedLayers = 0, currentLayer = 0, boxesInCurrentLayer = 0;
};
// Disabled/full pallets have currentLayer=0, never targetLayers+1.
std::optional<PalletProgress> calculatePalletProgress(PalletTarget, std::uint32_t boxesPerLayer,
                                                    std::uint64_t completedBoxes);
struct Task {
    std::string taskId, robotId;
    RecipeVersion recipeSnapshot;
    TaskStatus status = TaskStatus::Queued;
    Version version = 1; // State revision; telemetry samples use a separate sample_seq.
    PalletTarget left, right;
    std::uint64_t leftBoxes = 0, rightBoxes = 0;
    UtcMillis createdAtMs = 0;
    std::optional<UtcMillis> startedAtMs, endedAtMs;
    std::string reason;
};
struct TaskProgress {
    PalletProgress left, right;
    std::uint64_t targetBoxes = 0, completedBoxes = 0;
    std::uint32_t completedPallets = 0;
    double percent = 0;
    bool complete = false;
};
std::optional<TaskProgress> calculateTaskProgress(const Task&);
enum class AxisKind { RotaryDegrees, LinearMillimeters };
struct AxisPosition { std::string axisId; AxisKind kind; double position = 0; };
enum class RobotMode { Automatic, Manual, Maintenance };
enum class RobotState { Idle, Running, Paused, Fault };
struct Robot {
    RobotIdentity identity;
    Version version = 1;
    RobotMode mode = RobotMode::Automatic;
    RobotState state = RobotState::Idle;
    std::vector<AxisPosition> axes;
    double speedMmPerSecond = 0;
    std::string activeTaskId;
    UtcMillis sampledAtMs = 0;
};
struct RunSegment {
    std::string segmentId, taskId;
    UtcMillis startedAtMs = 0, checkpointAtMs = 0;
    std::optional<UtcMillis> endedAtMs;
    std::uint64_t durationMs = 0;
};
enum class AlarmSeverity { Info, Warning, Error, Critical };
struct Alarm {
    std::string alarmId, robotId, taskId, code;
    AlarmSeverity severity = AlarmSeverity::Error;
    bool blocking = true;
    UtcMillis occurredAtMs = 0;
    std::optional<UtcMillis> acknowledgedAtMs, recoveredAtMs;
    std::string acknowledgedBy;
};
struct CommandResult {
    std::string userId, requestId, method, payloadHashHex, entityId;
    std::string payloadHashAlgorithm = "SHA256", payloadHashKeyId;
    unsigned canonicalVersion = 1;
    Error error = Error::None;
    Version entityVersion = 0;
    UtcMillis serverTimeMs = 0;
};
}
