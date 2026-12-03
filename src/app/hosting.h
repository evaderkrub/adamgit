#pragma once
#include <chrono>
#include <string>
#include <vector>
namespace tpl::app {
struct HostProject {
    bool gitlab = false;
    std::string origin, path;
    bool operator==(const HostProject &) const = default;
};
struct HostAccount {
    std::string origin, login, token, refresh, client;
    long long expires = 0;
};
struct Ticket {
    int number = 0;
    std::string title, body, url;
};
enum class HostAction { Idle, Issues, Reviews, NewIssue, NewReview, Token, Device, Poll };
struct Hosting {
    HostProject project;
    std::string remote, title, body, source, target, token, client;
    std::string device_code, user_code, verification;
    long long expires = 0, poll_at = 0;
    int interval = 5, page = 1, selected = -1, account = -1;
    bool open = false, reviews = false, compose = false, waiting = false, busy = false, next = false;
    HostAction request = HostAction::Idle;
    std::vector<Ticket> items;
};
bool parse_remote(std::string remote, HostProject &project);
} // namespace tpl::app
