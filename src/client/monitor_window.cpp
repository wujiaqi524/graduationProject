#include "client/monitor_window.h"
#include "common/sqlite_store.h"
#include <grpcpp/grpcpp.h>
#include <QChart>
#include <QChartView>
#include <QHeaderView>
#include <QLabel>
#include <QListWidget>
#include <QLineEdit>
#include <QLineSeries>
#include <QPainter>
#include <QPushButton>
#include <QTableWidget>
#include <QVBoxLayout>
#include <QtConcurrent/QtConcurrentRun>
#include <chrono>
namespace palletizing {
MonitorWindow::MonitorWindow(QString endpoint, QString database, QWidget* parent)
    : QMainWindow(parent), database_(std::move(database)) {
    setWindowTitle(QStringLiteral("码垛机器人监控与远程任务管理 · 开发验证 0.1"));
    resize(1040, 720);
    auto* central = new QWidget(this); auto* layout = new QVBoxLayout(central);
    auto* title = new QLabel(QStringLiteral("码垛机器人监控"));
    title->setStyleSheet(QStringLiteral("font-size:24px;font-weight:600;color:#123953"));
    layout->addWidget(title);
    layout->addWidget(new QLabel(QStringLiteral("当前：设备能力查询已接通。服务端已支持任务、遥测、报警、统计和仿真控制，客户端业务页面正在接入。")));
    auto* row = new QHBoxLayout;
    endpoint_ = new QLineEdit(std::move(endpoint)); endpoint_->setObjectName("endpoint");
    connect_ = new QPushButton(QStringLiteral("连接并查询设备"));
    row->addWidget(new QLabel(QStringLiteral("服务端地址"))); row->addWidget(endpoint_); row->addWidget(connect_);
    layout->addLayout(row);
    status_ = new QLabel(QStringLiteral("未连接")); status_->setObjectName("connectionStatus");
    version_ = new QLabel(QStringLiteral("服务端版本：—")); version_->setObjectName("serverVersion");
    layout->addWidget(status_); layout->addWidget(version_);
    robots_ = new QTableWidget(0, 4); robots_->setObjectName("robotTable");
    robots_->setHorizontalHeaderLabels({QStringLiteral("设备编号"), QStringLiteral("名称"), QStringLiteral("分组"), QStringLiteral("类型 / 轴数")});
    robots_->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    robots_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    robots_->setMaximumHeight(175); layout->addWidget(robots_);
    features_ = new QListWidget; features_->setObjectName("featureList"); features_->setMaximumHeight(110);
    layout->addWidget(new QLabel(QStringLiteral("已实现服务端能力"))); layout->addWidget(features_);
    auto* series = new QLineSeries; series->setName(QStringLiteral("合成验证数据"));
    for (int i = 0; i < 20; ++i) series->append(i, 10.0 + (i % 7) * 2.0);
    auto* chart = new QChart; chart->addSeries(series); chart->createDefaultAxes();
    chart->setTitle(QStringLiteral("Qt Charts 曲线验证（合成数据，非实时机器人遥测）"));
    auto* view = new QChartView(chart); view->setObjectName("trendChart");
    view->setRenderHint(QPainter::Antialiasing); layout->addWidget(view, 1);
    setCentralWidget(central);
    connect(connect_, &QPushButton::clicked, this, &MonitorWindow::connectToServer);
    connect(&watcher_, &QFutureWatcher<CapabilityResult>::finished, this, [this] {
        const auto result = watcher_.result();
        connect_->setEnabled(true); endpoint_->setEnabled(true);
        if (!result.ok) {
            status_->setText(QStringLiteral("连接失败：") + result.error);
            emit connectionFinished(false); return;
        }
        version_->setText(QStringLiteral("服务端版本：%1 · 协议 v%2")
            .arg(QString::fromStdString(result.response.server_version())).arg(result.response.protocol_major()));
        robots_->setRowCount(result.response.robots_size());
        features_->clear();
        for (const auto& feature : result.response.features()) features_->addItem(QString::fromStdString(feature));
        int rowIndex = 0;
        for (const auto& robot : result.response.robots()) {
            const QStringList cells{QString::fromStdString(robot.robot_id()), QString::fromStdString(robot.name()),
                QString::fromStdString(robot.group()), QStringLiteral("%1 / %2 轴")
                .arg(robot.simulated() ? QStringLiteral("仿真") : QStringLiteral("设备")).arg(robot.axis_count())};
            for (int c = 0; c < cells.size(); ++c) robots_->setItem(rowIndex, c, new QTableWidgetItem(cells[c]));
            ++rowIndex;
        }
        QString error;
        if (!writeSetting(database_, "last_endpoint", endpoint_->text().trimmed(), &error)) {
            status_->setText(QStringLiteral("设备查询成功，本地缓存写入失败：") + error);
            emit connectionFinished(false); return;
        }
        status_->setText(QStringLiteral("已连接 · %1 台仿真设备 · 仅能力查询 · 本地回环开发连接")
            .arg(result.response.robots_size()));
        emit connectionFinished(true);
    });
}
MonitorWindow::~MonitorWindow() { watcher_.waitForFinished(); }
void MonitorWindow::connectToServer() {
    if (watcher_.isRunning()) return;
    const auto endpoint = endpoint_->text().trimmed().toStdString();
    connect_->setEnabled(false); endpoint_->setEnabled(false);
    robots_->setRowCount(0); version_->setText(QStringLiteral("服务端版本：—"));
    status_->setText(QStringLiteral("连接中…"));
    watcher_.setFuture(QtConcurrent::run([endpoint] {
        CapabilityResult result;
        auto stub = v1::RobotService::NewStub(grpc::CreateChannel(endpoint, grpc::InsecureChannelCredentials()));
        grpc::ClientContext context;
        context.set_deadline(std::chrono::system_clock::now() + std::chrono::seconds(2));
        v1::GetCapabilitiesRequest request; request.set_protocol_major(1);
        const auto status = stub->GetCapabilities(&context, request, &result.response);
        result.ok = status.ok() && result.response.protocol_major() == 1 && !result.response.robots().empty();
        result.error = status.ok() ? QStringLiteral("能力响应不兼容或为空") : QString::fromStdString(status.error_message());
        return result;
    }));
}
bool MonitorWindow::hasDisplayedCapabilities() const {
    if (robots_->rowCount() == 0 || features_->count() == 0 || !version_->text().contains(QStringLiteral("协议 v1"))) return false;
    for (int row = 0; row < robots_->rowCount(); ++row)
        for (int col = 0; col < 4; ++col)
            if (!robots_->item(row, col) || robots_->item(row, col)->text().isEmpty()) return false;
    return true;
}
}
