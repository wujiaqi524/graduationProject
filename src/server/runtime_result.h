#pragma once
#include <QString>
#include <QVariant>
#include <utility>
namespace palletizing {
enum class RuntimeCode { Ok, InvalidConfiguration, StorageFailure, QueueFull, Stopping, ExecutionFailure };
inline const char* runtimeCodeName(RuntimeCode code) {
    switch (code) {
    case RuntimeCode::Ok: return "OK";
    case RuntimeCode::InvalidConfiguration: return "INVALID_CONFIGURATION";
    case RuntimeCode::StorageFailure: return "STORAGE_FAILURE";
    case RuntimeCode::QueueFull: return "QUEUE_FULL";
    case RuntimeCode::Stopping: return "STOPPING";
    case RuntimeCode::ExecutionFailure: return "EXECUTION_FAILURE";
    }
    return "UNKNOWN";
}
struct RuntimeResult {
    RuntimeCode code = RuntimeCode::Ok;
    QString message;
    QVariant value;
    bool ok() const { return code == RuntimeCode::Ok; }
    static RuntimeResult success(QVariant v = {}) { return {RuntimeCode::Ok, {}, std::move(v)}; }
    static RuntimeResult failure(RuntimeCode c, QString m) { return {c, std::move(m), {}}; }
};
}
