#pragma once
#include "domain/models.h"
#include <array>
#include <optional>
#include <string>
#include <vector>
namespace palletizing::simulation {
enum class Phase { Idle, Picking, Lifting, Transferring, Placing, AwaitingCommit, Paused, Canceled, Completed, Fault };
const char* phaseName(Phase);
struct Axis {std::string id;domain::AxisKind kind;};
struct Configuration {std::string robotId;std::vector<Axis> axes;std::uint64_t seed=20261222;};
struct Placement {
    std::string robotId,taskId;
    std::uint64_t sequence=0,expectedVersion=0,sideBox=0;
    bool left=true,palletComplete=false;
    std::uint32_t layer=0,indexInLayer=0;
};
struct Input {
    std::optional<domain::Task> task;
    std::uint64_t effectiveMs=0,restoreMs=0;
    bool motionAllowed=true;
};
struct Frame {
    std::string robotId,taskId;
    Phase phase=Phase::Idle;
    std::vector<domain::AxisPosition> axes;
    std::array<double,3> tcp{0,-700,500};
    double speedMmPerSecond=0;
    std::uint64_t leftBoxes=0,rightBoxes=0;
    std::optional<Placement> pending;
};
struct Observation {bool ok=true;Frame frame;std::string error;};
class IRobotAdapter {
public:
    virtual ~IRobotAdapter()=default;
    virtual Observation observe(const Input&)=0;
    virtual const Frame& frame() const=0;
};
// Synthetic kinematic display only. Placement proposals require an authoritative commit.
class DeterministicAdapter final:public IRobotAdapter {
public:
    explicit DeterministicAdapter(Configuration);
    Observation observe(const Input&) override;
    const Frame& frame() const override{return frame_;}
private:
    Observation advance(const Input&);
    void pose(const domain::Task&);
    Configuration config_;
    Frame frame_;
    std::string taskId_;
    std::uint64_t lastMs_=0,phaseMs_=0,left_=0,right_=0;
    std::array<double,3> origin_{0,-700,500};
};
}
