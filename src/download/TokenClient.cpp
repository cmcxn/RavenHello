#include "TokenClient.h"

#include <windows.h>
#include <winhttp.h>
#include <shlobj.h>

#include <xl_dl/detail/json.hpp>

#include <string>
#include <filesystem>
#include <fstream>

namespace {

struct HttpHandle {
    HINTERNET value = nullptr;
    ~HttpHandle() { if (value) WinHttpCloseHandle(value); }
};

std::wstring Utf8ToWide(const std::string& value) {
    int length = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, value.c_str(), -1, nullptr, 0);
    if (length <= 0) return L"";
    std::wstring result(static_cast<size_t>(length), L'\0');
    MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, value.c_str(), -1, &result[0], length);
    result.resize(static_cast<size_t>(length - 1));
    return result;
}

std::wstring GetEnv(const wchar_t* name) {
    DWORD length = GetEnvironmentVariableW(name, nullptr, 0);
    if (length == 0) return L"";
    std::wstring value(length, L'\0');
    GetEnvironmentVariableW(name, &value[0], length);
    value.resize(length - 1);
    return value;
}

std::filesystem::path ProxyPath() {
    const std::wstring bundle = GetEnv(L"MINITHUNDER_BUNDLE_CONFIG");
    if (!bundle.empty()) return std::filesystem::path(bundle).parent_path() / L"proxy.conf";
    PWSTR local = nullptr;
    if (FAILED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &local))) return {};
    std::filesystem::path path = std::filesystem::path(local) / L"MiniThunderRaven" / L"proxy.conf";
    CoTaskMemFree(local);
    return path;
}

bool OpenSession(const ProxySettings& settings, HttpHandle& session, std::string& error) {
    const std::wstring wide = Utf8ToWide(settings.address);
    session.value = WinHttpOpen(L"MiniThunder/1.0",
        settings.enabled ? WINHTTP_ACCESS_TYPE_NAMED_PROXY : WINHTTP_ACCESS_TYPE_NO_PROXY,
        settings.enabled ? wide.c_str() : WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!session.value) {
        error = "WinHTTP open failed: " + std::to_string(GetLastError());
        return false;
    }
    WinHttpSetTimeouts(session.value, 5000, 5000, 10000, 10000);
    return true;
}

}  // namespace

bool ValidProxyAddress(const std::string& proxy) {
    if (proxy.empty()) return true;
    const size_t separator = proxy.rfind(':');
    if (separator == std::string::npos || separator == 0 || separator + 1 == proxy.size() ||
        proxy.size() > 255) return false;
    for (size_t i = 0; i < separator; ++i) {
        const unsigned char c = static_cast<unsigned char>(proxy[i]);
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
              (c >= '0' && c <= '9') || c == '.' || c == '-')) return false;
    }
    unsigned int port = 0;
    for (size_t i = separator + 1; i < proxy.size(); ++i) {
        const char c = proxy[i];
        if (c < '0' || c > '9') return false;
        port = port * 10 + static_cast<unsigned int>(c - '0');
        if (port > 65535) return false;
    }
    return port > 0;
}

ProxySettings LoadProxySettings() {
    const auto path = ProxyPath();
    if (!path.empty() && std::filesystem::exists(path)) {
        std::ifstream input(path);
        std::string first;
        std::getline(input, first);
        ProxySettings settings;
        if (first.rfind("enabled=", 0) == 0) {
            settings.enabled = first == "enabled=1";
            std::string second;
            std::getline(input, second);
            if (second.rfind("address=", 0) == 0) settings.address = second.substr(8);
        } else {
            settings.address = first;  // Previous proxy.conf stored just the address.
            settings.enabled = !first.empty();
        }
        if (!ValidProxyAddress(settings.address) || (settings.enabled && settings.address.empty())) return {};
        return settings;
    }
    const std::wstring fromEnv = GetEnv(L"XL_DL_PROXY");
    if (fromEnv.empty()) return {};
    int length = WideCharToMultiByte(CP_UTF8, 0, fromEnv.c_str(), -1, nullptr, 0, nullptr, nullptr);
    if (length <= 0) return {};
    ProxySettings settings;
    settings.address.resize(static_cast<size_t>(length));
    WideCharToMultiByte(CP_UTF8, 0, fromEnv.c_str(), -1, &settings.address[0], length, nullptr, nullptr);
    settings.address.resize(static_cast<size_t>(length - 1));
    settings.enabled = ValidProxyAddress(settings.address) && !settings.address.empty();
    if (!settings.enabled) settings.address.clear();
    return settings;
}

