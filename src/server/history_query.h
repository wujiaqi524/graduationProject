#pragma once
#include "server/auth_manager.h"
namespace palletizing {
constexpr int kHistoryPayloadBytes=16384;
constexpr int kHistoryPageBytes=512*1024;
struct HistoryPage {int size=50;qint64 after=0,high=0;QString binding;};
bool validHistoryFilter(const v1::HistoryFilter&);
bool validHistoryId(const std::string&,bool allowEmpty=true);
bool validHistoryRequestId(const std::string&);
QString historyFilterBinding(const v1::HistoryFilter&,const QString& extra={});
AuthResult openHistoryPage(AuthManager&,const v1::PageRequest&,const QString& scope,const std::string& actor,const QString& binding,qint64 initialAfter,qint64 currentHigh,HistoryPage*);
std::string nextHistoryPage(AuthManager&,const HistoryPage&,const QString& scope,const std::string& actor,qint64 after);
bool filteredHistoryJson(const QByteArray&,bool objectOnly,QByteArray*);
}
