#pragma once
#include <QSqlDatabase>
#include <QString>
#include <functional>
namespace palletizing {
// Own, use, close and remove a unique Qt SQL connection on the calling thread.
bool withSqliteDatabase(const QString& path, QString* error,
                        const std::function<bool(QSqlDatabase&, QString*)>& action);
}
