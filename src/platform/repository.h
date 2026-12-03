#pragma once
#include "app/repository.h"

namespace tpl::platform {
// A worker opens its own repository handle. No libgit2 handles live in UI state.
bool execute(const app::Request &request, app::Snapshot &result, std::string &error);
bool diff(const app::Tab &tab, app::Patch &result, std::string &error);
bool rebase_plan(const std::string &root, const std::string &base, std::string &plan, std::string &error);
bool blame(const app::Tab &tab, std::string &result, std::string &error);
bool apply_selection(const app::Tab &tab, int hunk, int line, std::string &error);
} // namespace tpl::platform
