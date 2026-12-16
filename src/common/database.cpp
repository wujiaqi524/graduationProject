#include "common/database.h"
#include <QSqlError>
#include <QSqlQuery>
#include <QUuid>
namespace palletizing {
bool withSqliteDatabase(const QString& path, QString* error,
                        const std::function<bool(QSqlDatabase&, QString*)>& action) {
    QString localError;
    if (!error) error = &localError;
    error->clear();
    const auto name = QUuid::createUuid().toString(QUuid::WithoutBraces);
    struct RemoveConnection { QString name; ~RemoveConnection() { QSqlDatabase::removeDatabase(name); } } remove{name};
    bool ok = false;
    {
        auto db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), name);
        db.setDatabaseName(path);
        db.setConnectOptions(QStringLiteral("QSQLITE_BUSY_TIMEOUT=2000"));
        if (!db.open()) *error = db.lastError().text();
        else {
            QSqlQuery query(db);
            if (!query.exec(QStringLiteral("PRAGMA foreign_keys=ON"))) *error = query.lastError().text();
            else ok = action(db, error);
        }
        db.close();
    }
    return ok;
}
}
