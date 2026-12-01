#include "common/sqlite_store.h"
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QUuid>
#include <QVariant>
#include <functional>
namespace palletizing {
namespace {
bool withDatabase(const QString& path, QString* error,
                  const std::function<bool(QSqlDatabase&, QString*)>& action) {
    const auto name = QUuid::createUuid().toString(QUuid::WithoutBraces);
    bool ok = false;
    {
        auto db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), name);
        db.setDatabaseName(path);
        db.setConnectOptions(QStringLiteral("QSQLITE_BUSY_TIMEOUT=2000"));
        if (!db.open()) *error = db.lastError().text();
        else ok = action(db, error);
        db.close();
    }
    QSqlDatabase::removeDatabase(name);
    return ok;
}
}
bool writeSetting(const QString& path, const QString& key, const QString& value, QString* error) {
    return withDatabase(path, error, [&](QSqlDatabase& db, QString* e) {
        if (!db.transaction()) { *e = db.lastError().text(); return false; }
        QSqlQuery query(db);
        bool ok = query.exec(QStringLiteral("CREATE TABLE IF NOT EXISTS bootstrap_settings ("
                                            "key TEXT PRIMARY KEY, value TEXT NOT NULL)"));
        if (ok) {
            query.prepare(QStringLiteral("INSERT INTO bootstrap_settings(key,value) VALUES(?,?) "
                                         "ON CONFLICT(key) DO UPDATE SET value=excluded.value"));
            query.addBindValue(key);
            query.addBindValue(value);
            ok = query.exec();
        }
        if (!ok) { *e = query.lastError().text(); db.rollback(); return false; }
        if (!db.commit()) { *e = db.lastError().text(); db.rollback(); return false; }
        return true;
    });
}
bool readSetting(const QString& path, const QString& key, QString* value, QString* error) {
    return withDatabase(path, error, [&](QSqlDatabase& db, QString* e) {
        QSqlQuery query(db);
        query.prepare(QStringLiteral("SELECT value FROM bootstrap_settings WHERE key=?"));
        query.addBindValue(key);
        if (!query.exec()) { *e = query.lastError().text(); return false; }
        if (!query.next()) { *e = QStringLiteral("Setting not found: ") + key; return false; }
        *value = query.value(0).toString();
        return true;
    });
}
}
