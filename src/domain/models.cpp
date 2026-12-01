#include "domain/models.h"
#include <limits>
namespace palletizing::domain {
bool isAuthorized(Role role, Permission permission) {
    if (role != Role::Admin && role != Role::Operator && role != Role::Viewer) return false;
    switch (permission) {
    case Permission::Read: return true;
    case Permission::ManageConnections:
    case Permission::ManageUsers:
    case Permission::InjectFault: return role == Role::Admin;
    case Permission::EditRecipe:
    case Permission::ControlTask:
    case Permission::AcknowledgeAlarm: return role == Role::Admin || role == Role::Operator;
    }
    return false;
}
const char* statusName(TaskStatus s) {
    switch (s) {
    case TaskStatus::Queued: return "QUEUED";
    case TaskStatus::Running: return "RUNNING";
    case TaskStatus::Paused: return "PAUSED";
    case TaskStatus::Completed: return "COMPLETED";
    case TaskStatus::Canceled: return "CANCELED";
    case TaskStatus::Failed: return "FAILED";
    }
    return "INVALID";
}
const char* errorName(Error e) {
    switch (e) {
    case Error::None: return "OK";
    case Error::InvalidArgument: return "INVALID_ARGUMENT";
    case Error::InvalidState: return "INVALID_STATE";
    case Error::VersionConflict: return "VERSION_CONFLICT";
    case Error::RobotBusy: return "ROBOT_BUSY";
    case Error::WrongMode: return "WRONG_MODE";
    case Error::BlockingAlarm: return "BLOCKING_ALARM";
    case Error::TargetNotReached: return "TARGET_NOT_REACHED";
    case Error::PermissionDenied: return "PERMISSION_DENIED";
    }
    return "INVALID";
}
bool isTerminal(TaskStatus s) {
    return s == TaskStatus::Completed || s == TaskStatus::Canceled || s == TaskStatus::Failed;
}
TransitionDecision decideTransition(TaskStatus from, TaskAction action, const TransitionConditions& c) {
    auto reject = [&](Error e) { return TransitionDecision{e, from, c.actualVersion}; };
    if (c.actualVersion == 0 || c.expectedVersion == 0 || c.actualVersion >= static_cast<Version>(std::numeric_limits<std::int64_t>::max()))
        return reject(Error::InvalidArgument);
    if (c.expectedVersion != c.actualVersion) return reject(Error::VersionConflict);
    TaskStatus next = from;
    bool legal = false;
    switch (action) {
    case TaskAction::Start: legal = from == TaskStatus::Queued; next = TaskStatus::Running; break;
    case TaskAction::Pause: legal = from == TaskStatus::Running; next = TaskStatus::Paused; break;
    case TaskAction::Resume: legal = from == TaskStatus::Paused; next = TaskStatus::Running; break;
    case TaskAction::Cancel:
        legal = from == TaskStatus::Queued || from == TaskStatus::Running || from == TaskStatus::Paused;
        next = TaskStatus::Canceled; break;
    case TaskAction::Complete: legal = from == TaskStatus::Running; next = TaskStatus::Completed; break;
    case TaskAction::Fail:
        legal = from == TaskStatus::Running || from == TaskStatus::Paused; next = TaskStatus::Failed; break;
    case TaskAction::RestartRecovery: legal = from == TaskStatus::Running; next = TaskStatus::Paused; break;
    }
    if (!legal) return reject(Error::InvalidState);
    if (action == TaskAction::Start || action == TaskAction::Resume) {
        if (!c.automaticMode) return reject(Error::WrongMode);
        if (c.blockingAlarm) return reject(Error::BlockingAlarm);
        if (c.otherActiveTask) return reject(Error::RobotBusy);
    }
    if (action == TaskAction::Complete && !c.targetReached) return reject(Error::TargetNotReached);
    return {Error::None, next, c.actualVersion + 1};
}
namespace {
bool positiveDimension(std::int32_t v) { return v > 0 && v <= 100000; }
std::uint64_t gridCapacity(const RecipeParameters& r, bool rotate) {
    if (!positiveDimension(r.boxLengthMm) || !positiveDimension(r.boxWidthMm) ||
        !positiveDimension(r.palletLengthMm) || !positiveDimension(r.palletWidthMm)) return 0;
    const auto length = rotate ? r.boxWidthMm : r.boxLengthMm;
    const auto width = rotate ? r.boxLengthMm : r.boxWidthMm;
    return std::uint64_t(r.palletLengthMm / length) * std::uint64_t(r.palletWidthMm / width);
}
}
GridLayout bestGridLayout(const RecipeParameters& r) {
    const auto normal = gridCapacity(r, false), rotated = gridCapacity(r, true);
    return rotated > normal ? GridLayout{rotated, true} : GridLayout{normal, false};
}
Error validateRecipe(const RecipeParameters& r) {
    if (!positiveDimension(r.boxLengthMm) || !positiveDimension(r.boxWidthMm) ||
        !positiveDimension(r.boxHeightMm) || !positiveDimension(r.palletLengthMm) ||
        !positiveDimension(r.palletWidthMm) || !positiveDimension(r.maxHeightMm) ||
        r.boxesPerLayer < 1 || r.boxesPerLayer > 1000000 || r.defaultLayers < 1 || r.defaultLayers > 10000 ||
        r.cycleMs < 10 || r.cycleMs > 600000 ||
        std::int64_t(r.defaultLayers) * r.boxHeightMm > r.maxHeightMm ||
        std::uint64_t(r.boxesPerLayer) > gridCapacity(r, r.rotateBoxes)) return Error::InvalidArgument;
    return Error::None;
}
Error validateTargets(const RecipeParameters& r, PalletTarget left, PalletTarget right) {
    if (validateRecipe(r) != Error::None || (!left.enabled && !right.enabled)) return Error::InvalidArgument;
    for (const auto side : {left, right}) {
        if (!side.enabled) { if (side.targetLayers != 0) return Error::InvalidArgument; }
        else if (side.targetLayers == 0 || side.targetLayers > 10000 ||
                 std::uint64_t(side.targetLayers) * std::uint64_t(r.boxHeightMm) > std::uint64_t(r.maxHeightMm))
            return Error::InvalidArgument;
    }
    return Error::None;
}
std::optional<PalletProgress> calculatePalletProgress(PalletTarget target, std::uint32_t bpl, std::uint64_t completed) {
    if (bpl == 0 || bpl > 1000000 || (!target.enabled && (target.targetLayers != 0 || completed != 0)) ||
        (target.enabled && (target.targetLayers == 0 || target.targetLayers > 10000))) return std::nullopt;
    PalletProgress p;
    p.enabled = target.enabled;
    if (!target.enabled) return p;
    p.targetBoxes = std::uint64_t(target.targetLayers) * bpl;
    if (completed > p.targetBoxes) return std::nullopt;
    p.completedBoxes = completed;
    p.completedLayers = static_cast<std::uint32_t>(completed / bpl);
    p.complete = completed == p.targetBoxes;
    p.currentLayer = p.complete ? 0 : p.completedLayers + 1;
    p.boxesInCurrentLayer = p.complete ? 0 : static_cast<std::uint32_t>(completed % bpl);
    return p;
}
std::optional<TaskProgress> calculateTaskProgress(const Task& task) {
    if (validateTargets(task.recipeSnapshot.parameters, task.left, task.right) != Error::None) return std::nullopt;
    const auto bpl = static_cast<std::uint32_t>(task.recipeSnapshot.parameters.boxesPerLayer);
    const auto left = calculatePalletProgress(task.left, bpl, task.leftBoxes);
    const auto right = calculatePalletProgress(task.right, bpl, task.rightBoxes);
    if (!left || !right) return std::nullopt;
    TaskProgress p;
    p.left = *left; p.right = *right;
    p.targetBoxes = left->targetBoxes + right->targetBoxes;
    p.completedBoxes = left->completedBoxes + right->completedBoxes;
    p.completedPallets = unsigned(left->complete) + unsigned(right->complete);
    p.percent = 100.0 * double(p.completedBoxes) / double(p.targetBoxes);
    p.complete = p.completedBoxes == p.targetBoxes;
    return p;
}
}
