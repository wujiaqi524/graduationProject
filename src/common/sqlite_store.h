#pragma once
#include <QString>
namespace palletizing {
// Each call owns a connection on the calling thread and closes/removes it before returning.
bool writeSetting(const QString& path, const QString& key, const QString& value, QString* error);
bool readSetting(const QString& path, const QString& key, QString* value, QString* error);
}
