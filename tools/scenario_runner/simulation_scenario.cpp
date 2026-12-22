#include "simulator/robot_adapter.h"
#include <QCoreApplication>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>
#include <QTimer>
#include <cmath>
#include <iostream>
#include <map>
#include <stdexcept>
using namespace palletizing;
namespace {
void require(bool ok){if(!ok)throw std::invalid_argument("Invalid bounded simulation scenario");}
void fields(const QJsonObject& o,const QSet<QString>& keys){for(auto i=o.begin();i!=o.end();++i)require(keys.contains(i.key()));}
int number(const QJsonObject& o,const char* key,int minimum,int maximum){const auto v=o[key].toDouble(-1);require(o[key].isDouble()&&std::isfinite(v)&&v==std::floor(v)&&v>=minimum&&v<=maximum);return int(v);}
struct Runner {
    simulation::DeterministicAdapter adapter;
    simulation::Input input;
    std::map<int,domain::TaskStatus> commands;
    QJsonArray placements;
    std::string order;
};
}
int main(int argc,char** argv){
    QCoreApplication app(argc,argv);if(argc!=2){std::cerr<<"Usage: simulation_scenario scenario.json (in-memory dry run only)\n";return 2;}
    try{
        QFile file(QString::fromLocal8Bit(argv[1]));require(file.open(QIODevice::ReadOnly)&&file.size()<=65536);const auto document=QJsonDocument::fromJson(file.readAll());require(document.isObject());const auto root=document.object();fields(root,{"schema","seed","tick_ms","ticks","robots"});require(number(root,"schema",1,1)==1);
        bool valid=false;const auto seed=root["seed"].toString().toULongLong(&valid);require(root["seed"].isString()&&valid&&QString::number(seed)==root["seed"].toString());const auto tickMs=number(root,"tick_ms",10,1000),ticks=number(root,"ticks",1,20000);require(root["robots"].isArray());const auto array=root["robots"].toArray();require(array.size()>=2&&array.size()<=32);QSet<QString> ids;std::vector<Runner> runners;
        for(const auto& value:array){
            require(value.isObject());const auto o=value.toObject();fields(o,{"robot_id","axes","cycle_ms","boxes_per_layer","left_layers","right_layers","commands"});require(o["robot_id"].isString()&&o["robot_id"].toString().size()<=64);const auto id=o["robot_id"].toString();require(!ids.contains(id));ids.insert(id);simulation::Configuration configuration{id.toStdString(),{},seed};require(o["axes"].isArray());for(const auto& av:o["axes"].toArray()){require(av.isObject());const auto axis=av.toObject();fields(axis,{"axis_id","kind"});require(axis["axis_id"].isString()&&axis["kind"].isString());const auto kind=axis["kind"].toString();require(kind=="ROTARY_DEG"||kind=="LINEAR_MM");configuration.axes.push_back({axis["axis_id"].toString().toStdString(),kind=="ROTARY_DEG"?domain::AxisKind::RotaryDegrees:domain::AxisKind::LinearMillimeters});}
            Runner runner{simulation::DeterministicAdapter(configuration),{}, {},{}, {}};domain::Task task;task.taskId="scenario-"+configuration.robotId;task.robotId=configuration.robotId;task.status=domain::TaskStatus::Running;task.recipeSnapshot.parameters.cycleMs=number(o,"cycle_ms",10,600000);task.recipeSnapshot.parameters.boxesPerLayer=number(o,"boxes_per_layer",1,9);const auto left=number(o,"left_layers",0,10),right=number(o,"right_layers",0,10);task.left={left>0,unsigned(left)};task.right={right>0,unsigned(right)};require(domain::calculateTaskProgress(task).has_value());runner.input.task=task;
            if(o.contains("commands")){require(o["commands"].isArray()&&o["commands"].toArray().size()<=32);for(const auto& cv:o["commands"].toArray()){require(cv.isObject());const auto c=cv.toObject();fields(c,{"tick","action"});const auto tick=number(c,"tick",1,ticks);const auto action=c["action"].toString();require(c["action"].isString()&&(action=="PAUSE"||action=="RESUME"||action=="CANCEL"));require(runner.commands.emplace(tick,action=="PAUSE"?domain::TaskStatus::Paused:action=="RESUME"?domain::TaskStatus::Running:domain::TaskStatus::Canceled).second);}}
            require(runner.adapter.observe(runner.input).ok);runners.push_back(std::move(runner));
        }
        QTimer timer;timer.setTimerType(Qt::PreciseTimer);int tick=0;int failure=0;
        QObject::connect(&timer,&QTimer::timeout,&app,[&]{try{
            ++tick;for(auto& r:runners){auto& task=*r.input.task;const auto command=r.commands.find(tick);if(command!=r.commands.end()){
                const auto target=command->second;require((target==domain::TaskStatus::Paused&&task.status==domain::TaskStatus::Running)||(target==domain::TaskStatus::Running&&task.status==domain::TaskStatus::Paused)||(target==domain::TaskStatus::Canceled&&!domain::isTerminal(task.status)));task.status=target;++task.version;
            }
            if(task.status==domain::TaskStatus::Running)r.input.effectiveMs+=unsigned(tickMs);
            const auto observed=r.adapter.observe(r.input);require(observed.ok);
            // Explicit in-memory sink, never a database production callback.
            if(observed.frame.pending&&task.status==domain::TaskStatus::Running){const auto& p=*observed.frame.pending;require(r.placements.size()<10000);r.placements.append(QJsonObject{{"sequence",QString::number(p.sequence)},{"side",p.left?"LEFT":"RIGHT"},{"layer",int(p.layer)},{"index_in_layer",int(p.indexInLayer)},{"pallet_complete",p.palletComplete}});r.order+=p.left?'L':'R';if(p.left)++task.leftBoxes;else ++task.rightBoxes;++task.version;if(domain::calculateTaskProgress(task)->complete)task.status=domain::TaskStatus::Completed;require(r.adapter.observe(r.input).ok);}
            }
            if(tick==ticks){timer.stop();app.quit();}
        }catch(...){failure=1;timer.stop();app.quit();}});
        timer.start(tickMs);app.exec();require(!failure);QJsonArray result;
        for(const auto& r:runners){const auto& t=*r.input.task;QJsonArray axes;for(const auto& a:r.adapter.frame().axes)axes.append(QJsonObject{{"axis_id",QString::fromStdString(a.axisId)},{"kind",a.kind==domain::AxisKind::RotaryDegrees?"ROTARY_DEG":"LINEAR_MM"},{"position",a.position}});result.append(QJsonObject{{"robot_id",QString::fromStdString(t.robotId)},{"status",domain::statusName(t.status)},{"phase",simulation::phaseName(r.adapter.frame().phase)},{"left_boxes",QString::number(t.leftBoxes)},{"right_boxes",QString::number(t.rightBoxes)},{"effective_ms",QString::number(r.input.effectiveMs)},{"order",QString::fromStdString(r.order)},{"axes",axes},{"placements",r.placements}});}
        std::cout<<QJsonDocument(QJsonObject{{"mode","in_memory_dry_run"},{"database_writes",false},{"clock","QTimer fixed logical steps; scheduling jitter does not change logical time"},{"seed",QString::number(seed)},{"tick_ms",tickMs},{"ticks",ticks},{"robots",result}}).toJson(QJsonDocument::Compact).constData()<<std::endl;return 0;
    }catch(...){std::cerr<<"Simulation scenario rejected or failed; no database writes\n";return 2;}
}
