#include "platform/hosting.h"
#include "app_info.h"
#include <curl/curl.h>
#include <nlohmann/json.hpp>
#include <algorithm>
#include <chrono>
#include <memory>
#include <stdexcept>

namespace tpl::platform {
namespace {
using Json = nlohmann::json;
using app::HostAction;
long long now() {
    return std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch())
        .count();
}
std::string encode(const std::string &input) {
    char *encoded = curl_easy_escape(nullptr, input.c_str(), static_cast<int>(input.size()));
    if (!encoded)
        throw std::runtime_error("URL encoding failed.");
    std::string out(encoded);
    curl_free(encoded);
    return out;
}
struct CurlRuntime {
    CurlRuntime() { curl_global_init(CURL_GLOBAL_DEFAULT); }
    ~CurlRuntime() { curl_global_cleanup(); }
};
Json http(const std::string &url, const std::string &token = {}, const std::string &body = {}, bool form = false,
          bool oauth = false) {
    static CurlRuntime runtime;
    std::unique_ptr<CURL, decltype(&curl_easy_cleanup)> curl(curl_easy_init(), curl_easy_cleanup);
    if (!curl)
        throw std::runtime_error("Could not initialize HTTPS.");
    auto *c = curl.get();
    if (token.find_first_of("\r\n") != token.npos)
        throw std::runtime_error("Invalid access token.");
    curl_slist *raw = nullptr;
    raw = curl_slist_append(raw, "Accept: application/json");
    if (!body.empty())
        raw = curl_slist_append(raw, form ? "Content-Type: application/x-www-form-urlencoded"
                                          : "Content-Type: application/json");
    if (!token.empty())
        raw = curl_slist_append(raw, ("Authorization: Bearer " + token).c_str());
    std::unique_ptr<curl_slist, decltype(&curl_slist_free_all)> headers(raw, curl_slist_free_all);
    curl_easy_setopt(c, CURLOPT_URL, url.c_str());
    curl_easy_setopt(c, CURLOPT_PROTOCOLS_STR, "https");
    curl_easy_setopt(c, CURLOPT_HTTPHEADER, headers.get());
    curl_easy_setopt(c, CURLOPT_USERAGENT, APP_NAME "-native/" APP_VERSION);
    curl_easy_setopt(c, CURLOPT_CONNECTTIMEOUT, 10L);
    curl_easy_setopt(c, CURLOPT_TIMEOUT, 30L);
    curl_easy_setopt(c, CURLOPT_NOSIGNAL, 1L);
    if (!body.empty())
        curl_easy_setopt(c, CURLOPT_POSTFIELDS, body.c_str());
    std::string response;
    auto receive = +[](char *bytes, size_t size, size_t count, void *ptr) -> size_t {
        auto &text = *static_cast<std::string *>(ptr);
        auto n = size * count;
        if (n > 16 * 1024 * 1024 - text.size())
            return 0;
        text.append(bytes, n);
        return n;
    };
    curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, receive);
    curl_easy_setopt(c, CURLOPT_WRITEDATA, &response);
    auto rc = curl_easy_perform(c);
    if (rc != CURLE_OK)
        throw std::runtime_error(curl_easy_strerror(rc));
    long status = 0;
    curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &status);
    auto result = Json::parse(response, nullptr, false);
    if (status < 200 || status >= 300) {
        if (oauth && result.is_object() && result.contains("error"))
            return result;
        std::string message = "Hosting service returned HTTP " + std::to_string(status);
        if (result.is_object() && result.contains("message") && result["message"].is_string())
            message += ". " + result["message"].get<std::string>();
        throw std::runtime_error(message);
    }
    if (result.is_discarded())
        throw std::runtime_error("The service returned an invalid JSON response.");
    return result;
}
std::string text(const Json &j, const char *key) {
    auto it = j.find(key);
    return it != j.end() && it->is_string() ? it->get<std::string>() : std::string{};
}
void read_token(const Json &j, app::HostAccount &a) {
    if (!text(j, "error").empty())
        throw std::runtime_error("Authorization failed. " + text(j, "error"));
    a.token = j.at("access_token").get<std::string>();
    if (j.contains("refresh_token"))
        a.refresh = text(j, "refresh_token");
    a.expires = j.contains("expires_in") ? now() + j.value("expires_in", 0) : 0;
}
} // namespace
HostResult host_request(app::Hosting state, app::HostAccount account) {
    HostResult r;
    r.state = std::move(state);
    r.account = std::move(account);
    auto &h = r.state;
    auto &a = r.account;
    auto &p = h.project;
    auto action = h.request;
    h.request = HostAction::Idle;
    try {
        if (p.origin.empty() || !p.origin.starts_with("https://"))
            throw std::runtime_error("Select a GitHub or GitLab remote.");
        if (a.origin != p.origin)
            a = {};
        a.origin = p.origin;
        const std::string api = p.gitlab                           ? p.origin + "/api/v4"
                                : p.origin == "https://github.com" ? "https://api.github.com"
                                                                   : p.origin + "/api/v3";
        std::string project = api + (p.gitlab ? "/projects/" + encode(p.path) : "/repos/" + p.path);
        std::string token_url = p.origin + (p.gitlab ? "/oauth/token" : "/login/oauth/access_token");
        auto profile = [&]() {
            auto j = http(api + "/user", a.token);
            a.login = j.at(p.gitlab ? "username" : "login").get<std::string>();
            r.save_account = true;
        };
        if (action == HostAction::Device) {
            const auto url = p.origin + (p.gitlab ? "/oauth/authorize_device" : "/login/device/code");
            auto j = http(
                url, {}, "client_id=" + encode(h.client) + "&scope=" + encode(p.gitlab ? "api" : "repo read:user"),
                true, true);
            if (j.contains("error"))
                throw std::runtime_error("Device login failed. " + text(j, "error"));
            h.device_code = j.at("device_code");
            h.user_code = j.at("user_code");
            h.verification = j.at("verification_uri");
            if (!h.verification.starts_with(p.origin + "/"))
                throw std::runtime_error("Unexpected verification host.");
            h.interval = std::max(1, j.value("interval", 5));
            h.expires = now() + j.value("expires_in", 600);
            h.poll_at = now() + h.interval;
            h.waiting = true;
            return r;
        }
        if (action == HostAction::Poll) {
            if (now() >= h.expires)
                throw std::runtime_error("The authorization code expired.");
            auto j = http(token_url, {},
                          "grant_type=urn%3Aietf%3Aparams%3Aoauth%3Agrant-type%3Adevice_code&client_id=" +
                              encode(h.client) + "&device_code=" + encode(h.device_code),
                          true, true);
            auto code = text(j, "error");
            if (code == "authorization_pending" || code == "slow_down") {
                if (code == "slow_down")
                    h.interval += 5;
                h.poll_at = now() + h.interval;
                return r;
            }
            h.waiting = false;
            a.client = h.client;
            read_token(j, a);
            profile();
            return r;
        }
        if (action == HostAction::Token) {
            a.token = std::move(h.token);
            a.refresh.clear();
            a.expires = 0;
            profile();
            return r;
        }
        if (a.expires && a.expires <= now() + 60 && !a.refresh.empty()) {
            read_token(http(token_url, {},
                            "grant_type=refresh_token&client_id=" + encode(a.client) +
                                "&refresh_token=" + encode(a.refresh),
                            true, true),
                       a);
            r.save_account = true;
        }
        bool review = action == HostAction::Reviews || action == HostAction::NewReview;
        auto url = project + (review ? (p.gitlab ? "/merge_requests" : "/pulls") : "/issues");
        if (action == HostAction::NewReview || action == HostAction::NewIssue) {
            Json data = {{"title", h.title}, {p.gitlab ? "description" : "body", h.body}};
            if (review) {
                data[p.gitlab ? "source_branch" : "head"] = h.source;
                data[p.gitlab ? "target_branch" : "base"] = h.target;
            }
            http(url, a.token, data.dump());
            h.title.clear();
            h.body.clear();
            h.compose = false;
            h.page = 1;
        }
        auto list =
            http(url + "?state=" + (p.gitlab ? "opened" : "open") + "&per_page=30&page=" + std::to_string(h.page),
                 a.token);
        if (!list.is_array())
            throw std::runtime_error("Expected a list of issues or reviews.");
        h.items.clear();
        h.selected = -1;
        h.next = list.size() == 30;
        for (const auto &j : list) {
            if (!review && !p.gitlab && j.contains("pull_request"))
                continue;
            h.items.push_back({j.at(p.gitlab ? "iid" : "number").get<int>(), text(j, "title"),
                               text(j, p.gitlab ? "description" : "body"),
                               text(j, p.gitlab ? "web_url" : "html_url")});
        }
    } catch (const std::exception &e) {
        r.error = e.what();
        if (action == HostAction::Poll)
            h.waiting = false;
    }
    return r;
}
extern "C" size_t adamgit_vault(bool, const char *, const unsigned char *, size_t, unsigned char *, size_t);
bool account_vault(bool save, const std::string &password, std::vector<app::HostAccount> &accounts,
                   std::string &bytes, std::string &error) {
    try {
        if (password.empty())
            throw std::runtime_error("Enter a vault password.");
        Json json = Json::array();
        if (save)
            for (const auto &a : accounts)
                json.push_back({{"origin", a.origin},
                                {"login", a.login},
                                {"token", a.token},
                                {"refresh", a.refresh},
                                {"client", a.client},
                                {"expires", a.expires}});
        std::string input = save ? json.dump() : bytes;
        if (input.size() > 1024 * 1024)
            throw std::runtime_error("Account vault exceeds 1 MiB.");
        std::string output(input.size() + 64, '\0');
        auto n = adamgit_vault(save, password.c_str(), reinterpret_cast<const unsigned char *>(input.data()),
                               input.size(), reinterpret_cast<unsigned char *>(output.data()), output.size());
        if (!n)
            throw std::runtime_error("Could not unlock the account vault. Check the password and vault file.");
        output.resize(n);
        if (save) {
            bytes = std::move(output);
            return true;
        }
        auto parsed = Json::parse(output);
        if (!parsed.is_array())
            throw std::runtime_error("Invalid account vault.");
        std::vector<app::HostAccount> restored;
        for (const auto &a : parsed)
            restored.push_back(
                {a.at("origin"), a.at("login"), a.at("token"), a.at("refresh"), a.at("client"), a.at("expires")});
        accounts = std::move(restored);
        return true;
    } catch (const std::exception &e) {
        error = e.what();
        return false;
    }
}

} // namespace tpl::platform
