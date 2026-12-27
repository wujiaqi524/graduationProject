#pragma once
#include "palletizing/v1/robot.grpc.pb.h"
#include "palletizing/v1/management.grpc.pb.h"
#include <QFutureWatcher>
#include <QMainWindow>
#include <vector>
class QLineEdit;
class QLabel;
class QTableWidget;
class QListWidget;
class QTimer;
class QLineSeries;
class QPushButton;
namespace palletizing {
struct CapabilityResult {
    bool ok = false;
    QString error;
    v1::GetCapabilitiesResponse response;
};
struct LoginResult { bool ok=false; QString error; v1::LoginResponse response; v1::RobotSnapshot snapshot; };
struct AlarmResult { bool ok=false; QString error; v1::ListAlarmsResponse response; };
struct TelemetryResult { bool ok=false; QString error; v1::QueryTelemetryResponse telemetry; v1::ProductionStatistics statistics; };
struct SubscriptionResult { bool ok=false; QString error; v1::RobotStreamMessage message; };
struct ExportResult { bool ok=false; QString error; int rows=0; QString path; };
struct TaskListResult { bool ok=false; QString error; v1::ListTasksResponse response; };
struct CommandResult { bool ok=false; QString error; v1::ExecuteTaskCommandResponse response; };
class MonitorWindow : public QMainWindow {
    Q_OBJECT
public:
    MonitorWindow(QString endpoint, QString database, QWidget* parent = nullptr);
    ~MonitorWindow() override;
    void connectToServer();
    void login();
    void refreshAlarms();
    void refreshTelemetry();
    void subscribeSnapshot();
    void exportProduction();
    void exportTasks();
    void exportAlarms();
    void refreshTasks();
    void commandTask(v1::TaskCommand command);
    bool hasDisplayedCapabilities() const;
signals:
    void connectionFinished(bool ok);
private:
    QString database_;
    QLineEdit* endpoint_;
    QLineEdit* username_;
    QLineEdit* password_;
    QLabel* status_;
    QLabel* version_;
    QTableWidget* robots_;
    QTableWidget* alarmsTable_;
    QTableWidget* telemetryTable_;
    QTableWidget* tasksTable_;
    QLineSeries* trendSeries_;
    QListWidget* features_;
    QPushButton* connect_;
    QPushButton* login_;
    QPushButton* alarms_;
    QPushButton* telemetry_;
    QPushButton* subscribe_;
    QPushButton* export_;
    QPushButton* tasks_;
    QPushButton* exportTasks_;
    QPushButton* exportAlarms_;
    QPushButton* startTask_;
    QPushButton* pauseTask_;
    QPushButton* resumeTask_;
    QPushButton* cancelTask_;
    QString sessionToken_;
    QFutureWatcher<CapabilityResult> watcher_;
    QFutureWatcher<LoginResult> loginWatcher_;
    QFutureWatcher<AlarmResult> alarmWatcher_;
    QFutureWatcher<TelemetryResult> telemetryWatcher_;
    QFutureWatcher<SubscriptionResult> subscriptionWatcher_;
    QFutureWatcher<ExportResult> exportWatcher_;
    QFutureWatcher<TaskListResult> taskWatcher_;
    QFutureWatcher<CommandResult> commandWatcher_;
    std::vector<v1::TaskSnapshot> taskSnapshots_;
    QTimer* subscriptionTimer_;
};
}
