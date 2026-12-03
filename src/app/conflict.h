#pragma once
#include <string>
#include <vector>
namespace tpl::app {
struct Conflict {
    size_t start, end;
    std::string ours, base, theirs;
};
std::vector<Conflict> conflicts(const std::string &content);
} // namespace tpl::app
