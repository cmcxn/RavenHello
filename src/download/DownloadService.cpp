#include "DownloadService.h"
#include "TokenClient.h"

#include <windows.h>
#include <shlobj.h>
#include <xl_dl/xl_dl_sdk.h>

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <filesystem>

namespace {

std::string WideToUtf8(const std::wstring& value) {
    int size = WideCharToMultiByte(CP_UTF8, 0, value.c_str(), -1, nullptr, 0, nullptr, nullptr);
    if (size <= 0) return {};
    std::string result(static_cast<size_t>(size), '\0');
    WideCharToMultiByte(CP_UTF8, 0, value.c_str(), -1, &result[0], size, nullptr, nullptr);
    result.resize(size - 1);
    return result;
}

std::wstring Utf8ToWide(const std::string& value) {
    int size = MultiByteToWideChar(CP_UTF8, 0, value.c_str(), -1, nullptr, 0);
    if (size <= 0) return {};
    std::wstring result(static_cast<size_t>(size), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, value.c_str(), -1, &result[0], size);
    result.resize(size - 1);
    return result;
}

std::string KnownFolder(REFKNOWNFOLDERID id) {
    PWSTR value = nullptr;
    if (FAILED(SHGetKnownFolderPath(id, 0, nullptr, &value))) return {};
    std::string result = WideToUtf8(value);
    CoTaskMemFree(value);
    return result;
}

std::string Env(const char* name) {
    const char* value = std::getenv(name);
    return value ? value : "";
}

std::string NameFromUrl(const std::string& url) {
    size_t end = url.find_first_of("?#");
    std::string path = url.substr(0, end);
    size_t slash = path.find_last_of('/');
    std::string name = slash == std::string::npos ? path : path.substr(slash + 1);
    if (name.empty() || name == "." || name == "..") name = "download.bin";
    for (char& c : name) {
        if (c == '<' || c == '>' || c == ':' || c == '"' || c == '/' ||
            c == '\\' || c == '|' || c == '?' || c == '*') c = '_';
    }
    return name;
}

std::string TaskInfo(uint64_t id, const char* field) {
    char buffer[4096] = {};
    uint32_t length = sizeof(buffer);
    if (xl_dl_get_task_info(id, field, buffer, &length) != XL_DL_ERROR_SUCCESS) return {};
    return std::string(buffer, strnlen_s(buffer, sizeof(buffer)));
}

void EnsureDirectory(const std::string& path) {
    std::wstring wide = Utf8ToWide(path);
    if (!wide.empty()) CreateDirectoryW(wide.c_str(), nullptr);
}

}  // namespace

DownloadService::DownloadService() : defaultFolder_(KnownFolder(FOLDERID_Downloads)) {
    if (defaultFolder_.empty()) defaultFolder_ = KnownFolder(FOLDERID_Documents);

}

DownloadService::~DownloadService() { Stop(); }

void DownloadService::Start() {
    if (!worker_.joinable()) worker_ = std::thread(&DownloadService::Run, this);
}

void DownloadService::Stop() {
    stopping_ = true;
    wake_.notify_all();
    if (worker_.joinable()) worker_.join();
}

DownloadSnapshot DownloadService::GetSnapshot() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return snapshot_;
}

void DownloadService::Queue(Command command) {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        commands_.push_back(std::move(command));
    }
    wake_.notify_one();
}

bool DownloadService::AddTask(const std::string& url, const std::string& folder) {
    if (url.size() > 4096 ||
        url.rfind("https://", 0) != 0) return false;
    if (!GetSnapshot().ready) return false;
    Queue({CommandType::Add, 0, url, folder.empty() ? defaultFolder_ : folder});
    return true;
}

void DownloadService::ToggleTask(uint64_t id) { Queue({CommandType::Toggle, id, {}, {}}); }
void DownloadService::RemoveTask(uint64_t id) { Queue({CommandType::Remove, id, {}, {}}); }
void DownloadService::ClearFinished() { Queue({CommandType::Clear, 0, {}, {}}); }

void DownloadService::SetStatus(const std::string& status, bool ready) {
    std::lock_guard<std::mutex> lock(mutex_);
    snapshot_.status = status;
    snapshot_.ready = ready;
}

void DownloadService::RestoreTasks() {
    auto restore = [this](bool finished) {
        uint32_t count = 0;
        int code = finished ? xl_dl_get_finished_tasks(nullptr, &count)
                            : xl_dl_get_unfinished_tasks(nullptr, &count);
        if (code != XL_DL_ERROR_SUCCESS || count == 0 || count > 10000) return;
        std::vector<uint64_t> ids(count);
        code = finished ? xl_dl_get_finished_tasks(ids.data(), &count)
                        : xl_dl_get_unfinished_tasks(ids.data(), &count);
        if (code != XL_DL_ERROR_SUCCESS) return;
        for (uint32_t index = 0; index < count; ++index) {
            TaskView task;
            task.id = ids[index];
            task.url = TaskInfo(task.id, "url");
            task.name = TaskInfo(task.id, "save_name");
            task.folder = TaskInfo(task.id, "save_path");
            if (task.name.empty()) task.name = NameFromUrl(task.url);
            tasks_.push_back(std::move(task));
        }
    };
    restore(false);
    restore(true);
}

