#include "server/structured_logger.h"
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSet>
#include <QUuid>
namespace palletizing {
bool StructuredLogger::ownedLog(const QString& path) {
    QFile probe(path);
    if (!probe.exists()) return true;
    if (!probe.open(QIODevice::ReadOnly)) return false;
    if (probe.size() == 0) return true;
    const auto first = probe.readLine(16385);
    if (first.size() > 16384) return false;
    const auto doc = QJsonDocument::fromJson(first);
    return doc.isObject() && doc.object()["component"].toString() == "palletizing_server"
        && doc.object()["event"].isString() && doc.object()["time_utc"].isString();
}
bool StructuredLogger::open(const QString& path, qint64 maxBytes, int backups, QString* error) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (maxBytes < 256 || backups < 1 || backups > 10 || !QDir().mkpath(QFileInfo(path).absolutePath()) || !ownedLog(path)) {
        if (error) *error = "Invalid log settings, unwritable directory or non-log file";
        return false;
    }
    path_ = path; maxBytes_ = maxBytes; backups_ = backups;
    bootId_ = QUuid::createUuid().toString(QUuid::WithoutBraces);
    file_.setFileName(path);
    if (!file_.open(QIODevice::WriteOnly | QIODevice::Append)) {
        if (error) *error = "Cannot open structured log file";
        return false;
    }
    return true;
}
bool StructuredLogger::rotate() {
    const auto last = path_ + '.' + QString::number(backups_);
    // Refuse to remove or rename somebody else's file at a backup name.
    for (int i = 1; i <= backups_; ++i) if (!ownedLog(path_ + '.' + QString::number(i))) return false;
    file_.close();
    if (QFile::exists(last) && !QFile::remove(last)) return false;
    for (int i = backups_ - 1; i >= 1; --i) {
        const auto from = path_ + '.' + QString::number(i), to = path_ + '.' + QString::number(i+1);
        if (QFile::exists(from) && !QFile::rename(from, to)) return false;
    }
    if (QFile::exists(path_) && !QFile::rename(path_, path_ + ".1")) return false;
    file_.setFileName(path_);
    return file_.open(QIODevice::WriteOnly | QIODevice::Append);
}
bool StructuredLogger::write(const QString& level, const QString& event, const QJsonObject& fields) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!file_.isOpen() || !QSet<QString>{"info","warn","error"}.contains(level) ||
        !QRegularExpression(QStringLiteral("^[a-z0-9_.-]{1,64}$")).match(event).hasMatch()) return false;
    static const QSet<QString> allowed{"endpoint","version","protocol_major","robot_count","schema_version","platform_os","platform_arch","pointer_bits",
        "error_code","reason_code","queue_capacity","busy_timeout_ms","duration_ms","actor_id","robot_id","task_id","request_id"};
    QJsonObject safe;
    for (auto i = fields.begin(); i != fields.end(); ++i) {
        if (!allowed.contains(i.key())) continue;
        if (i.value().isString()) safe[i.key()] = i.value().toString().left(256);
        else if (i.value().isBool() || i.value().isDouble()) safe[i.key()] = i.value();
    }
    const QJsonObject record{{"component","palletizing_server"},{"time_utc",QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs)},
                             {"boot_id",bootId_},{"level",level},{"event",event},{"fields",safe}};
    const auto bytes = QJsonDocument(record).toJson(QJsonDocument::Compact) + '\n';
    if (bytes.size() > maxBytes_) return false;
    if (file_.size() + bytes.size() > maxBytes_ && !rotate()) return false;
    return file_.write(bytes) == bytes.size() && file_.flush();
}
}
