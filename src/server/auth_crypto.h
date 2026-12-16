#pragma once
#include <QByteArray>
#include <QMap>
#include <QString>
#include <string>
namespace palletizing {
QByteArray secureRandom(int bytes);
QByteArray passwordDigest(const QByteArray& password, const QByteArray& salt, int iterations);
QByteArray sha256(const QByteArray& value);
QByteArray hmac256(const QByteArray& key, const QByteArray& value);
bool constantTimeEqual(const QByteArray&, const QByteArray&);
bool validPassword(const std::string&);
bool validUsername(const std::string&);
bool validDisplayName(const std::string&);
class AuthKeys {
public:
    // Creates only when explicitly initializing an administrator. Existing files must be private.
    bool load(const QString& path, bool createIfMissing, QString* error);
    bool available() const { return !active_.isEmpty(); }
    QString activeId() const { return active_; }
    QByteArray key(const QString& id) const { return keys_.value(id); }
    QMap<QString,QByteArray> fingerprints(const QByteArray& canonical) const;
private:
    QString active_;
    QMap<QString,QByteArray> keys_;
};
}
