#include "server/database_executor.h"
#include "common/database.h"
#include <QSqlQuery>
#include <QVariantMap>
#include <stdexcept>
namespace palletizing {
namespace {
RuntimeResult stopped() { return RuntimeResult::failure(RuntimeCode::Stopping, "Database executor is stopping"); }
RuntimeResult storage(const QString& message) { return RuntimeResult::failure(RuntimeCode::StorageFailure, message); }
}
DatabaseExecutor::DatabaseExecutor(QString path, DatabaseKind kind, std::size_t capacity, int busyTimeoutMs)
    : capacity_(capacity) {
    if (capacity < 1 || capacity > 4096 || busyTimeoutMs < 1 || busyTimeoutMs > 10000) {
        startup_ = RuntimeResult::failure(RuntimeCode::InvalidConfiguration, "Invalid database executor limits"); return;
    }
    std::promise<RuntimeResult> ready; auto future = ready.get_future();
    worker_ = std::thread(&DatabaseExecutor::run, this, std::move(path), kind, busyTimeoutMs, std::move(ready));
    startup_ = future.get();
}
DatabaseExecutor::~DatabaseExecutor() { shutdown(); }
std::future<RuntimeResult> DatabaseExecutor::submit(Work work, DatabaseWorkMode mode, AfterCommit afterCommit) {
    Job job{std::move(work), mode, std::move(afterCommit), {}}; auto future = job.result.get_future();
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!startup_.ok()) job.result.set_value(storage("Database executor did not start"));
        else if (!accepting_ || stopping_) job.result.set_value(stopped());
        else if ((!job.work || (job.afterCommit && mode!=DatabaseWorkMode::WriteTransaction)) || workerId_ == std::this_thread::get_id())
            job.result.set_value(RuntimeResult::failure(RuntimeCode::ExecutionFailure, "Invalid or recursive database job"));
        else if (queue_.size() >= capacity_)
            job.result.set_value(RuntimeResult::failure(RuntimeCode::QueueFull, "Database queue is full"));
        else { queue_.push_back(std::move(job)); changed_.notify_one(); }
    }
    return future;
}
void DatabaseExecutor::shutdown() {
    std::deque<Job> cancelled;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        accepting_ = false; stopping_ = true; cancelled.swap(queue_);
    }
    for (auto& job : cancelled) job.result.set_value(stopped());
    changed_.notify_all();
    if (worker_.joinable()) worker_.join();
}
RuntimeResult DatabaseExecutor::execute(QSqlDatabase& db, Job& job) {
    QSqlQuery control(db);
    const bool write = job.mode == DatabaseWorkMode::WriteTransaction;
    if (!control.exec(write ? "PRAGMA query_only=OFF" : "PRAGMA query_only=ON")) return storage("Cannot set SQL access mode");
    bool transaction = false;
    RuntimeResult result;
    try {
        if (write && !control.exec("BEGIN IMMEDIATE")) result = storage("Cannot begin database transaction");
        else {
            transaction = write;
            result = job.work(db);
            if (transaction && result.ok()) {
                if (!control.exec("COMMIT")) result = storage("Database commit failed");
                else {
                    transaction = false;
                    if(job.afterCommit) {
                        try{job.afterCommit();}catch(...){result=RuntimeResult::failure(RuntimeCode::ExecutionFailure,"Database committed but publication failed");}
                    }
                }
            }
        }
    } catch (...) {
        // Exception text may contain a password or bound SQL data; never propagate it.
        result = RuntimeResult::failure(RuntimeCode::ExecutionFailure, "Database callback failed");
    }
    if (transaction && !control.exec("ROLLBACK")) result = storage("Database rollback failed");
    if (!control.exec("PRAGMA query_only=OFF")) result = storage("Cannot restore SQL access mode");
    return result;
}
void DatabaseExecutor::run(QString path, DatabaseKind kind, int busyTimeoutMs, std::promise<RuntimeResult> ready) {
    bool announced = false;
    QString error;
    try {
        const bool opened = withSqliteDatabase(path, &error, [&](QSqlDatabase& db, QString* e) {
            QSqlQuery query(db);
            if (!query.exec(QStringLiteral("PRAGMA busy_timeout=%1").arg(busyTimeoutMs))) { *e = "Cannot set database busy timeout"; return false; }
            if (!migrateDatabase(db, kind, bundledMigrations(kind), e)) return false;
            if (!query.exec("PRAGMA journal_mode=WAL") || !query.next() || query.value(0).toString().toLower() != "wal") {
                *e = "Cannot enable SQLite WAL mode"; return false;
            }
            query.finish();
            if (!query.exec("PRAGMA synchronous=FULL")) { *e = "Cannot enable durable SQLite synchronization"; return false; }
            if (!query.exec("PRAGMA quick_check") || !query.next() || query.value(0).toString() != "ok") {
                *e = "Database integrity check failed"; return false;
            }
            query.finish();
            if (!query.exec("SELECT sqlite_version()") || !query.next()) { *e = "Cannot query SQLite version"; return false; }
            const auto sqliteVersion = query.value(0).toString(); query.finish();
            if (!query.exec("PRAGMA user_version") || !query.next()) { *e = "Cannot query schema version"; return false; }
            const auto schemaVersion = query.value(0).toInt(); query.finish();
            {
                std::lock_guard<std::mutex> lock(mutex_);
                workerId_ = std::this_thread::get_id(); accepting_ = true;
            }
            ready.set_value(RuntimeResult::success(QVariantMap{{"sqlite_version",sqliteVersion},{"schema_version",schemaVersion},
                                                            {"journal_mode","wal"},{"synchronous",2}}));
            announced = true;
            for (;;) {
                Job job;
                {
                    std::unique_lock<std::mutex> lock(mutex_);
                    changed_.wait(lock, [&] { return stopping_ || !queue_.empty(); });
                    if (stopping_) break;
                    job = std::move(queue_.front()); queue_.pop_front();
                }
                job.result.set_value(execute(db, job));
            }
            return true;
        });
        if (!announced) { ready.set_value(storage(opened ? "Database worker failed to initialize" : error)); announced = true; }
    } catch (...) {
        if (!announced) { ready.set_value(storage("Database initialization failed")); announced = true; }
    }
    std::deque<Job> cancelled;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        accepting_ = false; stopping_ = true; cancelled.swap(queue_);
    }
    for (auto& job : cancelled) job.result.set_value(stopped());
}
}
