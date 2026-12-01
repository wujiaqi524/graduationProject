#include "domain/models.h"
#include <QtTest>
#include <limits>
using namespace palletizing::domain;
class DomainTest : public QObject {
    Q_OBJECT
private slots:
    void transitionMatrix() {
        const TaskStatus states[]{TaskStatus::Queued, TaskStatus::Running, TaskStatus::Paused,
                                  TaskStatus::Completed, TaskStatus::Canceled, TaskStatus::Failed};
        const TaskAction actions[]{TaskAction::Start, TaskAction::Pause, TaskAction::Resume, TaskAction::Cancel,
                                   TaskAction::Complete, TaskAction::Fail, TaskAction::RestartRecovery};
        // Independent expected table from the baseline state diagram; -1 means rejection.
        const int expected[6][7]{{1,-1,-1,4,-1,-1,-1},{-1,2,-1,4,3,5,2},{-1,-1,1,4,-1,5,-1},
                                {-1,-1,-1,-1,-1,-1,-1},{-1,-1,-1,-1,-1,-1,-1},{-1,-1,-1,-1,-1,-1,-1}};
        TransitionConditions c; c.targetReached = true; c.actualVersion = c.expectedVersion = 7;
        for (int s = 0; s < 6; ++s) for (int a = 0; a < 7; ++a) {
            const auto result = decideTransition(states[s], actions[a], c);
            QCOMPARE(result.accepted(), expected[s][a] >= 0);
            QCOMPARE(result.next, expected[s][a] < 0 ? states[s] : states[expected[s][a]]);
            QCOMPARE(result.nextVersion, Version(expected[s][a] < 0 ? 7 : 8));
        }
    }
    void rejectionReasons() {
        TransitionConditions c; c.expectedVersion = 2;
        QCOMPARE(decideTransition(TaskStatus::Queued, TaskAction::Start,c).error, Error::VersionConflict);
        c.expectedVersion = 1; c.automaticMode = false;
        QCOMPARE(decideTransition(TaskStatus::Queued, TaskAction::Start,c).error, Error::WrongMode);
        c.automaticMode = true; c.blockingAlarm = true;
        QCOMPARE(decideTransition(TaskStatus::Paused, TaskAction::Resume,c).error, Error::BlockingAlarm);
        c.blockingAlarm = false; c.otherActiveTask = true;
        QCOMPARE(decideTransition(TaskStatus::Queued, TaskAction::Start,c).error, Error::RobotBusy);
        QCOMPARE(decideTransition(TaskStatus::Running, TaskAction::Complete,c).error, Error::TargetNotReached);
        c.actualVersion = c.expectedVersion = std::numeric_limits<Version>::max();
        QCOMPARE(decideTransition(TaskStatus::Running, TaskAction::Pause,c).error, Error::InvalidArgument);
        c.actualVersion = c.expectedVersion = 1;
        QCOMPARE(decideTransition(TaskStatus::Queued, static_cast<TaskAction>(999),c).error, Error::InvalidState);
    }
    void layoutAndBounds() {
        RecipeParameters r;
        QCOMPARE(validateRecipe(r), Error::None);
        QCOMPARE(bestGridLayout(r).capacity, std::uint64_t(9));
        r.palletLengthMm = r.palletWidthMm = 600;
        r.boxLengthMm = r.boxWidthMm = 400; r.boxesPerLayer = 2;
        QCOMPARE(validateRecipe(r), Error::InvalidArgument); // Area fits, grid does not.
        r = RecipeParameters{}; r.palletLengthMm = 1000; r.palletWidthMm = 1200;
        QCOMPARE(bestGridLayout(r).rotateBoxes, true);
        QCOMPARE(bestGridLayout(r).capacity, std::uint64_t(9));
        r.boxesPerLayer = 9; QCOMPARE(validateRecipe(r), Error::InvalidArgument);
        r.rotateBoxes = true; QCOMPARE(validateRecipe(r), Error::None);
        r.boxHeightMm = 0; QCOMPARE(validateRecipe(r), Error::InvalidArgument);
        r = RecipeParameters{}; r.defaultLayers = 11; QCOMPARE(validateRecipe(r), Error::InvalidArgument);
        r = RecipeParameters{}; r.boxLengthMm = std::numeric_limits<int>::max();
        QCOMPARE(validateRecipe(r), Error::InvalidArgument);
        r = RecipeParameters{};
        QCOMPARE(validateTargets(r,{false,0},{false,0}), Error::InvalidArgument);
        QCOMPARE(validateTargets(r,{false,1},{true,1}), Error::InvalidArgument);
        QCOMPARE(validateTargets(r,{false,0},{true,11}), Error::InvalidArgument);
    }
    void fiftyBoxExampleAndCompletion() {
        Task task; auto& r = task.recipeSnapshot.parameters;
        r.boxLengthMm = 300; r.boxWidthMm = 200; r.boxesPerLayer = 10;
        task.left = {true,3}; task.right = {true,2}; task.leftBoxes = 12; task.rightBoxes = 7;
        auto p = calculateTaskProgress(task); QVERIFY(p.has_value());
        QCOMPARE(p->targetBoxes, std::uint64_t(50)); QCOMPARE(p->completedBoxes,std::uint64_t(19));
        QCOMPARE(p->percent,38.0); QCOMPARE(p->completedPallets,0u);
        QCOMPARE(p->left.completedLayers,1u); QCOMPARE(p->left.currentLayer,2u);
        QCOMPARE(p->left.boxesInCurrentLayer,2u);
        task.status = TaskStatus::Canceled; QCOMPARE(calculateTaskProgress(task)->completedBoxes,std::uint64_t(19));
        task.leftBoxes = 30; p = calculateTaskProgress(task); QCOMPARE(p->completedPallets,1u);
        QCOMPARE(p->left.currentLayer,0u); QVERIFY(!p->complete);
        task.rightBoxes = 20; p = calculateTaskProgress(task);
        QCOMPARE(p->percent,100.0); QCOMPARE(p->completedPallets,2u); QVERIFY(p->complete);
        QCOMPARE(p->right.currentLayer,0u);
        task.rightBoxes = 21; QVERIFY(!calculateTaskProgress(task));
        task.right = {false,0}; task.rightBoxes = 0; p = calculateTaskProgress(task);
        QVERIFY(p && p->complete); QCOMPARE(p->completedPallets,1u); QVERIFY(!p->right.complete);
    }
    void permissions() {
        for (auto role : {Role::Admin,Role::Operator,Role::Viewer}) QVERIFY(isAuthorized(role,Permission::Read));
        QVERIFY(isAuthorized(Role::Admin,Permission::ManageUsers));
        QVERIFY(!isAuthorized(Role::Operator,Permission::ManageUsers));
        QVERIFY(isAuthorized(Role::Operator,Permission::ControlTask));
        QVERIFY(!isAuthorized(Role::Viewer,Permission::ControlTask));
        QVERIFY(!isAuthorized(Role::Viewer,Permission::AcknowledgeAlarm));
        QVERIFY(!isAuthorized(Role::Operator,Permission::InjectFault));
        QVERIFY(!isAuthorized(static_cast<Role>(999),Permission::Read));
        QVERIFY(!isAuthorized(Role::Admin,static_cast<Permission>(999)));
    }
};
QTEST_APPLESS_MAIN(DomainTest)
#include "domain_test.moc"
