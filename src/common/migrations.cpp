#include "common/migrations.h"
#include "common/database.h"
#include <QCryptographicHash>
#include <QDateTime>
#include <QFile>
#include <QSqlError>
#include <QSqlQuery>
#include <QVariant>
// Referencing the RCC initializer ensures the resource object is linked from the static library.
static void initializeMigrationResources() { Q_INIT_RESOURCE(migrations); }
namespace palletizing {
QString Migration::checksum() const {
    QCryptographicHash hash(QCryptographicHash::Sha256);
    for (const auto& sql : statements) {
        const auto bytes = sql.toUtf8();
        hash.addData(QByteArray::number(bytes.size()) + ':'); hash.addData(bytes);
    }
    return QString::fromLatin1(hash.result().toHex());
}
QList<Migration> bundledMigrations(DatabaseKind kind) {
    static const bool resourcesReady = [] { initializeMigrationResources(); return true; }();
    (void)resourcesReady;
    const auto directory = kind == DatabaseKind::Server ? QStringLiteral("server") : QStringLiteral("client");
    struct Bundle { int version; QString name, file; };
    QList<Bundle> bundles{{1,directory+"_initial", "001_initial.sql"}};
    if(kind==DatabaseKind::Server){bundles.append({2,"server_task_guards","002_task_guards.sql"});bundles.append({3,"server_task_command_clock","003_task_command_clock.sql"});bundles.append({4,"server_task_production","004_task_production.sql"});}
    QList<Migration> result;
    for(const auto& bundle:bundles){
        QFile file(QStringLiteral(":/migrations/%1/%2").arg(directory,bundle.file));
        if(!file.open(QIODevice::ReadOnly))return {};
        const auto text=QString::fromUtf8(file.readAll()).replace(QStringLiteral("\r\n"),QStringLiteral("\n"));
        auto statements=text.split(QStringLiteral("-- @statement\n"),Qt::SkipEmptyParts);
        for(auto& statement:statements)statement=statement.trimmed();
        statements.removeAll(QString{});
        result.append({bundle.version,bundle.name,statements});
    }
    return result;
}
bool migrateDatabase(QSqlDatabase& db, DatabaseKind kind, const QList<Migration>& migrations, QString* error) {
    QString localError;
    if (!error) error = &localError;
    error->clear();
    auto fail = [&](const QString& message) { *error = message; return false; };
    if (kind != DatabaseKind::Server && kind != DatabaseKind::Client) return fail("Invalid database kind");
    if (!db.isOpen() || db.driverName() != "QSQLITE") return fail("An open SQLite connection is required");
    if (migrations.isEmpty()) return fail("No migrations supplied");
    int expected = 1;
    for (const auto& migration : migrations)
        if (migration.version != expected++ || migration.name.isEmpty() || migration.statements.isEmpty())
            return fail("Migrations must be a nonempty, contiguous sequence starting at version 1");
    QSqlQuery query(db);
    if (!query.exec("PRAGMA foreign_keys=ON") || !query.exec("PRAGMA foreign_keys") || !query.next() || query.value(0).toInt() != 1)
        return fail("foreign_keys must be enabled before opening a transaction");
    query.finish();
    if (!query.exec("BEGIN IMMEDIATE")) return fail(query.lastError().text());
    struct Rollback {
        QSqlDatabase& db; bool committed = false;
        ~Rollback() { if (!committed) { QSqlQuery rollback(db); rollback.exec("ROLLBACK"); } }
    } transaction{db};
    auto exec = [&](const QString& sql) {
        if (query.exec(sql)) return true;
        *error = query.lastError().text(); return false;
    };
    if (!exec("PRAGMA application_id") || !query.next()) return false;
    const int applicationId = query.value(0).toInt();
    const int expectedId = kind == DatabaseKind::Server ? 0x47505356 : 0x4750434c;
    if (applicationId != 0 && applicationId != expectedId) return fail("Database kind/application_id mismatch");
    if (!exec("PRAGMA user_version") || !query.next()) return false;
    const int userVersion = query.value(0).toInt();
    if (userVersion < 0 || userVersion > migrations.back().version) return fail("Database schema is newer than this program");
    if (applicationId == 0) {
        if (userVersion != 0) return fail("Unstamped database has a nonzero schema version");
        if (!exec("SELECT name FROM sqlite_master WHERE type='table' AND name NOT LIKE 'sqlite_%'")) return false;
        while (query.next())
            if (query.value(0).toString() != "bootstrap_settings") return fail("Unknown unstamped database; refusing adoption");
    }
    if (!exec("CREATE TABLE IF NOT EXISTS schema_migrations (version INTEGER PRIMARY KEY, name TEXT NOT NULL, checksum TEXT NOT NULL, applied_at_ms INTEGER NOT NULL) STRICT")) return false;
    if (!exec("SELECT version,name,checksum FROM schema_migrations ORDER BY version")) return false;
    int applied = 0;
    while (query.next()) {
        if (applied >= migrations.size() || query.value(0).toInt() != applied + 1 ||
            query.value(1).toString() != migrations[applied].name || query.value(2).toString() != migrations[applied].checksum())
            return fail("Migration history/checksum mismatch");
        ++applied;
    }
    query.finish();
    if (applied != userVersion || (applicationId == expectedId && applied == 0)) return fail("Migration ledger disagrees with schema version");
    for (int i = applied; i < migrations.size(); ++i) {
        const auto& migration = migrations[i];
        for (const auto& statement : migration.statements) {
            if (!exec(statement)) { *error = QStringLiteral("Migration %1: %2").arg(migration.version).arg(*error); return false; }
        }
        query.prepare("INSERT INTO schema_migrations(version,name,checksum,applied_at_ms) VALUES(?,?,?,?)");
        query.addBindValue(migration.version); query.addBindValue(migration.name);
        query.addBindValue(migration.checksum()); query.addBindValue(QDateTime::currentMSecsSinceEpoch());
        if (!query.exec()) return fail(query.lastError().text());
    }
    if (!exec(QStringLiteral("PRAGMA application_id=%1").arg(expectedId)) ||
        !exec(QStringLiteral("PRAGMA user_version=%1").arg(migrations.back().version)) || !exec("COMMIT")) return false;
    transaction.committed = true;
    // WAL is a connection/database deployment setting, deliberately outside the schema transaction.
    // It is configured by the runtime database executor in S16 after storage-policy validation.
    return true;
}
bool initializeDatabase(const QString& path, DatabaseKind kind, QString* error) {
    return withSqliteDatabase(path, error, [&](QSqlDatabase& db, QString* e) {
        return migrateDatabase(db, kind, bundledMigrations(kind), e);
    });
}
}
