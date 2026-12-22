#pragma once
#include "server/runtime_result.h"
#include "common/migrations.h"
#include <condition_variable>
#include <deque>
#include <functional>
#include <future>
#include <mutex>
#include <thread>
namespace palletizing {
enum class DatabaseWorkMode { ReadOnly, WriteTransaction };
class DatabaseExecutor {
public:
    using Work = std::function<RuntimeResult(QSqlDatabase&)>;
    using AfterCommit = std::function<void()>; // Actor-thread publication: bounded and nonthrowing.
    DatabaseExecutor(QString path, DatabaseKind kind, std::size_t capacity = 128, int busyTimeoutMs = 2000);
    ~DatabaseExecutor();
    DatabaseExecutor(const DatabaseExecutor&) = delete;
    DatabaseExecutor& operator=(const DatabaseExecutor&) = delete;
    const RuntimeResult& startupResult() const { return startup_; }
    std::future<RuntimeResult> submit(Work work, DatabaseWorkMode mode = DatabaseWorkMode::WriteTransaction, AfterCommit afterCommit = {});
    // Owner-thread operation: cancel queued work, finish the current callback, close SQL on its thread.
    // Callbacks must be bounded SQL/CPU work, must not control transactions or retain SQL handles.
    void shutdown();
private:
    struct Job { Work work; DatabaseWorkMode mode; AfterCommit afterCommit; std::promise<RuntimeResult> result; };
    void run(QString path, DatabaseKind kind, int busyTimeoutMs, std::promise<RuntimeResult> ready);
    RuntimeResult execute(QSqlDatabase&, Job&);
    std::size_t capacity_;
    std::mutex mutex_;
    std::condition_variable changed_;
    std::deque<Job> queue_;
    bool accepting_ = false, stopping_ = false;
    std::thread::id workerId_;
    std::thread worker_;
    RuntimeResult startup_;
};
}
