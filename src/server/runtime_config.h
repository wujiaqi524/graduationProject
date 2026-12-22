#pragma once
#include "server/runtime_result.h"
#include "server/robot_configuration.h"
#include <QMap>
namespace palletizing {
struct ServerConfig {
    RobotConfiguration robots=defaultRobotConfiguration();
    QString listen = QStringLiteral("127.0.0.1:50051");
    QString dataDirectory, databasePath, logPath, authKeyPath;
    int passwordIterations=600000;
    qint64 sessionTtlSeconds=28800;
    qint64 logMaxBytes = 1024 * 1024;
    int logBackups = 3, queueCapacity = 128, busyTimeoutMs = 2000, shutdownGraceMs = 2000;
    qint64 runForMs = 0;
    quint64 simulationSeed=20261222;
    int simulationTickMs=50;
    bool simulationCommitPlacements=true;
};
// JSON paths are relative to its data_directory; CLI paths remain relative to the caller's cwd.
RuntimeResult loadServerConfig(const QString& filename, const QMap<QString, QString>& overrides,
                               ServerConfig* output);
}
