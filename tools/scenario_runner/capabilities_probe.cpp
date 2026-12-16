#include "palletizing/v1/robot.grpc.pb.h"
#include <grpc/grpc.h>
#include <grpcpp/grpcpp.h>
#include <QCoreApplication>
#include <QCommandLineParser>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <chrono>
#include <iostream>
int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    QCommandLineParser parser; parser.addHelpOption();
    parser.addOption({"endpoint", "Server endpoint", "endpoint", "127.0.0.1:50051"});
    parser.addOption({"robot-id", "Optional expected robot identity", "id"});
    parser.addOption({"protocol", "Protocol major", "major", "1"});
    parser.process(app);
    bool valid = false;
    const auto major = parser.value("protocol").toUInt(&valid);
    if (!valid) return 2;
    // Keep a core reference until every RPC object below is destroyed. This
    // makes the main thread perform final cleanup instead of racing process
    // teardown with cleanup initiated by the last background channel callback.
    struct RuntimeLifetime {
        RuntimeLifetime() { grpc_init(); }
        ~RuntimeLifetime() { grpc_shutdown(); }
    } runtime;
    auto stub = palletizing::v1::RobotService::NewStub(grpc::CreateChannel(
        parser.value("endpoint").toStdString(), grpc::InsecureChannelCredentials()));
    palletizing::v1::GetCapabilitiesRequest request;
    request.set_protocol_major(major); request.set_robot_id(parser.value("robot-id").toStdString());
    palletizing::v1::GetCapabilitiesResponse response;
    grpc::ClientContext context;
    context.set_deadline(std::chrono::system_clock::now() + std::chrono::seconds(2));
    const auto status = stub->GetCapabilities(&context, request, &response);
    QJsonObject result{{"ok", status.ok()}, {"grpc_code", int(status.error_code())},
                       {"error", QString::fromStdString(status.error_message())}};
    if (status.ok()) {
        result["server_version"] = QString::fromStdString(response.server_version());
        result["protocol_major"] = int(response.protocol_major());
        QJsonArray robots;
        for (const auto& r : response.robots()) robots.append(QJsonObject{
            {"robot_id", QString::fromStdString(r.robot_id())}, {"name", QString::fromStdString(r.name())},
            {"simulated", r.simulated()}, {"axis_count", int(r.axis_count())}});
        result["robots"] = robots;
    }
    std::cout << QJsonDocument(result).toJson(QJsonDocument::Compact).constData() << std::endl;
    return status.ok() ? 0 : 1;
}
