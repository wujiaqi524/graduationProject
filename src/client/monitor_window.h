#pragma once
#include "palletizing/v1/robot.grpc.pb.h"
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
class MonitorWindow : public QMainWindow {
    Q_OBJECT
public:
    MonitorWindow(QString endpoint, QString database, QWidget* parent = nullptr);
    ~MonitorWindow() override;
    void connectToServer();
    bool hasDisplayedCapabilities() const;
signals:
    void connectionFinished(bool ok);
private:
    QString database_;
    QLineEdit* endpoint_;
    QLabel* status_;
    QLabel* version_;
    QTableWidget* robots_;
    QListWidget* features_;
    QPushButton* connect_;
    QFutureWatcher<CapabilityResult> watcher_;
};
}
