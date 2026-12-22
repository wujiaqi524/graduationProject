#include "simulator/robot_adapter.h"
#include <QtTest>
#include <cmath>
#include <limits>
using namespace palletizing;
namespace {
simulation::Configuration config(const std::string& id="r1",std::uint64_t seed=20261222){return {id,{{"x",domain::AxisKind::LinearMillimeters},{"j2",domain::AxisKind::RotaryDegrees},{"z",domain::AxisKind::LinearMillimeters}},seed};}
domain::Task task(const std::string& robot="r1"){domain::Task t;t.taskId="task-"+robot;t.robotId=robot;t.status=domain::TaskStatus::Running;t.recipeSnapshot.parameters.boxesPerLayer=5;t.recipeSnapshot.parameters.cycleMs=100;t.left={true,4};t.right={true,6};return t;}
void ack(simulation::Input& in,const simulation::Placement& placement){if(placement.left)++in.task->leftBoxes;else ++in.task->rightBoxes;++in.task->version;}
}
class SimulatorTest:public QObject {
    Q_OBJECT
private slots:
    void fiftyBoxesAndDeterministicReplay(){
        simulation::DeterministicAdapter a(config()),b(config());simulation::Input in;in.task=task();std::string order;
        for(unsigned box=1;box<=50;++box){
            for(unsigned tick=0;tick<=10;++tick){auto fa=a.observe(in),fb=b.observe(in);QVERIFY(fa.ok&&fb.ok);QCOMPARE(int(fa.frame.phase),int(fb.frame.phase));QCOMPARE(fa.frame.tcp,fb.frame.tcp);for(unsigned i=0;i<fa.frame.axes.size();++i)QCOMPARE(fa.frame.axes[i].position,fb.frame.axes[i].position);if(tick<10)in.effectiveMs+=10;}
            const auto frame=a.frame();QVERIFY(frame.pending.has_value());QCOMPARE(frame.pending->sequence,std::uint64_t(box));QCOMPARE(frame.leftBoxes+frame.rightBoxes,std::uint64_t(box-1));QCOMPARE(frame.speedMmPerSecond,0.0);order+=frame.pending->left?'L':'R';ack(in,*frame.pending);QVERIFY(a.observe(in).ok);QVERIFY(b.observe(in).ok);
        }
        std::string expected;for(int i=0;i<20;++i)expected+="LR";expected+=std::string(10,'R');QCOMPARE(order,expected);QCOMPARE(a.frame().leftBoxes,std::uint64_t(20));QCOMPARE(a.frame().rightBoxes,std::uint64_t(30));QCOMPARE(int(a.frame().phase),int(simulation::Phase::Completed));QVERIFY(!a.frame().pending);in.task->status=domain::TaskStatus::Completed;QVERIFY(a.observe(in).ok);
    }
    void stagesPauseResumeCancelAndIsolation(){
        simulation::DeterministicAdapter a(config()),b(config("r2"));simulation::Input x,y;x.task=task();y.task=task("r2");QVERIFY(a.observe(x).ok);QVERIFY(b.observe(y).ok);
        for(const auto& [time,phase]:{std::pair<unsigned,simulation::Phase>{10,simulation::Phase::Picking},{20,simulation::Phase::Lifting},{40,simulation::Phase::Transferring},{80,simulation::Phase::Placing}}){x.effectiveMs=time;auto observed=a.observe(x);QVERIFY(observed.ok);QCOMPARE(int(observed.frame.phase),int(phase));QVERIFY(observed.frame.speedMmPerSecond>0);}
        x.task->status=domain::TaskStatus::Paused;++x.task->version;const auto pose=a.observe(x).frame.tcp;for(int i=0;i<100;++i){QCOMPARE(a.observe(x).frame.tcp,pose);QCOMPARE(a.frame().speedMmPerSecond,0.0);QVERIFY(!a.frame().pending);y.effectiveMs+=10;QVERIFY(b.observe(y).ok);}QVERIFY(b.frame().pending);QCOMPARE(b.frame().leftBoxes,std::uint64_t(0));
        x.task->status=domain::TaskStatus::Running;++x.task->version;x.effectiveMs=100;QVERIFY(a.observe(x).frame.pending);const auto finalPose=a.frame().tcp;x.task->status=domain::TaskStatus::Canceled;++x.task->version;QVERIFY(a.observe(x).ok);x.effectiveMs=1000000;const auto ended=a.observe(x);QVERIFY(ended.ok);QCOMPARE(ended.frame.tcp,finalPose);QCOMPARE(int(ended.frame.phase),int(simulation::Phase::Canceled));QVERIFY(!ended.frame.pending);QVERIFY(b.frame().pending);
    }
    void pendingCommitClockAndBadAck(){
        simulation::DeterministicAdapter a(config());simulation::Input in;in.task=task();QVERIFY(a.observe(in).ok);in.effectiveMs=1000000;const auto frame=a.observe(in);QVERIFY(frame.ok&&frame.frame.pending);QCOMPARE(frame.frame.pending->sequence,std::uint64_t(1));const auto pose=frame.frame.tcp;in.effectiveMs+=10000;QCOMPARE(a.observe(in).frame.tcp,pose);QCOMPARE(a.frame().leftBoxes,std::uint64_t(0));
        auto bad=in;bad.task->rightBoxes=1;QVERIFY(!a.observe(bad).ok);QVERIFY(a.frame().pending);bad=in;bad.effectiveMs=0;QVERIFY(!a.observe(bad).ok);QCOMPARE(a.frame().tcp,pose);ack(in,*a.frame().pending);QVERIFY(a.observe(in).ok);QVERIFY(!a.frame().pending);QCOMPARE(a.frame().leftBoxes,std::uint64_t(1));in.effectiveMs+=99;QVERIFY(!a.observe(in).frame.pending);in.effectiveMs+=1;QVERIFY(a.observe(in).frame.pending);
    }
    void disabledSideRotationHeightAndSeed(){
        simulation::Input in;in.task=task();in.task->left={false,0};in.task->right={true,2};auto& p=in.task->recipeSnapshot.parameters;p.boxLengthMm=700;p.boxWidthMm=300;p.palletLengthMm=1200;p.palletWidthMm=1000;p.boxesPerLayer=3;p.rotateBoxes=true;
        simulation::DeterministicAdapter a(config()),b(config("r1",123));QVERIFY(a.observe(in).ok);QVERIFY(b.observe(in).ok);in.effectiveMs=100;const auto frame=a.observe(in);QVERIFY(frame.ok&&frame.frame.pending&&!frame.frame.pending->left);QCOMPARE(frame.frame.tcp[0],1850.0);QCOMPARE(frame.frame.tcp[1],350.0);QCOMPARE(frame.frame.tcp[2],100.0);QVERIFY(b.observe(in).ok);QCOMPARE(a.frame().tcp,b.frame().tcp);QVERIFY(a.frame().axes[1].position!=b.frame().axes[1].position);
        for(int i=0;i<3;++i){ack(in,*a.frame().pending);QVERIFY(a.observe(in).ok);in.effectiveMs+=100;QVERIFY(a.observe(in).frame.pending);}QCOMPARE(a.frame().pending->layer,std::uint32_t(2));QCOMPARE(a.frame().tcp[2],300.0);
    }
    void restoreGatesAnd64Bit(){
        simulation::Input in;in.task=task();auto& t=*in.task;auto& p=t.recipeSnapshot.parameters;p.boxLengthMm=p.boxWidthMm=p.boxHeightMm=1;p.palletLengthMm=p.palletWidthMm=1000;p.boxesPerLayer=1000000;p.maxHeightMm=10000;t.left={true,10000};t.right={false,0};t.leftBoxes=9999999999ULL;in.restoreMs=in.effectiveMs=900000000000ULL;
        simulation::DeterministicAdapter a(config());QVERIFY(a.observe(in).ok);QVERIFY(!a.frame().pending);in.effectiveMs+=50;QVERIFY(a.observe(in).ok);const auto pose=a.frame().tcp;in.motionAllowed=false;in.effectiveMs+=1000000;QVERIFY(a.observe(in).ok);QCOMPARE(a.frame().tcp,pose);QCOMPARE(a.frame().speedMmPerSecond,0.0);in.motionAllowed=true;QVERIFY(a.observe(in).ok);in.effectiveMs+=50;QVERIFY(a.observe(in).frame.pending);QCOMPARE(a.frame().pending->sequence,10000000000ULL);QCOMPARE(a.frame().pending->layer,std::uint32_t(10000));QVERIFY(a.frame().pending->palletComplete);ack(in,*a.frame().pending);QVERIFY(a.observe(in).ok);QCOMPARE(a.frame().leftBoxes,10000000000ULL);QCOMPARE(int(a.frame().phase),int(simulation::Phase::Completed));
    }
    void invalidInputAndConfiguration(){
        auto c=config();c.axes.clear();QVERIFY_THROWS_EXCEPTION(std::invalid_argument,simulation::DeterministicAdapter{c});c=config();c.axes.push_back(c.axes[0]);QVERIFY_THROWS_EXCEPTION(std::invalid_argument,simulation::DeterministicAdapter{c});c=config();c.robotId="r1\n";QVERIFY_THROWS_EXCEPTION(std::invalid_argument,simulation::DeterministicAdapter{c});
        simulation::DeterministicAdapter a(config());simulation::Input in;in.task=task();in.task->recipeSnapshot.parameters.cycleMs=0;QVERIFY(!a.observe(in).ok);in.task=task();in.task->robotId="other";QVERIFY(!a.observe(in).ok);in.task=task();in.restoreMs=1;QVERIFY(!a.observe(in).ok);in.restoreMs=0;in.task->status=domain::TaskStatus::Completed;QVERIFY(!a.observe(in).ok);in.task=task();in.task->status=static_cast<domain::TaskStatus>(999);QVERIFY(!a.observe(in).ok);in.task.reset();QVERIFY(a.observe(in).ok);QCOMPARE(int(a.frame().phase),int(simulation::Phase::Idle));
    }
};
QTEST_GUILESS_MAIN(SimulatorTest)
#include "simulator_test.moc"
