#pragma once
#include "palletizing/v1/robot.grpc.pb.h"
#include "palletizing/v1/management.grpc.pb.h"
#include <QFutureWatcher>
#include <QMainWindow>
class QLineEdit;
class QLabel;
class QTableWidget;
class QListWidget;
class QPushButton;
namespace palletizing {
struct CapabilityResult {
    bool ok = false;
    QString error;
    v1::GetCapabilitiesResponse response;
};
struct LoginResult { bool ok=false; QString error; v1::LoginResponse response; v1::RobotSnapshot snapshot; };
struct AlarmResult { bool ok=false; QString error; v1::ListAlarmsResponse response; };
class MonitorWindow : public QMainWindow {
    Q_OBJECT
public:
    MonitorWindow(QString endpoint, QString database, QWidget* parent = nullptr);
    ~MonitorWindow() override;
    void connectToServer();
    void login();
    void refreshAlarms();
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
    QListWidget* features_;
    QPushButton* connect_;
    QPushButton* login_;
    QPushButton* alarms_;
    QString sessionToken_;
    QFutureWatcher<CapabilityResult> watcher_;
    QFutureWatcher<LoginResult> loginWatcher_;
    QFutureWatcher<AlarmResult> alarmWatcher_;
};
}
