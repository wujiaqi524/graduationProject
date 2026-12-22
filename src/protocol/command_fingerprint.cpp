#include "protocol/command_fingerprint.h"
#include <QCryptographicHash>
#include <limits>
namespace palletizing {
namespace {
bool validId(const std::string& id) {
    if (id.empty() || id.size()>128) return false;
    for (unsigned char c : id)
        if (!((c>='a' && c<='z') || (c>='A' && c<='Z') || (c>='0' && c<='9') || c=='-' || c=='_' || c=='.' || c==':')) return false;
    return true;
}
void appendNumber(QByteArray& data, std::uint64_t n) {
    for (int shift=56;shift>=0;shift-=8) data.append(static_cast<char>((n>>shift)&0xff));
}
void appendText(QByteArray& data,const std::string& text) {
    appendNumber(data,text.size()); data.append(text.data(),static_cast<qsizetype>(text.size()));
}
}
QByteArray canonicalTaskCommand(const v1::ExecuteTaskCommandRequest& r) {
    if (!r.has_context() || !validId(r.context().request_id()) || !validId(r.robot_id()) || !validId(r.task_id()) ||
        !r.context().has_expected_version() || r.context().expected_version()==0 ||
        r.context().expected_version()>static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max()) ||
        r.reason().size()>1024 || r.reason().find(char(0))!=std::string::npos ||
        r.command()<v1::TASK_COMMAND_START || r.command()>v1::TASK_COMMAND_CANCEL) return {};
    QByteArray bytes;
    appendText(bytes,"task-command-canonical-v1");
    appendText(bytes,"/palletizing.v1.TaskService/ExecuteTaskCommand");
    appendText(bytes,r.robot_id()); appendText(bytes,r.task_id());
    appendNumber(bytes,r.context().expected_version()); appendNumber(bytes,r.command()); appendText(bytes,r.reason());
    return bytes;
}
CommandFingerprint fingerprintTaskCommand(const v1::ExecuteTaskCommandRequest& r){
    const auto bytes=canonicalTaskCommand(r);if(bytes.isEmpty())return {};
    return {true,QCryptographicHash::hash(bytes,QCryptographicHash::Sha256)};
}
ReplayDecision classifyReplay(const std::optional<QByteArray>& stored,const QByteArray& incoming) {
    if (incoming.size()!=32 || (stored && stored->size()!=32)) return ReplayDecision::InvalidFingerprint;
    if (!stored) return ReplayDecision::FirstExecution;
    return *stored==incoming ? ReplayDecision::ReplayPersisted : ReplayDecision::RejectIdReuse;
}
}