void DownloadService::ProcessCommand(const Command& command) {
    int code = XL_DL_ERROR_SUCCESS;
    if (command.type == CommandType::Add) {
        EnsureDirectory(command.folder);
        const std::string name = NameFromUrl(command.url);
        xl_dl_create_p2sp_info info = {};
        info.url = command.url.c_str();
        info.save_path = command.folder.c_str();
        info.save_name = name.c_str();
        uint64_t id = 0;
        code = xl_dl_create_p2sp_task(&info, &id);
        if (code == XL_DL_ERROR_SUCCESS) {
            TaskView task;
            task.id = id;
            task.name = name;
            task.url = command.url;
            task.folder = command.folder;
            tasks_.insert(tasks_.begin(), task);
            code = xl_dl_start_task(id);
        }
    } else if (command.type == CommandType::Toggle) {
        auto it = std::find_if(tasks_.begin(), tasks_.end(), [&](const TaskView& task) { return task.id == command.id; });
        if (it == tasks_.end()) return;
        code = it->state == XL_DL_TASK_STATUS_STARTED || it->state == XL_DL_TASK_STATUS_START_PENDING
            ? xl_dl_stop_task(command.id) : xl_dl_start_task(command.id);
    } else if (command.type == CommandType::Remove) {
        code = xl_dl_delete_task(command.id, 0);
        if (code == XL_DL_ERROR_SUCCESS) {
            tasks_.erase(std::remove_if(tasks_.begin(), tasks_.end(),
                [&](const TaskView& task) { return task.id == command.id; }), tasks_.end());
        }
    } else if (command.type == CommandType::Clear) {
        for (auto it = tasks_.begin(); it != tasks_.end();) {
            if (it->state == XL_DL_TASK_STATUS_SUCCEEDED &&
                xl_dl_delete_task(it->id, 0) == XL_DL_ERROR_SUCCESS) {
                it = tasks_.erase(it);
            } else {
                ++it;
            }
        }
    }
    if (code != XL_DL_ERROR_SUCCESS) SetStatus("operation error " + std::to_string(code), true);
    else SetStatus("ready", true);
}

void DownloadService::Refresh() {
    for (auto& task : tasks_) {
        xl_dl_task_state state = {};
        if (xl_dl_get_task_state(task.id, &state) == XL_DL_ERROR_SUCCESS) {
            task.total = state.total_size;
            task.downloaded = state.downloaded_size;
            task.speed = state.speed;
            task.state = state.state_code;
            task.error = state.task_err_code;
        }
    }
    std::lock_guard<std::mutex> lock(mutex_);
    snapshot_.tasks = tasks_;
}

void DownloadService::Run() {
    std::string config = KnownFolder(FOLDERID_LocalAppData);
    if (config.empty()) {
        SetStatus("local app data unavailable", false);
        return;
    }
    config += "\\MiniThunderRaven";
    EnsureDirectory(config);
    const std::string dataDirectory = config;
    EnsureDirectory(dataDirectory);
    std::string appId = Env("XL_DL_APP_ID");
    std::string apiKey = Env("XL_DL_API_KEY");
    if (appId.empty() || apiKey.empty()) {
        std::ifstream credentials(std::filesystem::path(
            Utf8ToWide(dataDirectory + "\\credentials.local")));
        std::string line;
        while (std::getline(credentials, line)) {
            const auto separator = line.find('=');
            if (separator == std::string::npos) continue;
            const auto key = line.substr(0, separator);
            const auto value = line.substr(separator + 1);
            if (key == "XL_DL_APP_ID" && appId.empty()) appId = value;
            if (key == "XL_DL_API_KEY" && apiKey.empty()) apiKey = value;
        }
    }
    if (appId.empty() || apiKey.empty()) {
        SetStatus("missing credentials", false);
        return;
    }
    config += "\\SDK";
    EnsureDirectory(config);
    EnsureDirectory(defaultFolder_);
    xl_dl_init_param init = {};
    init.app_id = appId.c_str();
    init.app_version = "1.0";
    init.cfg_path = config.c_str();
    init.save_tasks = 1;
    int code = xl_dl_init(&init);
    if (code != XL_DL_ERROR_SUCCESS && code != XL_DL_ERROR_ALREADY_INIT) {
        SetStatus("sdk init error " + std::to_string(code), false);
        return;
    }
    std::string error;
    std::string token = RequestLoginToken(apiKey, LoadProxySettings(), error);
    if (token.empty()) {
        SetStatus(error, false);
        xl_dl_uninit();
        return;
    }
    char session[XL_DL_MAX_SESSION_ID_LEN] = {};
    code = xl_dl_login(token.c_str(), session);
    if (code != XL_DL_ERROR_SUCCESS) {
        SetStatus("sdk login error " + std::to_string(code), false);
        xl_dl_uninit();
        return;
    }
    RestoreTasks();
    SetStatus("ready", true);
    Refresh();
    while (!stopping_) {
        std::deque<Command> pending;
        {
            std::unique_lock<std::mutex> lock(mutex_);
            wake_.wait_for(lock, std::chrono::milliseconds(600),
                [this] { return stopping_ || !commands_.empty(); });
            if (stopping_) break;
            pending.swap(commands_);
        }
        for (const auto& command : pending) ProcessCommand(command);
        Refresh();
    }
    xl_dl_uninit();
}
