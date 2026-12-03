#pragma once
#include "app/hosting.h"
namespace tpl::platform {
struct HostResult {
    app::Hosting state;
    app::HostAccount account;
    bool save_account = false;
    std::string error;
};
bool account_vault(bool save, const std::string &password, std::vector<app::HostAccount> &accounts,
                   std::string &bytes, std::string &error);
HostResult host_request(app::Hosting state, app::HostAccount account);
} // namespace tpl::platform
