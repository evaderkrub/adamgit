#include "ui/repo_ui.h"
#include "imgui.h"
#include "imgui_stdlib.h"
#include "platform/platform.h"
namespace tpl::ui {
void hosted_window(app::AppState &s, app::Tab &t) {
    using app::HostAction;
    auto &h = t.hosting;
    ImGui::SetNextWindowSize({ImGui::GetFontSize() * 39, ImGui::GetFontSize() * 28}, ImGuiCond_FirstUseEver);
    if (!ImGui::Begin("Issues & reviews", &h.open)) {
        ImGui::End();
        return;
    }
    ImGui::BeginDisabled(h.busy);
    auto select = [&](const app::Reference &remote) {
        app::HostProject project;
        if (!app::parse_remote(remote.id, project))
            return;
        h = {};
        h.open = true;
        h.remote = remote.name;
        h.project = std::move(project);
        h.source = t.repo.branch;
        h.target = "main";
        if (h.project.origin == "https://github.com")
            h.client = "Ov23liAVjXNTZR7qBroD";
        for (int i = 0; i < static_cast<int>(s.accounts.size()); ++i)
            if (s.accounts[i].origin == h.project.origin) {
                h.account = i;
                break;
            }
    };
    if (h.remote.empty())
        for (const auto &remote : t.repo.remotes) {
            select(remote);
            if (!h.remote.empty())
                break;
        }
    if (ImGui::BeginCombo("Remote", h.remote.empty() ? "Choose remote" : h.remote.c_str())) {
        for (const auto &r : t.repo.remotes)
            if (ImGui::Selectable(r.name.c_str(), r.name == h.remote))
                select(r);
        ImGui::EndCombo();
    }
    if (h.remote.empty()) {
        ImGui::TextWrapped("Add a GitHub or GitLab remote under Repository > Add remote.");
    } else {
        ImGui::TextWrapped("%s / %s", h.project.origin.c_str(), h.project.path.c_str());
        if (ImGui::CollapsingHeader("Account")) {
            bool logged = h.account >= 0 && h.account < static_cast<int>(s.accounts.size());
            if (ImGui::BeginCombo("Active account",
                                  logged ? s.accounts[h.account].login.c_str() : "Public access")) {
                if (ImGui::Selectable("Public access", !logged))
                    h.account = -1;
                for (int i = 0; i < static_cast<int>(s.accounts.size()); ++i) {
                    auto &a = s.accounts[i];
                    if (a.origin == h.project.origin && ImGui::Selectable(a.login.c_str(), i == h.account))
                        h.account = i;
                }
                ImGui::EndCombo();
            }
            if (s.vault_unlocked) {
                ImGui::TextUnformatted("Accounts saved in the encrypted vault");
                if (logged && ImGui::SmallButton("Forget account")) {
                    auto index = h.account;
                    s.accounts.erase(s.accounts.begin() + index);
                    for (auto &tab : s.tabs) {
                        auto &a = tab.hosting.account;
                        if (a == index)
                            a = -1;
                        else if (a > index)
                            --a;
                    }
                    s.vault_requested = true;
                }
            } else {
                ImGui::InputText("Vault password", &s.vault_password, ImGuiInputTextFlags_Password);
                ImGui::BeginDisabled(s.vault_password.empty());
                if (ImGui::Button(s.vault_exists ? "Unlock saved accounts" : "Save accounts in encrypted vault"))
                    s.vault_requested = true;
                ImGui::EndDisabled();
            }
            ImGui::Checkbox("GitLab API", &h.project.gitlab);
            ImGui::InputText("Access token", &h.token, ImGuiInputTextFlags_Password);
            ImGui::BeginDisabled(h.token.empty());
            if (ImGui::Button("Connect token"))
                h.request = HostAction::Token;
            ImGui::EndDisabled();
            if (!h.waiting) {
                ImGui::InputText("OAuth client ID", &h.client);
                ImGui::BeginDisabled(h.client.empty());
                if (ImGui::Button("Sign in with browser"))
                    h.request = HostAction::Device;
                ImGui::EndDisabled();
            } else {
                ImGui::Text("Enter code %s", h.user_code.c_str());
                ImGui::TextWrapped("%s", h.verification.c_str());
                if (ImGui::Button("Open verification page"))
                    platform::open_browser(h.verification, s.error);
                ImGui::SameLine();
                if (ImGui::Button("Cancel sign-in")) {
                    h.waiting = false;
                    h.device_code.clear();
                }
            }
        }
        ImGui::Separator();
        bool change = ImGui::RadioButton("Issues", !h.reviews);
        if (change)
            h.reviews = false;
        ImGui::SameLine();
        if (ImGui::RadioButton(h.project.gitlab ? "Merge requests" : "Pull requests", h.reviews)) {
            h.reviews = true;
            change = true;
        }
        if (change) {
            h.page = 1;
            h.compose = false;
        }
        if (change || ImGui::Button("Load"))
            h.request = h.reviews ? HostAction::Reviews : HostAction::Issues;
        ImGui::SameLine();
        if (ImGui::Button("New…"))
            h.compose = true;
        if (h.compose) {
            ImGui::InputText("Title", &h.title);
            ImGui::InputTextMultiline("Description", &h.body, {-1, ImGui::GetFontSize() * 4});
            if (h.reviews) {
                ImGui::InputText("Source branch", &h.source);
                ImGui::InputText("Target branch", &h.target);
            }
            ImGui::BeginDisabled(h.title.empty() || h.account < 0 ||
                                 (h.reviews && (h.source.empty() || h.target.empty())));
            if (ImGui::Button("Create"))
                h.request = h.reviews ? HostAction::NewReview : HostAction::NewIssue;
            ImGui::EndDisabled();
            ImGui::SameLine();
            if (ImGui::Button("Cancel"))
                h.compose = false;
        }
        for (int i = 0; i < static_cast<int>(h.items.size()); ++i) {
            const auto &v = h.items[i];
            if (ImGui::Selectable(("#" + std::to_string(v.number) + "   " + v.title).c_str(), h.selected == i))
                h.selected = i;
        }
        if (h.selected >= 0 && h.selected < static_cast<int>(h.items.size())) {
            const auto &v = h.items[h.selected];
            ImGui::Separator();
            ImGui::TextWrapped("%s", v.body.c_str());
            if (v.url.starts_with(h.project.origin + "/") && ImGui::Button("Open in browser"))
                platform::open_browser(v.url, s.error);
        }
        if (h.page > 1 && ImGui::Button("Previous page")) {
            --h.page;
            h.request = h.reviews ? HostAction::Reviews : HostAction::Issues;
        }
        if (h.next && ImGui::Button("Next page")) {
            ++h.page;
            h.request = h.reviews ? HostAction::Reviews : HostAction::Issues;
        }
    }
    ImGui::EndDisabled();
    if (h.busy)
        ImGui::TextUnformatted("Contacting hosting service…");
    ImGui::End();
}
} // namespace tpl::ui
