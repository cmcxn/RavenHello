#pragma once

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

struct TaskView {
    uint64_t id = 0;
    std::string name;
    std::string url;
    std::string folder;
    uint64_t total = 0;
    uint64_t downloaded = 0;
    uint64_t speed = 0;
    int state = 0;
    uint32_t error = 0;
};

struct DownloadSnapshot {
    bool ready = false;
    std::string status = "connecting";
    std::vector<TaskView> tasks;
};

class DownloadService {
public:
    DownloadService();
    ~DownloadService();
    void Start();
    void Stop();
    DownloadSnapshot GetSnapshot() const;
    bool AddTask(const std::string& url, const std::string& folder);
    void ToggleTask(uint64_t id);
    void RemoveTask(uint64_t id);
    void ClearFinished();
    const std::string& DefaultFolder() const { return defaultFolder_; }

private:
    enum class CommandType { Add, Toggle, Remove, Clear };
    struct Command {
        CommandType type;
        uint64_t id = 0;
        std::string url;
        std::string folder;
    };
    void Queue(Command command);
    void Run();
    void RestoreTasks();
    void ProcessCommand(const Command& command);
    void Refresh();
    void SetStatus(const std::string& status, bool ready);

    std::string defaultFolder_;
    mutable std::mutex mutex_;
    std::condition_variable wake_;
    std::deque<Command> commands_;
    DownloadSnapshot snapshot_;
    std::vector<TaskView> tasks_;
    std::thread worker_;
    std::atomic<bool> stopping_{false};
};
