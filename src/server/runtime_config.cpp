#include "server/runtime_config.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QRegularExpression>
#include <QSet>
#include <QStandardPaths>
#include <QCryptographicHash>
#include <cmath>
namespace palletizing {
namespace {
QString absolute(const QString& path, const QString& base) {
    return QDir::cleanPath(QFileInfo(path).isAbsolute() ? path : QDir(base).absoluteFilePath(path));
}
bool samePath(const QString& a, const QString& b) {
    auto left = QFileInfo(a).canonicalFilePath(), right = QFileInfo(b).canonicalFilePath();
    if (left.isEmpty()) left = QDir::cleanPath(a);
    if (right.isEmpty()) right = QDir::cleanPath(b);
#ifdef Q_OS_WIN
    return left.compare(right, Qt::CaseInsensitive) == 0;
#else
    return left == right;
#endif
}
}
RuntimeResult loadServerConfig(const QString& filename, const QMap<QString, QString>& overrides, ServerConfig* out) {
    const auto bad = [](const QString& key) {
        return RuntimeResult::failure(RuntimeCode::InvalidConfiguration, QStringLiteral("Invalid configuration field: ") + key);
    };
    if (!out) return bad("output");
    QJsonObject object;
    QString configBase = QDir::currentPath();
    if (!filename.isEmpty()) {
        QFile file(filename);
        if (!file.open(QIODevice::ReadOnly)) return bad("config_file (cannot open)");
        if (file.size() > 65536) return bad("config_file (maximum 64 KiB)");
        QJsonParseError error;
        const auto document = QJsonDocument::fromJson(file.readAll(), &error);
        if (error.error != QJsonParseError::NoError || !document.isObject()) return bad("config_file (expected JSON object)");
        object = document.object();
        configBase = QFileInfo(filename).absolutePath();
    }
    const QSet<QString> keys{"listen","data_directory","database","log_file","log_max_bytes","log_backups",
                             "db_queue_capacity","db_busy_timeout_ms","run_for_ms","shutdown_grace_ms","auth_key_file","password_iterations","session_ttl_seconds","robots","simulation"};
    for (auto i = object.begin(); i != object.end(); ++i) if (!keys.contains(i.key())) return bad("unknown_field");
    for (auto i = overrides.begin(); i != overrides.end(); ++i) if (!keys.contains(i.key())) return bad("unknown_override");
    if(overrides.contains("simulation"))return bad("simulation (JSON configuration only)");
    if(overrides.contains("robots"))return bad("robots (JSON configuration only)");
    ServerConfig config;
    auto string = [&](const QString& key, const QString& fallback, QString* value) {
        if (object.contains(key) && (!object[key].isString() || object[key].toString().isEmpty())) return false;
        *value = object.contains(key) ? object[key].toString() : fallback;
        if (overrides.contains(key)) *value = overrides[key];
        return !value->isEmpty() && !value->contains(QChar(0));
    };
    auto number = [&](const QString& key, qint64 minimum, qint64 maximum, qint64 fallback, qint64* value) {
        double n = double(fallback);
        if (object.contains(key)) {
            if (!object[key].isDouble()) return false;
            n = object[key].toDouble();
            if (!std::isfinite(n) || n != std::floor(n) || n < double(minimum) || n > double(maximum)) return false;
        }
        *value = static_cast<qint64>(n);
        if (overrides.contains(key)) {
            bool ok = false; *value = overrides[key].toLongLong(&ok);
            if (!ok) return false;
        }
        return *value >= minimum && *value <= maximum;
    };
    if (!string("listen", config.listen, &config.listen) ||
        !QRegularExpression(QStringLiteral("^127[.]0[.]0[.]1:([0-9]{1,5})$")).match(config.listen).hasMatch() ||
        config.listen.section(':', -1).toUInt() > 65535) return bad("listen (loopback IPv4 required)");
    QString directory, database;
    if (!string("data_directory", "runtime", &directory)) return bad("data_directory");
    config.dataDirectory = absolute(directory, overrides.contains("data_directory") ? QDir::currentPath() : configBase);
    if (!string("database", "server.db", &database) || database == ":memory:" || database.startsWith("file:")) return bad("database");
    config.databasePath = absolute(database, overrides.contains("database") ? QDir::currentPath() : config.dataDirectory);
    if (object.contains("log_file") || overrides.contains("log_file")) {
        QString log;
        if (!string("log_file", {}, &log)) return bad("log_file");
        config.logPath = absolute(log, overrides.contains("log_file") ? QDir::currentPath() : config.dataDirectory);
    } else {
        const QFileInfo db(config.databasePath);
        config.logPath = QDir(db.absolutePath()).filePath(db.completeBaseName() + ".jsonl");
    }
    if (samePath(config.databasePath, config.logPath)) return bad("log_file (must differ from database)");
    if(object.contains("auth_key_file") || overrides.contains("auth_key_file")) {
        QString key;
        if(!string("auth_key_file",{},&key))return bad("auth_key_file");
        config.authKeyPath=absolute(key,overrides.contains("auth_key_file")?QDir::currentPath():config.dataDirectory);
    } else {
        const auto keyDirectory=QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
        auto identity=config.databasePath;
#ifdef Q_OS_WIN
        identity=identity.toCaseFolded();
#endif
        const auto id=QCryptographicHash::hash(identity.toUtf8(),QCryptographicHash::Sha256).toHex();
        config.authKeyPath=QDir(keyDirectory).filePath("auth/"+QString::fromLatin1(id)+".json");
    }
    if(samePath(config.authKeyPath,config.databasePath)||samePath(config.authKeyPath,config.logPath))return bad("auth_key_file (must differ from database/log)");
    for(const auto& suffix:{QStringLiteral(""),QStringLiteral("-wal"),QStringLiteral("-shm"),QStringLiteral("-journal")})
        if(samePath(config.authKeyPath,config.databasePath+suffix)||samePath(config.logPath,config.databasePath+suffix))return bad("storage_paths (database and sidecars reserved)");
    for(int i=1;i<=10;++i)if(samePath(config.authKeyPath,config.logPath+'.'+QString::number(i)))return bad("auth_key_file (log backup path reserved)");
    qint64 n;
    if (!number("log_max_bytes", 1024, 16*1024*1024, config.logMaxBytes, &config.logMaxBytes)) return bad("log_max_bytes");
    if (!number("log_backups", 1, 10, config.logBackups, &n)) return bad("log_backups");
    config.logBackups = int(n);
    if (!number("db_queue_capacity", 1, 4096, config.queueCapacity, &n)) return bad("db_queue_capacity");
    config.queueCapacity = int(n);
    if (!number("db_busy_timeout_ms", 1, 10000, config.busyTimeoutMs, &n)) return bad("db_busy_timeout_ms");
    config.busyTimeoutMs = int(n);
    if (!number("shutdown_grace_ms", 100, 10000, config.shutdownGraceMs, &n)) return bad("shutdown_grace_ms");
    config.shutdownGraceMs = int(n);
    if (!number("run_for_ms", 0, 86400000, config.runForMs, &config.runForMs)) return bad("run_for_ms");
    if(!number("password_iterations",600000,5000000,config.passwordIterations,&n))return bad("password_iterations");
    config.passwordIterations=int(n);
    if(!number("session_ttl_seconds",1,86400,config.sessionTtlSeconds,&config.sessionTtlSeconds))return bad("session_ttl_seconds");
    if(object.contains("robots")) {const auto parsed=parseRobotConfiguration(object["robots"],&config.robots);if(!parsed.ok())return parsed;}
    if(object.contains("simulation")) {
        if(!object["simulation"].isObject())return bad("simulation");
        const auto sim=object["simulation"].toObject();
        for(auto i=sim.begin();i!=sim.end();++i)if(i.key()!="seed"&&i.key()!="tick_ms"&&i.key()!="commit_placements")return bad("simulation.unknown_field");
        if(sim.contains("commit_placements")) {
            if(!sim["commit_placements"].isBool())return bad("simulation.commit_placements");
            config.simulationCommitPlacements=sim["commit_placements"].toBool();
        }
        if(sim.contains("seed")) {
            const auto text=sim["seed"].toString();bool ok=false;const auto seed=text.toULongLong(&ok);
            if(!sim["seed"].isString()||!ok||QString::number(seed)!=text)return bad("simulation.seed (canonical uint64 string required)");
            config.simulationSeed=seed;
        }
        if(sim.contains("tick_ms")) {
            const auto tick=sim["tick_ms"].toDouble(-1);
            if(!sim["tick_ms"].isDouble()||!std::isfinite(tick)||tick!=std::floor(tick)||tick<10||tick>1000)return bad("simulation.tick_ms");
            config.simulationTickMs=int(tick);
        }
    }
    *out = std::move(config);
    return RuntimeResult::success();
}
}
