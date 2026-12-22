#include "server/robot_configuration.h"
#include "simulator/robot_registry.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSet>
namespace palletizing {
bool validRobotId(const QString& text) {
    return QRegularExpression(QStringLiteral("\\A[A-Za-z0-9_.:-]{1,128}\\z")).match(text).hasMatch();
}
bool validRobotText(const QString& text,bool allowEmpty) {
    const auto chars=text.toUcs4();
    if(chars.size()>(128) || (!allowEmpty&&chars.isEmpty()) || text.toUtf8().size()>512)return false;
    for(auto c:chars)if(c<32 || c==127 || (c>=0xd800&&c<=0xdfff) || c==0xfffd)return false;
    return true;
}
RobotConfiguration defaultRobotConfiguration() {
    RobotConfiguration result;
    for(const auto& identity:defaultSimulatedRobots()) {
        ConfiguredRobot robot{QString::fromStdString(identity.id),QString::fromStdString(identity.name),QString::fromStdString(identity.group),"AUTO",{}};
        for(unsigned i=1;i<=identity.axisCount;++i)robot.axes.push_back({QStringLiteral("joint-%1").arg(i),"ROTARY_DEG"});
        result.push_back(std::move(robot));
    }
    return result;
}
RuntimeResult parseRobotConfiguration(const QJsonValue& value,RobotConfiguration* output) {
    auto bad=[] {return RuntimeResult::failure(RuntimeCode::InvalidConfiguration,"Invalid robots configuration (expected 2-32 unique simulated robots with 1-12 unique axes)");};
    if(!output || !value.isArray())return bad();
    const auto array=value.toArray();if(array.size()<2 || array.size()>32)return bad();
    QSet<QString> ids;RobotConfiguration parsed;
    for(const auto& element:array) {
        if(!element.isObject())return bad();
        const auto object=element.toObject();
        const QSet<QString> fields{"robot_id","name","group","mode","axes"};
        for(auto i=object.begin();i!=object.end();++i)if(!fields.contains(i.key()))return bad();
        if(object.size()!=5 || !object["robot_id"].isString() || !object["name"].isString() || !object["group"].isString() || !object["mode"].isString() || !object["axes"].isArray())return bad();
        ConfiguredRobot robot{object["robot_id"].toString(),object["name"].toString(),object["group"].toString(),object["mode"].toString(),{}};
        if(!validRobotId(robot.id)||ids.contains(robot.id)||!validRobotText(robot.name)||!validRobotText(robot.group,true)||
           !QSet<QString>{"AUTO","MANUAL","MAINTENANCE"}.contains(robot.mode))return bad();
        ids.insert(robot.id);QSet<QString> axisIds;const auto axes=object["axes"].toArray();if(axes.isEmpty()||axes.size()>12)return bad();
        for(const auto& elementAxis:axes) {
            if(!elementAxis.isObject())return bad();
            const auto axis=elementAxis.toObject();
            if(axis.size()!=2 || !axis["axis_id"].isString() || !axis["kind"].isString())return bad();
            const auto id=axis["axis_id"].toString(),kind=axis["kind"].toString();
            if(!validRobotId(id)||id.size()>64||axisIds.contains(id)||!QSet<QString>{"ROTARY_DEG","LINEAR_MM"}.contains(kind))return bad();
            axisIds.insert(id);robot.axes.push_back({id,kind});
        }
        parsed.push_back(std::move(robot));
    }
    *output=std::move(parsed);return RuntimeResult::success();
}
QString encodedAxes(const ConfiguredRobot& robot) {
    QJsonArray axes;for(const auto& axis:robot.axes)axes.append(QJsonObject{{"axis_id",axis.id},{"kind",axis.kind}});
    return QString::fromUtf8(QJsonDocument(axes).toJson(QJsonDocument::Compact));
}
}