bool SaveProxySettings(const ProxySettings& settings) {
    if (!ValidProxyAddress(settings.address) || (settings.enabled && settings.address.empty())) return false;
    const auto path = ProxyPath();
    if (path.empty()) return false;
    std::error_code error;
    std::filesystem::create_directories(path.parent_path(), error);
    if (error) return false;
    std::ofstream output(path, std::ios::trunc);
    output << "enabled=" << (settings.enabled ? '1' : '0') << '\n';
    output << "address=" << settings.address << '\n';
    return output.good();
}

bool TestProxyConnection(const std::string& proxy, std::string& error) {
    if (proxy.empty() || !ValidProxyAddress(proxy)) { error = "invalid proxy address"; return false; }
    HttpHandle session;
    if (!OpenSession({true, proxy}, session, error)) return false;
    HttpHandle connection;
    connection.value = WinHttpConnect(session.value, L"open.xunlei.com", INTERNET_DEFAULT_HTTPS_PORT, 0);
    if (!connection.value) { error = "WinHTTP connect failed: " + std::to_string(GetLastError()); return false; }
    HttpHandle request;
    request.value = WinHttpOpenRequest(connection.value, L"GET", L"/doc/download/sdk/cpp",
        nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE);
    if (!request.value || !WinHttpSendRequest(request.value, WINHTTP_NO_ADDITIONAL_HEADERS, 0,
            WINHTTP_NO_REQUEST_DATA, 0, 0, 0) || !WinHttpReceiveResponse(request.value, nullptr)) {
        error = "Proxy connection failed: " + std::to_string(GetLastError());
        return false;
    }
    DWORD status = 0, length = sizeof(status);
    if (!WinHttpQueryHeaders(request.value, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
            WINHTTP_HEADER_NAME_BY_INDEX, &status, &length, WINHTTP_NO_HEADER_INDEX)) {
        error = "Proxy response failed: " + std::to_string(GetLastError());
        return false;
    }
    if (status != 200) { error = "HTTP status " + std::to_string(status); return false; }
    return true;
}

std::string RequestLoginToken(const std::string& apiKey, const ProxySettings& settings, std::string& error) {
    if (!ValidProxyAddress(settings.address) || (settings.enabled && settings.address.empty())) {
        error = "invalid proxy address";
        return {};
    }
    HttpHandle session;
    if (!OpenSession(settings, session, error)) return {};
    HttpHandle connection;
    connection.value = WinHttpConnect(session.value, L"open.xunlei.com", INTERNET_DEFAULT_HTTPS_PORT, 0);
    if (!connection.value) {
        error = "WinHTTP connect failed: " + std::to_string(GetLastError());
        return {};
    }
    HttpHandle request;
    request.value = WinHttpOpenRequest(connection.value, L"POST", L"/api/v1/sdk/login_token",
        nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE);
    if (!request.value) {
        error = "WinHTTP request failed: " + std::to_string(GetLastError());
        return {};
    }
    std::wstring headers = L"Content-Type: application/json\r\nX-API-Key: " + Utf8ToWide(apiKey);
    const char body[] = "{}";
    if (!WinHttpSendRequest(request.value, headers.c_str(), static_cast<DWORD>(headers.size()),
            const_cast<char*>(body), sizeof(body) - 1, sizeof(body) - 1, 0) ||
        !WinHttpReceiveResponse(request.value, nullptr)) {
        error = "Token request failed: " + std::to_string(GetLastError());
        return {};
    }
    DWORD status = 0;
    DWORD statusLength = sizeof(status);
    WinHttpQueryHeaders(request.value, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
        WINHTTP_HEADER_NAME_BY_INDEX, &status, &statusLength, WINHTTP_NO_HEADER_INDEX);
    std::string response;
    char buffer[4096];
    DWORD read = 0;
    while (WinHttpReadData(request.value, buffer, sizeof(buffer), &read) && read != 0) {
        response.append(buffer, read);
        if (response.size() > 1024 * 1024) {
            error = "Token response too large";
            return {};
        }
    }
    if (status != 200) {
        error = "Token HTTP status " + std::to_string(status);
        return {};
    }
    try {
        const auto json = nlohmann::json::parse(response);
        if (json.value("code", -1) != 0 || !json.contains("data") || !json["data"].is_object()) {
            error = "Token API rejected request";
            return {};
        }
        const std::string token = json["data"].value("token", "");
        if (token.empty()) error = "Token API returned an empty token";
        return token;
    } catch (const std::exception&) {
        error = "Token response is invalid JSON";
        return {};
    }
}
