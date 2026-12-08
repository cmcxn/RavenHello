#pragma once

#include <string>

struct ProxySettings {
    bool enabled = false;
    std::string address;
};

ProxySettings LoadProxySettings();
bool SaveProxySettings(const ProxySettings& settings);
bool ValidProxyAddress(const std::string& proxy);
bool TestProxyConnection(const std::string& proxy, std::string& error);
std::string RequestLoginToken(const std::string& apiKey, const ProxySettings& settings, std::string& error);
