#include "server/simulation_runtime.h"
#include "server/sql_helpers.h"
#include "server/history_query.h"
#include <QUuid>
#include <QSqlError>
#include <limits>
#include <memory>
#include <stdexcept>
#include <google/protobuf/util/json_util.h>
namespace palletizing {
namespace {
domain::Task taskModel(const v1::TaskSnapshot& value){
    domain::Task task;task.taskId=value.task_id();task.robotId=value.robot_id();task.version=value.version();
    switch(value.status()){
    case v1::TASK_STATUS_RUNNING:task.status=domain::TaskStatus::Running;break;
    case v1::TASK_STATUS_PAUSED:task.status=domain::TaskStatus::Paused;break;
    default:throw DatabaseFailure{};
    }
    const auto& p=value.recipe_snapshot().parameters();task.recipeSnapshot.recipeId=value.recipe_snapshot().recipe_id();task.recipeSnapshot.version=value.recipe_snapshot().version();
    task.recipeSnapshot.parameters={p.box_length_mm(),p.box_width_mm(),p.box_height_mm(),p.pallet_length_mm(),p.pallet_width_mm(),int(p.boxes_per_layer()),int(p.default_layers()),p.max_height_mm(),int(p.cycle_ms()),p.rotate_boxes()};
    task.left={value.left().target().enabled(),value.left().target().target_layers()};task.right={value.right().target().enabled(),value.right().target().target_layers()};task.leftBoxes=value.left().completed_boxes();task.rightBoxes=value.right().completed_boxes();return task;
}
v1::RobotMode mode(const QString& text){if(text=="AUTO")return v1::ROBOT_MODE_AUTO;if(text=="MANUAL")return v1::ROBOT_MODE_MANUAL;if(text=="MAINTENANCE")return v1::ROBOT_MODE_MAINTENANCE;throw DatabaseFailure{};}
v1::AlarmSeverity severity(const QString& text){if(text=="INFO")return v1::ALARM_SEVERITY_INFO;if(text=="WARNING")return v1::ALARM_SEVERITY_WARNING;if(text=="ERROR")return v1::ALARM_SEVERITY_ERROR;if(text=="CRITICAL")return v1::ALARM_SEVERITY_CRITICAL;throw DatabaseFailure{};}
RuntimeResult unavailable(){return RuntimeResult::failure(RuntimeCode::StorageFailure,"Simulation snapshot unavailable");}
}
SimulationRuntime::SimulationRuntime(DatabaseExecutor& db,AuthManager& auth,TaskCatalog& tasks,const RobotConfiguration& config,quint64 seed,bool commitPlacements):database_(db),auth_(auth),tasks_(tasks),commitPlacements_(commitPlacements){
    for(const auto& robot:config){simulation::Configuration c{robot.id.toStdString(),{},seed};for(const auto& axis:robot.axes)c.axes.push_back({axis.id.toStdString(),axis.kind=="ROTARY_DEG"?domain::AxisKind::RotaryDegrees:domain::AxisKind::LinearMillimeters});robots_.emplace(robot.id,RobotModel{robot,simulation::DeterministicAdapter(std::move(c)),0});}
}
RuntimeResult SimulationRuntime::initialize(){
    return database_.submit([this](QSqlDatabase& db){try{
        checkedQuery(db,"INSERT INTO bootstrap_settings(key,value) VALUES('server_id',?) ON CONFLICT(key) DO NOTHING",{QUuid::createUuid().toString(QUuid::WithoutBraces)});
        auto q=checkedQuery(db,"SELECT value FROM bootstrap_settings WHERE key='server_id'");if(!q.next()||QUuid(q.value(0).toString()).isNull())throw DatabaseFailure{};serverId_=q.value(0).toString();return RuntimeResult::success();
    }catch(const DatabaseFailure&){return unavailable();}}).get();
}
v1::RobotSnapshot SimulationRuntime::observe(QSqlDatabase& db,RobotModel& model,qint64 utc,qint64 steady){
    if(serverId_.isEmpty()||utc<0||steady<0||model.sequence==quint64(std::numeric_limits<qint64>::max()))throw DatabaseFailure{};
    v1::RobotSnapshot snapshot;auto q=checkedQuery(db,"SELECT name,group_name,mode,version,substr(CAST(axis_config_json AS BLOB),1,4097),simulated FROM robots WHERE robot_id=?",{model.config.id});
    if(!q.next()||q.value(3).toLongLong()<1||q.value(4).toByteArray()!=encodedAxes(model.config).toUtf8()||q.value(5).toInt()!=1||!validRobotText(q.value(0).toString())||!validRobotText(q.value(1).toString(),true))throw DatabaseFailure{};
    auto* robot=snapshot.mutable_robot();robot->set_robot_id(model.config.id.toStdString());robot->set_name(q.value(0).toString().toStdString());robot->set_group(q.value(1).toString().toStdString());robot->set_mode(mode(q.value(2).toString()));robot->set_axis_count(unsigned(model.config.axes.size()));robot->set_simulated(true);robot->set_version(q.value(3).toULongLong());
    simulation::Input input;input.motionAllowed=robot->mode()==v1::ROBOT_MODE_AUTO;
    auto alarms=checkedQuery(db,"SELECT substr(CAST(alarm_id AS BLOB),1,129),substr(CAST(task_id AS BLOB),1,129),substr(CAST(code AS BLOB),1,129),severity,blocking,occurred_at_ms,acknowledged_at_ms,substr(CAST(acknowledged_by AS BLOB),1,129),version FROM alarms WHERE robot_id=? AND recovered_at_ms IS NULL ORDER BY occurred_at_ms,alarm_id LIMIT 65",{model.config.id});
    while(alarms.next()){
        if(snapshot.active_alarms_size()==64||!validHistoryId(alarms.value(0).toByteArray().toStdString(),false)||!validHistoryId(alarms.value(1).toByteArray().toStdString())||!validHistoryId(alarms.value(2).toByteArray().toStdString(),false)||!validHistoryId(alarms.value(7).toByteArray().toStdString())||alarms.value(5).toLongLong()<0||alarms.value(8).toLongLong()<1)throw DatabaseFailure{};
        auto* a=snapshot.add_active_alarms();a->set_alarm_id(alarms.value(0).toByteArray().toStdString());a->set_robot_id(robot->robot_id());a->set_task_id(alarms.value(1).toByteArray().toStdString());a->set_code(alarms.value(2).toByteArray().toStdString());a->set_severity(severity(alarms.value(3).toString()));a->set_blocking(alarms.value(4).toBool());a->set_occurred_at_utc_ms(alarms.value(5).toLongLong());a->set_version(alarms.value(8).toULongLong());if(!alarms.value(6).isNull()){a->set_acknowledged_at_utc_ms(alarms.value(6).toLongLong());a->set_acknowledged_by(alarms.value(7).toByteArray().toStdString());}if(a->blocking())input.motionAllowed=false;
    }
    if(alarms.lastError().isValid())throw DatabaseFailure{};
    auto active=checkedQuery(db,"SELECT task_id FROM tasks WHERE robot_id=? AND status IN ('RUNNING','PAUSED')",{model.config.id});
    if(active.next()){
        auto task=TaskCatalog::snapshotInTransaction(db,active.value(0).toString().toStdString(),utc);if(active.next())throw DatabaseFailure{};
        input.task=taskModel(task);input.restoreMs=input.effectiveMs=task.effective_run_ms();
        if(task.status()==v1::TASK_STATUS_RUNNING){
            auto segment=checkedQuery(db,"SELECT boot_id,started_steady_ms,duration_ms FROM task_run_segments WHERE task_id=? AND ended_at_ms IS NULL",{QString::fromStdString(task.task_id())});
            if(!segment.next()||segment.value(0).toString()!=tasks_.bootId()||segment.value(1).isNull()||segment.value(1).toLongLong()<0||segment.value(1).toLongLong()>steady||segment.value(2).toLongLong()<0)throw DatabaseFailure{};
            const auto elapsed=quint64(steady-segment.value(1).toLongLong()),checkpoint=segment.value(2).toULongLong();
            if(elapsed<checkpoint||input.effectiveMs<checkpoint||elapsed-checkpoint>quint64(std::numeric_limits<qint64>::max())-input.effectiveMs)throw DatabaseFailure{};
            input.effectiveMs+=elapsed-checkpoint;
        }
        task.set_effective_run_ms(input.effectiveMs);*snapshot.mutable_active_task()=std::move(task);
    }
    if(active.lastError().isValid())throw DatabaseFailure{};
    const auto observed=model.adapter.observe(input);if(!observed.ok)throw DatabaseFailure{};
    const auto& frame=observed.frame;
    auto state=v1::ROBOT_STATE_IDLE;
    if(!input.motionAllowed)state=v1::ROBOT_STATE_FAULT;
    else if(input.task)state=input.task->status==domain::TaskStatus::Paused?v1::ROBOT_STATE_PAUSED:v1::ROBOT_STATE_RUNNING;
    snapshot.set_state(state);snapshot.set_speed_mm_per_s(frame.speedMmPerSecond);
    for(const auto& axis:frame.axes){auto* a=snapshot.add_axes();a->set_axis_id(axis.axisId);a->set_kind(axis.kind==domain::AxisKind::RotaryDegrees?v1::AXIS_KIND_ROTARY_DEG:v1::AXIS_KIND_LINEAR_MM);a->set_position(axis.position);}
    auto events=checkedQuery(db,"SELECT coalesce(max(event_seq),0) FROM business_events WHERE robot_id=?",{model.config.id});if(!events.next()||events.value(0).toLongLong()<0)throw DatabaseFailure{};
    snapshot.set_event_seq(events.value(0).toULongLong());snapshot.set_sample_seq(++model.sequence);snapshot.set_sampled_at_utc_ms(utc);snapshot.set_boot_id(tasks_.bootId().toStdString());snapshot.set_server_id(serverId_.toStdString());if(snapshot.ByteSizeLong()>512*1024)throw DatabaseFailure{};return snapshot;
}
RuntimeResult SimulationRuntime::poll(){
    // Candidate models live outside Work so publication can occur on the actor after COMMIT.
    auto candidate=std::make_shared<decltype(robots_)>();
    return database_.submit([this,candidate](QSqlDatabase& db){try{
        *candidate=robots_;const auto utc=tasks_.utcNow(),steady=tasks_.steadyNow();
        for(auto& pair:*candidate) {
            auto snapshot=observe(db,pair.second,utc,steady);
            if(commitPlacements_) {
                std::string json;
                google::protobuf::util::JsonPrintOptions options; options.preserve_proto_field_names=true;
                if(!google::protobuf::util::MessageToJsonString(snapshot,&json,options).ok()||json.size()>16384)throw DatabaseFailure{};
                QVariantList telemetryValues{QVariant(pair.first),QVariant(QString::fromStdString(snapshot.boot_id())),QVariant::fromValue<qlonglong>(qint64(snapshot.sample_seq())),QVariant::fromValue<qlonglong>(utc)};
                telemetryValues.push_back(snapshot.has_active_task()?QVariant(QString::fromStdString(snapshot.active_task().task_id())):QVariant());
                telemetryValues.push_back(QString::fromStdString(json));
                checkedQuery(db,"INSERT INTO telemetry_samples(robot_id,boot_id,sample_seq,sampled_at_ms,task_id,state_payload_json) VALUES(?,?,?,?,?,json(?))",telemetryValues);
            }
            const auto pending=pair.second.adapter.frame().pending;
            if(commitPlacements_&&snapshot.has_active_task()&&snapshot.active_task().status()==v1::TASK_STATUS_RUNNING) {
                if(pending&&snapshot.state()==v1::ROBOT_STATE_RUNNING) {
                    const auto placed=tasks_.placeInTransaction(db,*pending,tasks_.bootId(),utc,steady);
                    if(!placed.ok())return RuntimeResult::failure(RuntimeCode::StorageFailure,"Placement transaction rejected");
                    // Re-read SQL authority within this transaction; publish this acknowledgment only after COMMIT.
                    observe(db,pair.second,utc,steady);
                } else tasks_.checkpointInTransaction(db,snapshot.active_task().task_id(),utc,steady);
            }
        }
        return RuntimeResult::success();
    }catch(const DatabaseFailure&){return unavailable();}},DatabaseWorkMode::WriteTransaction,[this,candidate]() noexcept {robots_.swap(*candidate);}).get();
}
AuthResult SimulationRuntime::snapshot(const RpcIdentity& identity,const v1::GetRobotSnapshotRequest& request){
    return auth_.queryAuthorized(identity,"/palletizing.v1.RobotService/GetRobotSnapshot",[this,request](QSqlDatabase& db,const v1::UserInfo&,qint64){
        if(!validRobotId(QString::fromStdString(request.robot_id())))return AuthResult{grpc::StatusCode::INVALID_ARGUMENT,v1::BUSINESS_CODE_INVALID_ARGUMENT,"Invalid robot identity",{},{},0};
        const auto found=robots_.find(QString::fromStdString(request.robot_id()));if(found==robots_.end())return AuthResult{grpc::StatusCode::NOT_FOUND,v1::BUSINESS_CODE_NOT_FOUND,"Active robot not found",{},{},0};
        try{auto candidate=found->second;const auto value=observe(db,candidate,tasks_.utcNow(),tasks_.steadyNow());found->second=std::move(candidate);return AuthResult{grpc::StatusCode::OK,v1::BUSINESS_CODE_OK,{},QByteArray::fromStdString(value.SerializeAsString()),{},0};}
        catch(const DatabaseFailure&){return AuthResult{grpc::StatusCode::UNAVAILABLE,v1::BUSINESS_CODE_STORAGE_FAILURE,"Simulation snapshot unavailable",{},{},0};}
    });
}
}
