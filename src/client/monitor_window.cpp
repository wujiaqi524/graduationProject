#include "client/monitor_window.h"
#include "common/sqlite_store.h"
#include <grpcpp/grpcpp.h>
#include <QChart>
#include <QChartView>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QLineEdit>
#include <QLineSeries>
#include <QPainter>
#include <QPushButton>
#include <QTableWidget>
#include <QTimer>
#include <QDateTime>
#include <QFile>
#include <QFileDialog>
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
    auto* authRow = new QHBoxLayout;
    username_ = new QLineEdit; username_->setPlaceholderText(QStringLiteral("用户名")); username_->setObjectName("username");
    password_ = new QLineEdit; password_->setPlaceholderText(QStringLiteral("密码")); password_->setEchoMode(QLineEdit::Password); password_->setObjectName("password");
    login_ = new QPushButton(QStringLiteral("登录并读取状态")); login_->setObjectName("login");
    alarms_ = new QPushButton(QStringLiteral("刷新报警")); alarms_->setObjectName("alarms"); alarms_->setEnabled(false);
    telemetry_ = new QPushButton(QStringLiteral("刷新遥测统计")); telemetry_->setObjectName("telemetry"); telemetry_->setEnabled(false);
    subscribe_ = new QPushButton(QStringLiteral("订阅首帧")); subscribe_->setObjectName("subscribe"); subscribe_->setEnabled(false);
    export_ = new QPushButton(QStringLiteral("导出生产 CSV")); export_->setObjectName("export"); export_->setEnabled(false);
    tasks_ = new QPushButton(QStringLiteral("刷新任务")); tasks_->setObjectName("tasks"); tasks_->setEnabled(false);
    exportTasks_=new QPushButton(QStringLiteral("任务 CSV"));exportAlarms_=new QPushButton(QStringLiteral("报警 CSV"));exportTasks_->setEnabled(false);exportAlarms_->setEnabled(false);
    startTask_=new QPushButton(QStringLiteral("启动"));pauseTask_=new QPushButton(QStringLiteral("暂停"));resumeTask_=new QPushButton(QStringLiteral("继续"));cancelTask_=new QPushButton(QStringLiteral("取消"));
    for(auto* button:{startTask_,pauseTask_,resumeTask_,cancelTask_})button->setEnabled(false);
    authRow->addWidget(new QLabel(QStringLiteral("账号"))); authRow->addWidget(username_); authRow->addWidget(password_); authRow->addWidget(login_); authRow->addWidget(alarms_); authRow->addWidget(telemetry_); authRow->addWidget(subscribe_); authRow->addWidget(export_); authRow->addWidget(exportTasks_);authRow->addWidget(exportAlarms_);authRow->addWidget(tasks_);authRow->addWidget(startTask_);authRow->addWidget(pauseTask_);authRow->addWidget(resumeTask_);authRow->addWidget(cancelTask_); layout->addLayout(authRow);
    subscriptionTimer_ = new QTimer(this); subscriptionTimer_->setInterval(5000);
    connect(subscriptionTimer_, &QTimer::timeout, this, &MonitorWindow::subscribeSnapshot);
    status_ = new QLabel(QStringLiteral("未连接")); status_->setObjectName("connectionStatus");
    version_ = new QLabel(QStringLiteral("服务端版本：—")); version_->setObjectName("serverVersion");
    layout->addWidget(status_); layout->addWidget(version_);
    robots_ = new QTableWidget(0, 4); robots_->setObjectName("robotTable");
    robots_->setHorizontalHeaderLabels({QStringLiteral("设备编号"), QStringLiteral("名称"), QStringLiteral("分组"), QStringLiteral("类型 / 轴数")});
    robots_->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    robots_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    robots_->setMaximumHeight(175); layout->addWidget(robots_);
    alarmsTable_=new QTableWidget(0,5);alarmsTable_->setObjectName("alarmTable");alarmsTable_->setHorizontalHeaderLabels({QStringLiteral("报警编号"),QStringLiteral("设备"),QStringLiteral("代码"),QStringLiteral("阻断"),QStringLiteral("已确认")});alarmsTable_->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);alarmsTable_->setEditTriggers(QAbstractItemView::NoEditTriggers);alarmsTable_->setMaximumHeight(150);layout->addWidget(new QLabel(QStringLiteral("活动报警")));layout->addWidget(alarmsTable_);
    telemetryTable_=new QTableWidget(0,5);telemetryTable_->setObjectName("telemetryTable");telemetryTable_->setHorizontalHeaderLabels({QStringLiteral("采样序号"),QStringLiteral("设备"),QStringLiteral("状态"),QStringLiteral("速度 mm/s"),QStringLiteral("采样时间 UTC ms")});telemetryTable_->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);telemetryTable_->setEditTriggers(QAbstractItemView::NoEditTriggers);telemetryTable_->setMaximumHeight(150);layout->addWidget(new QLabel(QStringLiteral("遥测采样")));layout->addWidget(telemetryTable_);
    tasksTable_=new QTableWidget(0,6);tasksTable_->setObjectName("taskTable");tasksTable_->setHorizontalHeaderLabels({QStringLiteral("任务编号"),QStringLiteral("设备"),QStringLiteral("状态"),QStringLiteral("左箱数"),QStringLiteral("右箱数"),QStringLiteral("有效运行 ms")});tasksTable_->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);tasksTable_->setEditTriggers(QAbstractItemView::NoEditTriggers);tasksTable_->setSelectionBehavior(QAbstractItemView::SelectRows);tasksTable_->setSelectionMode(QAbstractItemView::SingleSelection);tasksTable_->setMaximumHeight(160);layout->addWidget(new QLabel(QStringLiteral("任务历史（选择一行后控制）")));layout->addWidget(tasksTable_);
    features_ = new QListWidget; features_->setObjectName("featureList"); features_->setMaximumHeight(110);
    layout->addWidget(new QLabel(QStringLiteral("已实现服务端能力"))); layout->addWidget(features_);
    trendSeries_ = new QLineSeries; trendSeries_->setName(QStringLiteral("速度 mm/s（等待遥测）"));
    for (int i = 0; i < 20; ++i) trendSeries_->append(i, 10.0 + (i % 7) * 2.0);
    auto* chart = new QChart; chart->addSeries(trendSeries_); chart->createDefaultAxes();
    chart->setTitle(QStringLiteral("机器人速度曲线"));
    auto* view = new QChartView(chart); view->setObjectName("trendChart");
    view->setRenderHint(QPainter::Antialiasing); layout->addWidget(view, 1);
    setCentralWidget(central);
    connect(connect_, &QPushButton::clicked, this, &MonitorWindow::connectToServer);
    connect(login_, &QPushButton::clicked, this, &MonitorWindow::login);
    connect(alarms_, &QPushButton::clicked, this, &MonitorWindow::refreshAlarms);
    connect(telemetry_, &QPushButton::clicked, this, &MonitorWindow::refreshTelemetry);
    connect(subscribe_, &QPushButton::clicked, this, &MonitorWindow::subscribeSnapshot);
    connect(export_, &QPushButton::clicked, this, &MonitorWindow::exportProduction);
    connect(tasks_, &QPushButton::clicked, this, &MonitorWindow::refreshTasks);
    connect(exportTasks_,&QPushButton::clicked,this,&MonitorWindow::exportTasks);connect(exportAlarms_,&QPushButton::clicked,this,&MonitorWindow::exportAlarms);
    connect(startTask_,&QPushButton::clicked,this,[this]{commandTask(v1::TASK_COMMAND_START);});connect(pauseTask_,&QPushButton::clicked,this,[this]{commandTask(v1::TASK_COMMAND_PAUSE);});connect(resumeTask_,&QPushButton::clicked,this,[this]{commandTask(v1::TASK_COMMAND_RESUME);});connect(cancelTask_,&QPushButton::clicked,this,[this]{commandTask(v1::TASK_COMMAND_CANCEL);});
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
    connect(&loginWatcher_, &QFutureWatcher<LoginResult>::finished, this, [this] {
        login_->setEnabled(true); const auto result=loginWatcher_.result();
        if(!result.ok){status_->setText(QStringLiteral("登录失败：")+result.error);return;}
        sessionToken_=QString::fromStdString(result.response.session_token());alarms_->setEnabled(true);telemetry_->setEnabled(true);subscribe_->setEnabled(true);export_->setEnabled(true);exportTasks_->setEnabled(true);exportAlarms_->setEnabled(true);tasks_->setEnabled(true);subscriptionTimer_->start();
        const auto& s=result.snapshot;status_->setText(QStringLiteral("已登录 %1 · %2 · 状态 %3 · 速度 %4 mm/s · 采样 %5")
            .arg(username_->text()).arg(QString::fromStdString(s.robot().robot_id())).arg(int(s.state())).arg(s.speed_mm_per_s(),0,'f',1).arg(s.sample_seq()));
    });
    connect(&alarmWatcher_, &QFutureWatcher<AlarmResult>::finished, this, [this] { alarms_->setEnabled(true);const auto result=alarmWatcher_.result();if(!result.ok){status_->setText(QStringLiteral("报警查询失败：")+result.error);return;}alarmsTable_->setRowCount(result.response.alarms_size());for(int row=0;row<result.response.alarms_size();++row){const auto& alarm=result.response.alarms(row);const QStringList cells{QString::fromStdString(alarm.alarm_id()),QString::fromStdString(alarm.robot_id()),QString::fromStdString(alarm.code()),alarm.blocking()?QStringLiteral("是"):QStringLiteral("否"),alarm.has_acknowledged_at_utc_ms()?QStringLiteral("是"):QStringLiteral("否")};for(int col=0;col<cells.size();++col)alarmsTable_->setItem(row,col,new QTableWidgetItem(cells[col]));}status_->setText(QStringLiteral("已登录 %1 · 活动报警 %2 条").arg(username_->text()).arg(result.response.alarms_size())); });
    connect(&telemetryWatcher_, &QFutureWatcher<TelemetryResult>::finished, this, [this] { telemetry_->setEnabled(true);const auto result=telemetryWatcher_.result();if(!result.ok){status_->setText(QStringLiteral("遥测查询失败：")+result.error);return;}telemetryTable_->setRowCount(result.telemetry.samples_size());trendSeries_->clear();trendSeries_->setName(QStringLiteral("服务端遥测速度 mm/s"));for(int row=0;row<result.telemetry.samples_size();++row){const auto& sample=result.telemetry.samples(row);const QStringList cells{QString::number(sample.sample_seq()),QString::fromStdString(sample.robot_id()),QString::number(int(sample.state())),QString::number(sample.speed_mm_per_s(),'f',1),QString::number(sample.sampled_at_utc_ms())};for(int col=0;col<cells.size();++col)telemetryTable_->setItem(row,col,new QTableWidgetItem(cells[col]));trendSeries_->append(sample.sample_seq(),sample.speed_mm_per_s());}status_->setText(QStringLiteral("遥测 %1 条 · 实际箱数 %2 · 完成任务箱数 %3").arg(result.telemetry.samples_size()).arg(result.statistics.actual_boxes()).arg(result.statistics.completed_task_boxes())); });
    connect(&subscriptionWatcher_, &QFutureWatcher<SubscriptionResult>::finished, this, [this] { subscribe_->setEnabled(true);const auto result=subscriptionWatcher_.result();if(!result.ok){status_->setText(QStringLiteral("订阅失败：")+result.error);return;}const auto& snapshot=result.message.snapshot().snapshot();status_->setText(QStringLiteral("订阅首帧 · %1 · 状态 %2 · 事件游标 %3").arg(QString::fromStdString(snapshot.robot().robot_id())).arg(int(snapshot.state())).arg(snapshot.event_seq())); });
    connect(&exportWatcher_, &QFutureWatcher<ExportResult>::finished, this, [this] { export_->setEnabled(true);const auto result=exportWatcher_.result();if(!result.ok){status_->setText(QStringLiteral("CSV 导出失败：")+result.error);return;}status_->setText(QStringLiteral("已导出 %1 条生产记录：%2").arg(result.rows).arg(result.path)); });
    connect(&taskWatcher_, &QFutureWatcher<TaskListResult>::finished, this, [this] { tasks_->setEnabled(true);const auto result=taskWatcher_.result();if(!result.ok){status_->setText(QStringLiteral("任务查询失败：")+result.error);return;}taskSnapshots_.clear();for(const auto& task:result.response.tasks())taskSnapshots_.push_back(task);for(auto* button:{startTask_,pauseTask_,resumeTask_,cancelTask_})button->setEnabled(!taskSnapshots_.empty());tasksTable_->setRowCount(result.response.tasks_size());for(int row=0;row<result.response.tasks_size();++row){const auto& task=result.response.tasks(row);const QStringList cells{QString::fromStdString(task.task_id()),QString::fromStdString(task.robot_id()),QString::number(int(task.status())),QString::number(task.left().completed_boxes()),QString::number(task.right().completed_boxes()),QString::number(task.effective_run_ms())};for(int col=0;col<cells.size();++col)tasksTable_->setItem(row,col,new QTableWidgetItem(cells[col]));}status_->setText(QStringLiteral("任务历史 %1 条").arg(result.response.tasks_size())); });
    connect(&commandWatcher_, &QFutureWatcher<CommandResult>::finished, this, [this] {for(auto* button:{startTask_,pauseTask_,resumeTask_,cancelTask_})button->setEnabled(true);const auto result=commandWatcher_.result();if(!result.ok){status_->setText(QStringLiteral("任务指令失败：")+result.error);return;}status_->setText(QStringLiteral("任务指令已提交，状态 %1").arg(int(result.response.task().status())));refreshTasks();});
}
MonitorWindow::~MonitorWindow() { watcher_.waitForFinished(); loginWatcher_.waitForFinished(); alarmWatcher_.waitForFinished(); telemetryWatcher_.waitForFinished(); subscriptionWatcher_.waitForFinished(); exportWatcher_.waitForFinished(); taskWatcher_.waitForFinished(); commandWatcher_.waitForFinished(); }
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
void MonitorWindow::login() {
    if (loginWatcher_.isRunning() || robots_->rowCount()==0) { if(robots_->rowCount()==0) status_->setText(QStringLiteral("请先连接并查询设备")); return; }
    const auto endpoint=endpoint_->text().trimmed().toStdString(),username=username_->text().trimmed().toStdString(),password=password_->text().toStdString(),robot=robots_->item(0,0)->text().toStdString();
    if(username.empty()||password.empty()){status_->setText(QStringLiteral("请输入用户名和密码"));return;}
    login_->setEnabled(false);status_->setText(QStringLiteral("登录并读取机器人状态中…"));
    loginWatcher_.setFuture(QtConcurrent::run([endpoint,username,password,robot]{
        LoginResult result;auto channel=grpc::CreateChannel(endpoint,grpc::InsecureChannelCredentials());auto auth=v1::AuthService::NewStub(channel);grpc::ClientContext loginContext;loginContext.set_deadline(std::chrono::system_clock::now()+std::chrono::seconds(3));v1::LoginRequest request;request.set_username(username);request.set_password(password);const auto loginStatus=auth->Login(&loginContext,request,&result.response);if(!loginStatus.ok()){result.error=QString::fromStdString(loginStatus.error_message());return result;}
        auto robots=v1::RobotService::NewStub(channel);grpc::ClientContext snapshotContext;snapshotContext.set_deadline(std::chrono::system_clock::now()+std::chrono::seconds(3));snapshotContext.AddMetadata("authorization","Bearer "+result.response.session_token());v1::GetRobotSnapshotRequest snapshotRequest;snapshotRequest.set_robot_id(robot);const auto snapshotStatus=robots->GetRobotSnapshot(&snapshotContext,snapshotRequest,&result.snapshot);if(!snapshotStatus.ok()){result.error=QString::fromStdString(snapshotStatus.error_message());return result;}result.ok=true;return result;
    }));
}
void MonitorWindow::refreshAlarms() {
    if(alarmWatcher_.isRunning()||sessionToken_.isEmpty()) return;
    const auto endpoint=endpoint_->text().trimmed().toStdString(),token=sessionToken_.toStdString();
    alarms_->setEnabled(false);
    alarmWatcher_.setFuture(QtConcurrent::run([endpoint,token]{AlarmResult result;auto stub=v1::AlarmService::NewStub(grpc::CreateChannel(endpoint,grpc::InsecureChannelCredentials()));grpc::ClientContext context;context.set_deadline(std::chrono::system_clock::now()+std::chrono::seconds(3));context.AddMetadata("authorization","Bearer "+token);v1::ListAlarmsRequest request;request.mutable_filter()->mutable_page()->set_page_size(50);const auto status=stub->ListAlarms(&context,request,&result.response);result.ok=status.ok();if(!status.ok())result.error=QString::fromStdString(status.error_message());return result;}));
}
void MonitorWindow::refreshTelemetry() {
    if(telemetryWatcher_.isRunning()||sessionToken_.isEmpty()||robots_->rowCount()==0) return;
    const auto endpoint=endpoint_->text().trimmed().toStdString(),token=sessionToken_.toStdString(),robot=robots_->item(0,0)->text().toStdString();
    telemetry_->setEnabled(false);
    telemetryWatcher_.setFuture(QtConcurrent::run([endpoint,token,robot]{TelemetryResult result;auto stub=v1::HistoryService::NewStub(grpc::CreateChannel(endpoint,grpc::InsecureChannelCredentials()));grpc::ClientContext context;context.set_deadline(std::chrono::system_clock::now()+std::chrono::seconds(3));context.AddMetadata("authorization","Bearer "+token);v1::QueryTelemetryRequest telemetryRequest;telemetryRequest.mutable_filter()->set_robot_id(robot);telemetryRequest.mutable_filter()->mutable_page()->set_page_size(1);auto status=stub->QueryTelemetry(&context,telemetryRequest,&result.telemetry);if(!status.ok()){result.error=QString::fromStdString(status.error_message());return result;}grpc::ClientContext statsContext;statsContext.set_deadline(std::chrono::system_clock::now()+std::chrono::seconds(3));statsContext.AddMetadata("authorization","Bearer "+token);v1::GetProductionStatisticsRequest statsRequest;statsRequest.set_robot_id(robot);status=stub->GetProductionStatistics(&statsContext,statsRequest,&result.statistics);result.ok=status.ok();if(!status.ok())result.error=QString::fromStdString(status.error_message());return result;}));
}
void MonitorWindow::subscribeSnapshot() {
    if(subscriptionWatcher_.isRunning()||sessionToken_.isEmpty()||robots_->rowCount()==0) return;
    const auto endpoint=endpoint_->text().trimmed().toStdString(),token=sessionToken_.toStdString(),robot=robots_->item(0,0)->text().toStdString();
    subscribe_->setEnabled(false);
    subscriptionWatcher_.setFuture(QtConcurrent::run([endpoint,token,robot]{SubscriptionResult result;auto stub=v1::RobotService::NewStub(grpc::CreateChannel(endpoint,grpc::InsecureChannelCredentials()));grpc::ClientContext context;context.set_deadline(std::chrono::system_clock::now()+std::chrono::seconds(3));context.AddMetadata("authorization","Bearer "+token);v1::SubscribeRobotRequest request;request.set_robot_id(robot);auto stream=stub->SubscribeRobot(&context,request);if(!stream->Read(&result.message)){const auto status=stream->Finish();result.error=QString::fromStdString(status.error_message());return result;}const auto status=stream->Finish();result.ok=result.message.has_snapshot()&&status.ok();if(!result.ok)result.error=QString::fromStdString(status.error_message());return result;}));
}
void MonitorWindow::exportProduction() {
    if(exportWatcher_.isRunning()||sessionToken_.isEmpty()) return;
    const auto path=QFileDialog::getSaveFileName(this,QStringLiteral("导出生产记录"),QStringLiteral("production.csv"),QStringLiteral("CSV 文件 (*.csv)"));
    if(path.isEmpty()) return;
    const auto endpoint=endpoint_->text().trimmed().toStdString(),token=sessionToken_.toStdString();export_->setEnabled(false);
    exportWatcher_.setFuture(QtConcurrent::run([endpoint,token,path]{
        ExportResult result; auto stub=v1::HistoryService::NewStub(grpc::CreateChannel(endpoint,grpc::InsecureChannelCredentials()));
        QFile file(path); if(!file.open(QIODevice::WriteOnly|QIODevice::Truncate)){result.error=file.errorString();return result;}
        file.write("\xEF\xBB\xBFrecord_id,task_id,robot_id,side,placement_seq,box_delta,pallet_delta,completed_at_utc_ms,event_id\r\n");
        std::string pageToken; int total=0;
        const auto csv=[](const std::string& value){QString text=QString::fromStdString(value);text.replace('"',"\"\"");return QStringLiteral("\"")+text+QStringLiteral("\"");};
        for(int page=0;page<100;++page){
            grpc::ClientContext context;context.set_deadline(std::chrono::system_clock::now()+std::chrono::seconds(5));context.AddMetadata("authorization","Bearer "+token);
            v1::QueryProductionRequest request;request.mutable_filter()->mutable_page()->set_page_size(200);request.mutable_filter()->mutable_page()->set_page_token(pageToken);v1::QueryProductionResponse response;
            const auto status=stub->QueryProduction(&context,request,&response);if(!status.ok()){result.error=QString::fromStdString(status.error_message());return result;}
            for(const auto& row:response.records()){const QString line=csv(row.record_id())+','+csv(row.task_id())+','+csv(row.robot_id())+','+QString::number(int(row.side()))+','+QString::number(row.placement_seq())+','+QString::number(row.box_delta())+','+QString::number(row.pallet_delta())+','+QString::number(row.completed_at_utc_ms())+','+csv(row.event_id())+"\r\n";if(file.write(line.toUtf8())<0){result.error=file.errorString();return result;}++total;}
            const auto next=response.page().next_page_token();if(next.empty())break;if(next==pageToken){result.error=QStringLiteral("服务端返回重复分页游标");return result;}pageToken=next;
            if(page==99){result.error=QStringLiteral("导出页数超过限制");return result;}
        }
        file.close();result.ok=true;result.rows=total;result.path=path;return result;
    }));
}
void MonitorWindow::refreshTasks() {
    if(taskWatcher_.isRunning()||sessionToken_.isEmpty()) return;
    const auto endpoint=endpoint_->text().trimmed().toStdString(),token=sessionToken_.toStdString();tasks_->setEnabled(false);
    taskWatcher_.setFuture(QtConcurrent::run([endpoint,token]{TaskListResult result;auto stub=v1::TaskService::NewStub(grpc::CreateChannel(endpoint,grpc::InsecureChannelCredentials()));grpc::ClientContext context;context.set_deadline(std::chrono::system_clock::now()+std::chrono::seconds(3));context.AddMetadata("authorization","Bearer "+token);v1::ListTasksRequest request;request.mutable_filter()->mutable_page()->set_page_size(50);const auto status=stub->ListTasks(&context,request,&result.response);result.ok=status.ok();if(!status.ok())result.error=QString::fromStdString(status.error_message());return result;}));
}
void MonitorWindow::exportTasks() {
    if(exportWatcher_.isRunning()||sessionToken_.isEmpty()) return;
    const auto path=QFileDialog::getSaveFileName(this,QStringLiteral("导出任务历史"),QStringLiteral("tasks.csv"),QStringLiteral("CSV 文件 (*.csv)"));
    if(path.isEmpty()) return;
    const auto endpoint=endpoint_->text().trimmed().toStdString(),token=sessionToken_.toStdString();exportTasks_->setEnabled(false);
    exportWatcher_.setFuture(QtConcurrent::run([endpoint,token,path]{ExportResult result;auto stub=v1::TaskService::NewStub(grpc::CreateChannel(endpoint,grpc::InsecureChannelCredentials()));grpc::ClientContext context;context.set_deadline(std::chrono::system_clock::now()+std::chrono::seconds(5));context.AddMetadata("authorization","Bearer "+token);v1::ListTasksRequest request;request.mutable_filter()->mutable_page()->set_page_size(200);v1::ListTasksResponse response;const auto status=stub->ListTasks(&context,request,&response);if(!status.ok()){result.error=QString::fromStdString(status.error_message());return result;}QFile file(path);if(!file.open(QIODevice::WriteOnly|QIODevice::Truncate)){result.error=file.errorString();return result;}file.write(QByteArray::fromHex("efbbbf")+"task_id,robot_id,status,left_boxes,right_boxes,effective_run_ms,natural_elapsed_ms\r\n");for(const auto& row:response.tasks()){const QString line=QString::fromStdString(row.task_id())+','+QString::fromStdString(row.robot_id())+','+QString::number(int(row.status()))+','+QString::number(row.left().completed_boxes())+','+QString::number(row.right().completed_boxes())+','+QString::number(row.effective_run_ms())+','+QString::number(row.natural_elapsed_ms())+"\r\n";file.write(line.toUtf8());}file.close();result.ok=true;result.rows=response.tasks_size();result.path=path;return result;}));
}
void MonitorWindow::exportAlarms() {
    if(exportWatcher_.isRunning()||sessionToken_.isEmpty()) return;
    const auto path=QFileDialog::getSaveFileName(this,QStringLiteral("导出报警历史"),QStringLiteral("alarms.csv"),QStringLiteral("CSV 文件 (*.csv)"));
    if(path.isEmpty()) return;
    const auto endpoint=endpoint_->text().trimmed().toStdString(),token=sessionToken_.toStdString();exportAlarms_->setEnabled(false);
    exportWatcher_.setFuture(QtConcurrent::run([endpoint,token,path]{ExportResult result;auto stub=v1::AlarmService::NewStub(grpc::CreateChannel(endpoint,grpc::InsecureChannelCredentials()));grpc::ClientContext context;context.set_deadline(std::chrono::system_clock::now()+std::chrono::seconds(5));context.AddMetadata("authorization","Bearer "+token);v1::ListAlarmsRequest request;request.mutable_filter()->mutable_page()->set_page_size(200);v1::ListAlarmsResponse response;const auto status=stub->ListAlarms(&context,request,&response);if(!status.ok()){result.error=QString::fromStdString(status.error_message());return result;}QFile file(path);if(!file.open(QIODevice::WriteOnly|QIODevice::Truncate)){result.error=file.errorString();return result;}file.write(QByteArray::fromHex("efbbbf")+"alarm_id,robot_id,code,blocking,acknowledged,occurred_at_utc_ms,recovered_at_utc_ms\r\n");for(const auto& row:response.alarms()){const QString line=QString::fromStdString(row.alarm_id())+','+QString::fromStdString(row.robot_id())+','+QString::fromStdString(row.code())+','+QString::number(row.blocking())+','+QString::number(row.has_acknowledged_at_utc_ms())+','+QString::number(row.occurred_at_utc_ms())+','+(row.has_recovered_at_utc_ms()?QString::number(row.recovered_at_utc_ms()):QString())+"\r\n";file.write(line.toUtf8());}file.close();result.ok=true;result.rows=response.alarms_size();result.path=path;return result;}));
}
void MonitorWindow::commandTask(v1::TaskCommand command) {
    if(commandWatcher_.isRunning()||sessionToken_.isEmpty()||taskSnapshots_.empty()) return;
    const int selected=tasksTable_->currentRow();if(selected<0||selected>=int(taskSnapshots_.size())){status_->setText(QStringLiteral("请先选择一个任务"));return;}const auto task=taskSnapshots_[size_t(selected)];const auto endpoint=endpoint_->text().trimmed().toStdString(),token=sessionToken_.toStdString();
    for(auto* button:{startTask_,pauseTask_,resumeTask_,cancelTask_})button->setEnabled(false);
    commandWatcher_.setFuture(QtConcurrent::run([endpoint,token,task,command]{CommandResult result;auto stub=v1::TaskService::NewStub(grpc::CreateChannel(endpoint,grpc::InsecureChannelCredentials()));grpc::ClientContext context;context.set_deadline(std::chrono::system_clock::now()+std::chrono::seconds(5));context.AddMetadata("authorization","Bearer "+token);v1::ExecuteTaskCommandRequest request;request.set_robot_id(task.robot_id());request.set_task_id(task.task_id());request.set_command(command);request.mutable_context()->set_request_id(QStringLiteral("client-%1").arg(QString::number(QDateTime::currentMSecsSinceEpoch())).toStdString());request.mutable_context()->set_expected_version(task.version());const auto status=stub->ExecuteTaskCommand(&context,request,&result.response);result.ok=status.ok();if(!status.ok())result.error=QString::fromStdString(status.error_message());return result;}));
}
bool MonitorWindow::hasDisplayedCapabilities() const {
    if (robots_->rowCount() == 0 || features_->count() == 0 || !version_->text().contains(QStringLiteral("协议 v1"))) return false;
    for (int row = 0; row < robots_->rowCount(); ++row)
        for (int col = 0; col < 4; ++col)
            if (!robots_->item(row, col) || robots_->item(row, col)->text().isEmpty()) return false;
    return true;
}
}
