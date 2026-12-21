#include "server/history_query.h"
#include "server/robot_configuration.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>
namespace palletizing {
namespace {
AuthResult invalid(){return {grpc::StatusCode::INVALID_ARGUMENT,v1::BUSINESS_CODE_INVALID_ARGUMENT,"Invalid history page or cursor",{},{},0};}
void frame(QByteArray& output,const std::string& text){const quint64 size=text.size();for(int n=7;n>=0;--n)output.append(char((size>>(n*8))&255));output.append(text.data(),qsizetype(text.size()));}
bool secretField(QString key,const QJsonValue& value){
    if(key=="password_changed"&&value.isBool())return false;
    key=key.toLower();key.remove('_');key.remove('-');
    static const QSet<QString> exact{"authorization","salt","hash","keys","key","apikey","credential","credentials","rawrequest","sql"};
    return exact.contains(key)||key.contains("password")||key.contains("token")||key.contains("secret")||key.contains("privatekey")||key.contains("hmackey");
}
bool clean(const QJsonValue& input,QJsonValue* output,int depth,int* nodes){
    if(depth>12||++*nodes>1024)return false;
    if(input.isObject()){
        QJsonObject object;const auto source=input.toObject();
        for(auto i=source.begin();i!=source.end();++i){if(secretField(i.key(),i.value()))continue;QJsonValue value;if(!clean(i.value(),&value,depth+1,nodes))return false;object[i.key()]=value;}
        *output=object;
    }else if(input.isArray()){
        QJsonArray array;for(const auto& item:input.toArray()){QJsonValue value;if(!clean(item,&value,depth+1,nodes))return false;array.append(value);}*output=array;
    }else *output=input;
    return true;
}
}
bool validHistoryId(const std::string& id,bool allowEmpty){return (allowEmpty&&id.empty())||(!id.empty()&&validRobotId(QString::fromStdString(id)));}
bool validHistoryRequestId(const std::string& value){return value.empty()||validHistoryId(value,false);}
bool validHistoryFilter(const v1::HistoryFilter& filter){
    const auto& time=filter.time();return validHistoryId(filter.robot_id())&&validHistoryId(filter.task_id())&&
        (!time.has_from_utc_ms()||time.from_utc_ms()>=0)&&(!time.has_to_utc_ms()||time.to_utc_ms()>=0)&&
        (!time.has_from_utc_ms()||!time.has_to_utc_ms()||time.from_utc_ms()<=time.to_utc_ms());
}
QString historyFilterBinding(const v1::HistoryFilter& filter,const QString& extra){
    QByteArray canonical;frame(canonical,"palletizing.history-filter.v1");frame(canonical,filter.robot_id());frame(canonical,filter.task_id());
    frame(canonical,filter.time().has_from_utc_ms()?std::to_string(filter.time().from_utc_ms()):"absent");frame(canonical,filter.time().has_to_utc_ms()?std::to_string(filter.time().to_utc_ms()):"absent");frame(canonical,extra.toStdString());
    return QString::fromLatin1(sha256(canonical).toHex());
}
AuthResult openHistoryPage(AuthManager& auth,const v1::PageRequest& request,const QString& scope,const std::string& actor,const QString& binding,qint64 initialAfter,qint64 currentHigh,HistoryPage* output){
    if(!output||request.page_size()>200||initialAfter<0||currentHigh<0)return invalid();
    HistoryPage page;page.size=request.page_size()==0?50:int(request.page_size());page.after=initialAfter;page.high=currentHigh;page.binding=binding;
    if(!request.page_token().empty()){
        QJsonObject object;if(!auth.decodeCursor(request.page_token(),&object)||object.size()!=8||object["scope"].toString()!=scope||object["actor"].toString()!=QString::fromStdString(actor)||object["binding"].toString()!=binding||object["size"].toInt()!=page.size||object["order"]!="commit-asc-v1")return invalid();
        bool afterOk=false,highOk=false;page.after=object["after"].toString().toLongLong(&afterOk);page.high=object["high"].toString().toLongLong(&highOk);
        if(!afterOk||!highOk||page.after<initialAfter||page.after<0||page.high<0||page.after>page.high||page.high>currentHigh)return invalid();
    }
    *output=page;return {};
}
std::string nextHistoryPage(AuthManager& auth,const HistoryPage& page,const QString& scope,const std::string& actor,qint64 after){
    return auth.signCursor({{"scope",scope},{"actor",QString::fromStdString(actor)},{"binding",page.binding},{"size",page.size},{"after",QString::number(after)},{"high",QString::number(page.high)},{"order","commit-asc-v1"}});
}
bool filteredHistoryJson(const QByteArray& input,bool objectOnly,QByteArray* output){
    if(!output||input.size()>kHistoryPayloadBytes)return false;
    const auto document=QJsonDocument::fromJson(input);if(!document.isObject()&&(objectOnly||!document.isArray()))return false;
    QJsonValue result;int nodes=0;
    if(!clean(document.isObject()?QJsonValue(document.object()):QJsonValue(document.array()),&result,0,&nodes))return false;
    *output=(result.isObject()?QJsonDocument(result.toObject()):QJsonDocument(result.toArray())).toJson(QJsonDocument::Compact);return true;
}
}
