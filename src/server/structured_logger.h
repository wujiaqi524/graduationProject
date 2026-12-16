#pragma once
#include <QFile>
#include <QJsonObject>
#include <mutex>
namespace palletizing {
// Only approved scalar context fields are persisted. Never pass raw requests, SQL or exception bodies.
class StructuredLogger {
public:
    bool open(const QString& path, qint64 maxBytes, int backups, QString* error);
    bool write(const QString& level, const QString& event, const QJsonObject& fields = {});
private:
    static bool ownedLog(const QString& path);
    bool rotate();
    QFile file_;
    QString path_, bootId_;
    qint64 maxBytes_ = 0;
    int backups_ = 0;
    std::mutex mutex_;
};
}
