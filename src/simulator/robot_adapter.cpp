#include "simulator/robot_adapter.h"
#include <algorithm>
#include <cmath>
#include <set>
#include <stdexcept>
#include <utility>
namespace palletizing::simulation {
namespace {
bool id(const std::string& value,std::size_t maximum=128){if(value.empty()||value.size()>maximum)return false;for(unsigned char c:value)if(!((c>='A'&&c<='Z')||(c>='a'&&c<='z')||(c>='0'&&c<='9')||c=='_'||c=='-'||c=='.'||c==':'))return false;return true;}
Placement next(const domain::Task& task){
    const auto progress=domain::calculateTaskProgress(task);if(!progress||progress->complete)throw std::invalid_argument("Invalid simulation task");
    const bool leftAvailable=task.left.enabled&&!progress->left.complete,rightAvailable=task.right.enabled&&!progress->right.complete;
    Placement placement;placement.robotId=task.robotId;placement.taskId=task.taskId;placement.expectedVersion=task.version;placement.sequence=task.leftBoxes+task.rightBoxes+1;
    placement.left=leftAvailable&&(!rightAvailable||(placement.sequence%2==1));const auto completed=placement.left?task.leftBoxes:task.rightBoxes;const auto target=placement.left?progress->left.targetBoxes:progress->right.targetBoxes;const auto bpl=std::uint64_t(task.recipeSnapshot.parameters.boxesPerLayer);
    placement.sideBox=completed+1;placement.layer=std::uint32_t(completed/bpl+1);placement.indexInLayer=std::uint32_t(completed%bpl);placement.palletComplete=completed+1==target;return placement;
}
std::uint64_t seedFor(const Configuration& config){std::uint64_t seed=config.seed;for(unsigned char c:config.robotId)seed=seed*131+c;return seed;}
}
const char* phaseName(Phase phase){switch(phase){case Phase::Idle:return "IDLE";case Phase::Picking:return "PICKING";case Phase::Lifting:return "LIFTING";case Phase::Transferring:return "TRANSFERRING";case Phase::Placing:return "PLACING";case Phase::AwaitingCommit:return "AWAITING_COMMIT";case Phase::Paused:return "PAUSED";case Phase::Canceled:return "CANCELED";case Phase::Completed:return "COMPLETED";case Phase::Fault:return "FAULT";}return "FAULT";}
DeterministicAdapter::DeterministicAdapter(Configuration config):config_(std::move(config)){
    if(!id(config_.robotId)||config_.axes.empty()||config_.axes.size()>12)throw std::invalid_argument("Invalid simulated robot configuration");
    std::set<std::string> axes;for(const auto& axis:config_.axes)if(!id(axis.id,64)||!axes.insert(axis.id).second||(axis.kind!=domain::AxisKind::RotaryDegrees&&axis.kind!=domain::AxisKind::LinearMillimeters))throw std::invalid_argument("Invalid simulated axes");
    frame_.robotId=config_.robotId;for(const auto& axis:config_.axes)frame_.axes.push_back({axis.id,axis.kind,0});
}
Observation DeterministicAdapter::observe(const Input& input){
    auto candidate=*this;
    try{auto observed=candidate.advance(input);if(observed.ok)*this=std::move(candidate);return observed;}
    catch(const std::invalid_argument&){auto fault=frame_;fault.phase=Phase::Fault;fault.speedMmPerSecond=0;fault.pending.reset();return {false,std::move(fault),"Invalid simulation input or progress acknowledgment"};}
}
Observation DeterministicAdapter::advance(const Input& input){
    if(!input.task){taskId_.clear();frame_.taskId.clear();frame_.phase=Phase::Idle;frame_.speedMmPerSecond=0;frame_.pending.reset();left_=right_=phaseMs_=lastMs_=0;frame_.leftBoxes=frame_.rightBoxes=0;return {true,frame_,{}};}
    const auto& task=*input.task;
    switch(task.status){case domain::TaskStatus::Queued:case domain::TaskStatus::Running:case domain::TaskStatus::Paused:case domain::TaskStatus::Completed:case domain::TaskStatus::Canceled:case domain::TaskStatus::Failed:break;default:throw std::invalid_argument("Invalid task status");}
    const auto progress=domain::calculateTaskProgress(task);
    if(!id(task.taskId)||task.robotId!=config_.robotId||task.version==0||!progress||input.restoreMs>input.effectiveMs)throw std::invalid_argument("Invalid simulation task");
    if(taskId_!=task.taskId){taskId_=task.taskId;frame_.taskId=taskId_;frame_.pending.reset();left_=task.leftBoxes;right_=task.rightBoxes;lastMs_=input.restoreMs;phaseMs_=0;origin_={0,-700,500};frame_.tcp=origin_;}
    if(input.effectiveMs<lastMs_)throw std::invalid_argument("Simulation clock moved backwards");
    if(task.leftBoxes!=left_||task.rightBoxes!=right_){
        if(!frame_.pending)throw std::invalid_argument("Unexpected simulation acknowledgment");
        const auto proposal=*frame_.pending;
        if(task.leftBoxes!=left_+(proposal.left?1:0)||task.rightBoxes!=right_+(proposal.left?0:1))throw std::invalid_argument("Nonsequential simulation acknowledgment");
        origin_=frame_.tcp;left_=task.leftBoxes;right_=task.rightBoxes;phaseMs_=0;frame_.pending.reset();lastMs_=input.effectiveMs;
    }
    const auto delta=input.effectiveMs-lastMs_;lastMs_=input.effectiveMs;frame_.leftBoxes=left_;frame_.rightBoxes=right_;
    if(task.status==domain::TaskStatus::Canceled||task.status==domain::TaskStatus::Failed){frame_.phase=task.status==domain::TaskStatus::Canceled?Phase::Canceled:Phase::Fault;frame_.speedMmPerSecond=0;frame_.pending.reset();return {true,frame_,{}};}
    if(progress->complete){frame_.phase=Phase::Completed;frame_.speedMmPerSecond=0;frame_.pending.reset();return {true,frame_,{}};}
    if(task.status==domain::TaskStatus::Completed)throw std::invalid_argument("Incomplete completed task");
    if(task.status==domain::TaskStatus::Queued){frame_.phase=Phase::Idle;frame_.speedMmPerSecond=0;frame_.pending.reset();return {true,frame_,{}};}
    if(!input.motionAllowed){frame_.phase=Phase::Fault;frame_.speedMmPerSecond=0;return {true,frame_,{}};}
    const auto cycle=std::uint64_t(task.recipeSnapshot.parameters.cycleMs);
    if(!frame_.pending){phaseMs_+=std::min(delta,cycle-phaseMs_);pose(task);if(phaseMs_==cycle)frame_.pending=next(task);}
    if(frame_.pending)frame_.pending->expectedVersion=task.version;
    if(task.status==domain::TaskStatus::Paused){frame_.phase=Phase::Paused;frame_.speedMmPerSecond=0;}
    else if(frame_.pending){frame_.phase=Phase::AwaitingCommit;frame_.speedMmPerSecond=0;}
    return {true,frame_,{}};
}
void DeterministicAdapter::pose(const domain::Task& task){
    const auto proposal=next(task);const auto& recipe=task.recipeSnapshot.parameters;const auto length=recipe.rotateBoxes?recipe.boxWidthMm:recipe.boxLengthMm,width=recipe.rotateBoxes?recipe.boxLengthMm:recipe.boxWidthMm;
    const auto columns=std::uint32_t(recipe.palletLengthMm/length);const auto column=proposal.indexInLayer%columns,row=proposal.indexInLayer/columns;
    const double x=(proposal.left?-1.0:1.0)*(double(recipe.palletLengthMm)+500)+double(column*std::uint32_t(length))+double(length)/2;
    const double y=double(row*std::uint32_t(width))+double(width)/2;
    const double z=double(proposal.layer-1)*recipe.boxHeightMm+double(recipe.boxHeightMm)/2;
    const double clearance=double(recipe.maxHeightMm)+200;
    const std::array<std::array<double,3>,5> points{origin_,std::array<double,3>{0,-700,double(recipe.boxHeightMm)/2},std::array<double,3>{0,-700,clearance},std::array<double,3>{x,y,clearance},std::array<double,3>{x,y,z}};
    const auto cycle=std::uint64_t(recipe.cycleMs);const std::array<std::uint64_t,5> boundaries{0,cycle/5,cycle*2/5,cycle*4/5,cycle};std::size_t segment=0;while(segment<3&&phaseMs_>=boundaries[segment+1])++segment;
    const auto duration=boundaries[segment+1]-boundaries[segment];const double fraction=double(phaseMs_-boundaries[segment])/double(duration);double distance=0;
    for(std::size_t i=0;i<3;++i){const auto difference=points[segment+1][i]-points[segment][i];frame_.tcp[i]=points[segment][i]+difference*fraction;distance+=difference*difference;}
    frame_.speedMmPerSecond=std::sqrt(distance)*1000/double(duration);frame_.phase=static_cast<Phase>(int(Phase::Picking)+int(segment));
    auto seed=seedFor(config_);for(std::size_t i=0;i<frame_.axes.size();++i){seed=seed*6364136223846793005ULL+1442695040888963407ULL;auto& axis=frame_.axes[i];axis.position=axis.kind==domain::AxisKind::LinearMillimeters?frame_.tcp[i%3]:std::clamp(frame_.tcp[i%3]/50+double(int(seed%31)-15),-170.0,170.0);}
}
}
