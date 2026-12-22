#pragma once
#include "palletizing/v1/management.pb.h"
#include <QByteArray>
#include <optional>
namespace palletizing {
struct CommandFingerprint { bool valid = false; QByteArray sha256; };
QByteArray canonicalTaskCommand(const v1::ExecuteTaskCommandRequest&);
CommandFingerprint fingerprintTaskCommand(const v1::ExecuteTaskCommandRequest&);
enum class ReplayDecision { FirstExecution, ReplayPersisted, RejectIdReuse, InvalidFingerprint };
ReplayDecision classifyReplay(const std::optional<QByteArray>& storedSha256, const QByteArray& incomingSha256);
}
