#pragma once
#include "server/runtime_result.h"
#include <QJsonValue>
#include <QList>
namespace palletizing {
struct ConfiguredAxis {QString id,kind;};
struct ConfiguredRobot {QString id,name,group,mode;QList<ConfiguredAxis> axes;};
using RobotConfiguration=QList<ConfiguredRobot>;
RobotConfiguration defaultRobotConfiguration();
RuntimeResult parseRobotConfiguration(const QJsonValue&,RobotConfiguration*);
bool validRobotId(const QString&);
bool validRobotText(const QString&,bool allowEmpty=false);
QString encodedAxes(const ConfiguredRobot&);
}
