#include "ui/repo_ui.h"
#include "platform/repository.h"
#include "platform/session.h"
#include "ui/theme.h"
#include "ui/workspace.h"
#include "IconsMaterialDesign.h"
#include "imgui_internal.h"
#include "imgui_stdlib.h"
#include <algorithm>
#include <cctype>

namespace tpl::ui {
using app::Action;
namespace {
struct Form {
    const char *title;
    const char *field = nullptr;
    const char *extra = nullptr;
    const char *notice = nullptr;
};
Form form(Action a) {
    switch (a) {
    case Action::DiscardFile:
        return {"Discard unstaged changes", "Path", nullptr,
                "This restores the staged version of a tracked file or removes an untracked file."};
    case Action::IgnoreFile:
        return {"Ignore file", "Path"};
    case Action::IgnoreFolder:
        return {"Ignore enclosing folder", "Path"};
    case Action::Refresh:
        return {"Open repository", "Folder"};
    case Action::Init:
        return {"Create repository", "Folder"};
    case Action::Clone:
        return {"Clone repository", "Destination folder", "Clone URL"};
    case Action::Identity:
        return {"Commit identity", "Name", "Email"};
    case Action::Branch:
        return {"Create branch", "Branch name", "Start revision"};
    case Action::Tag:
        return {"Create tag", "Tag name", "Target revision"};
    case Action::Checkout:
        return {"Check out", "Branch, tag or commit"};
    case Action::RenameBranch:
        return {"Rename branch", "Local branch", "New name"};
    case Action::SetUpstream:
        return {"Set upstream", "Remote tracking branch"};
    case Action::SetRemoteUrl:
        return {"Change remote URL", "Remote", "New URL"};
    case Action::PushTag:
        return {"Push tag", "Remote", "Tag"};
    case Action::WorktreeAdd:
        return {"Add worktree", "Branch / worktree name", "Destination folder"};
    case Action::WorktreeRemove:
        return {"Remove worktree", "Worktree name", nullptr,
                "This removes the linked checkout directory and its registration."};
    case Action::WorktreeLock:
        return {"Lock worktree", "Worktree name", "Reason"};
    case Action::WorktreeUnlock:
        return {"Unlock worktree", "Worktree name"};
    case Action::SubmoduleAdd:
        return {"Add submodule", "Relative path", "Clone URL"};
    case Action::SubmoduleUpdate:
        return {"Initialize or update submodule", "Submodule"};
    case Action::SubmoduleSync:
        return {"Sync submodule URL", "Submodule"};
    case Action::DeleteBranch:
        return {"Delete branch", "Local branch", nullptr, "This removes the local branch reference."};
    case Action::DeleteTag:
        return {"Delete tag", "Tag", nullptr, "This removes the local tag reference."};
    case Action::AddRemote:
        return {"Add remote", "Remote name", "URL or local path"};
    case Action::DeleteRemote:
        return {"Remove remote", "Remote name"};
    case Action::Fetch:
        return {"Fetch", "Remote"};
    case Action::Push:
        return {"Push current branch", "Remote"};
    case Action::Pull:
        return {"Pull tracking branch", "Remote"};
    case Action::Stash:
        return {"Stash changes", "Description"};
    case Action::ApplyStash:
        return {"Apply stash", "Stash object ID"};
    case Action::PopStash:
        return {"Pop stash", "Stash object ID"};
    case Action::DropStash:
        return {"Drop stash", "Stash object ID", nullptr, "This removes the selected stash from the stack."};
    case Action::Merge:
        return {"Merge into current branch", "Branch or revision"};
    case Action::InteractiveRebase:
        return {"Interactive rebase", "Base revision", "Replay plan",
                "List each commit oldest first. Use pick, drop, reword, squash or fixup followed by its SHA. "
                "Reorder lines to reorder commits."};
    case Action::Rebase:
        return {"Rebase current branch", "New base"};
    case Action::CherryPick:
        return {"Cherry-pick", "Commit"};
    case Action::Revert:
        return {"Revert commit", "Commit"};
    case Action::ResetSoft:
        return {"Soft reset", "Target revision", nullptr, "Move HEAD and keep the index and working tree."};
    case Action::ResetMixed:
        return {"Mixed reset", "Target revision", nullptr,
                "Move HEAD and replace the index. Working files are preserved."};
    case Action::ResetHard:
        return {"Hard reset", "Target revision", nullptr,
                "Replace tracked files and the index with this revision. Local changes will be lost."};
    case Action::Abort:
        return {"Abort operation", nullptr, nullptr,
                "Restore the pre-operation state. For merge, cherry-pick and revert this discards tracked "
                "working-tree edits."};
    case Action::Amend:
        return {"Amend commit", "Replacement message", nullptr,
                "Replace the current commit with the staged tree and this message."};
    case Action::ResolveOurs:
        return {"Accept ours", "Conflicted path"};
    case Action::ResolveTheirs:
        return {"Accept theirs", "Conflicted path"};
    default:
        return {"Repository operation"};
    }
}
bool opening(Action a) { return a == Action::Init || a == Action::Refresh || a == Action::Clone; }
bool network(Action a) {
    return a == Action::Fetch || a == Action::Pull || a == Action::Push || a == Action::Clone ||
           a == Action::PushTag || a == Action::SubmoduleUpdate || a == Action::SubmoduleAdd;
}
void item(app::AppState &s, Action a, std::string value = {}, std::string extra = {}) {
    if (ImGui::MenuItem(form(a).title))
        repo_dialog(s, a, std::move(value), std::move(extra));
}
} // namespace
void repo_run(app::AppState &s, Action a, std::string value, std::string extra) {
    if (s.busy || s.pending || !s.tab())
        return;
    app::Request q;
    q.root = s.tab()->repo.root;
    q.depth = s.tab()->depth;
    q.action = a;
    q.value = std::move(value);
    q.extra = std::move(extra);
    s.pending = std::move(q);
}
void repo_dialog(app::AppState &s, Action a, std::string value, std::string extra) {
    if (s.busy || s.pending)
        return;
    s.dialog = a;
    s.dialog_title = form(a).title;
    s.input = std::move(value);
    s.extra = std::move(extra);
    s.user.clear();
    s.secret.clear();
    s.focus_dialog = true;
}
void repo_file_menu(app::AppState &s) {
    ImGui::BeginDisabled(s.busy);
    item(s, Action::Refresh);
    item(s, Action::Init);
    item(s, Action::Clone);
    if (ImGui::BeginMenu("Recent repositories", !s.recent.empty())) {
        for (const auto &p : s.recent)
            if (ImGui::MenuItem(p.c_str())) {
                app::Request q;
                q.root = p;
                s.pending = q;
            }
        ImGui::EndMenu();
    }
    ImGui::EndDisabled();
}
void repo_menus(app::AppState &s) {
    auto t = s.tab();
    auto rev = t && !t->selected.empty() ? t->selected : "HEAD";
    if (ImGui::BeginMenu("Repository", t && !s.busy)) {
        if (ImGui::MenuItem("Refresh", "F5"))
            repo_run(s, Action::Refresh);
        item(s, Action::Identity, t->repo.author, t->repo.email);
        ImGui::MenuItem("Commit signing", nullptr, &t->signing_options);
        ImGui::MenuItem("Auto-stash before pull", nullptr, &s.settings.auto_stash);
        ImGui::MenuItem("Fetch every five minutes", nullptr, &s.settings.auto_fetch);
        ImGui::Separator();
        item(s, Action::Branch, {}, rev);
        item(s, Action::Checkout);
        item(s, Action::Tag, {}, rev);
        item(s, Action::RenameBranch, t->repo.branch);
        item(s, Action::SetUpstream);
        item(s, Action::DeleteBranch);
        item(s, Action::DeleteTag);
        item(s, Action::PushTag, "origin");
        ImGui::Separator();
        if (ImGui::BeginMenu("Worktrees")) {
            item(s, Action::WorktreeAdd);
            item(s, Action::WorktreeRemove);
            item(s, Action::WorktreeLock);
            item(s, Action::WorktreeUnlock);
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu("Submodules")) {
            item(s, Action::SubmoduleAdd);
            item(s, Action::SubmoduleUpdate);
            item(s, Action::SubmoduleSync);
            ImGui::EndMenu();
        }
        item(s, Action::AddRemote);
        item(s, Action::SetRemoteUrl, "origin");
        item(s, Action::DeleteRemote);
        item(s, Action::Stash);
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("History", t && !s.busy)) {
        item(s, Action::Merge);
        item(s, Action::Rebase);
        item(s, Action::InteractiveRebase, t->selected.empty() ? "HEAD~1" : t->selected);
        item(s, Action::CherryPick, rev);
        item(s, Action::Revert, rev);
        item(s, Action::Amend, t->repo.history.empty() ? "" : t->repo.history.front().subject);
        ImGui::Separator();
        item(s, Action::ResetSoft, rev);
        item(s, Action::ResetMixed, rev);
        item(s, Action::ResetHard, rev);
        ImGui::EndMenu();
    }
}
void repo_toolbar(app::AppState &s) {
    if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_K, ImGuiInputFlags_RouteGlobal)) {
        s.search_open = true;
        s.search.clear();
    }
    if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_Tab, ImGuiInputFlags_RouteGlobal) && s.tabs.size() > 1 &&
        !s.busy) {
        s.active = (s.active + 1) % static_cast<int>(s.tabs.size());
        s.status = s.tab()->repo.root;
    }
    if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_O, ImGuiInputFlags_RouteGlobal))
        repo_dialog(s, Action::Refresh);
    if (s.tab() && ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_GraveAccent, ImGuiInputFlags_RouteGlobal))
        s.tab()->terminal_open = !s.tab()->terminal_open;
    if (ImGui::Shortcut(ImGuiKey_F5, ImGuiInputFlags_RouteGlobal))
        repo_run(s, Action::Refresh);
    auto t = s.tab();
    if (!t)
        return;
    if (s.tabs.size() > 1) {
        const auto flags = ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoSavedSettings;
        if (ImGui::BeginViewportSideBar("##Repository tabs", ImGui::GetMainViewport(), ImGuiDir_Up,
                                        ImGui::GetFrameHeightWithSpacing(), flags)) {
            ImGui::BeginDisabled(s.busy);
            for (int i = 0; i < static_cast<int>(s.tabs.size()); ++i) {
                if (i)
                    ImGui::SameLine();
                ImGui::PushID(s.tabs[i].repo.root.c_str());
                auto label = s.tabs[i].repo.name;
                if (ImGui::Selectable(label.c_str(), s.active == i, 0,
                                      {ImGui::CalcTextSize(label.c_str()).x + ImGui::GetFontSize(), 0})) {
                    s.active = i;
                    t = s.tab();
                    s.status = t->repo.root;
                }
                ImGui::SetItemTooltip("%s", s.tabs[i].repo.root.c_str());
                ImGui::PopID();
            }
            ImGui::EndDisabled();
        }
        ImGui::End();
    }
    const float height = ImGui::GetFrameHeight() + ImGui::GetStyle().WindowPadding.y;
    if (ImGui::BeginViewportSideBar("##Repositories", ImGui::GetMainViewport(), ImGuiDir_Up, height,
                                    ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_MenuBar)) {
        if (ImGui::BeginMenuBar()) {
            ImGui::BeginDisabled(s.busy || s.pending.has_value());
            if (ImGui::BeginMenu((std::string(ICON_MD_FOLDER_OPEN) + "  " + t->repo.name + "  " +
                                  ICON_MD_EXPAND_MORE + "###Tabs")
                                     .c_str())) {
                for (int i = 0; i < static_cast<int>(s.tabs.size()); ++i) {
                    if (ImGui::MenuItem(s.tabs[i].repo.root.c_str(), nullptr, i == s.active)) {
                        s.active = i;
                        t = s.tab();
                        s.status = t->repo.root;
                    }
                }
                ImGui::Separator();
                if (ImGui::MenuItem("Open another repository"))
                    repo_dialog(s, Action::Refresh);
                if (ImGui::MenuItem("Close repository")) {
                    if (t->editor_text != t->editor_saved || !t->message.empty())
                        s.error = "Save or clear the current edit and commit draft before closing.";
                    else {
                        s.tabs.erase(s.tabs.begin() + s.active);
                        s.active = static_cast<int>(s.tabs.size()) - 1;
                        t = s.tab();

                        s.status = "Ready";
                    }
                }
                ImGui::EndMenu();
            }
            if (t) {
                ImGui::Separator();
                if (ImGui::MenuItem(ICON_MD_REFRESH "  Refresh"))
                    repo_run(s, Action::Refresh);
                if (ImGui::MenuItem(ICON_MD_CALL_SPLIT "  Branch"))
                    repo_dialog(s, Action::Branch, {}, "HEAD");
                if (ImGui::MenuItem(ICON_MD_ARCHIVE "  Stash"))
                    repo_dialog(s, Action::Stash);
                ImGui::Separator();
                auto remote = t->repo.remotes.empty() ? "origin" : t->repo.remotes.front().name;
                if (ImGui::MenuItem("Fetch"))
                    repo_dialog(s, Action::Fetch, remote);
                if (ImGui::MenuItem("Pull"))
                    repo_dialog(s, Action::Pull, remote);
                if (ImGui::MenuItem("Push"))
                    repo_dialog(s, Action::Push, remote);
                ImGui::Separator();
                if (ImGui::MenuItem("Issues & reviews", nullptr, t->hosting.open))
                    t->hosting.open = !t->hosting.open;
                if (ImGui::MenuItem("Terminal", nullptr, t->terminal_open))
                    t->terminal_open = !t->terminal_open;
            }
            ImGui::EndDisabled();
            ImGui::EndMenuBar();
        }
    }
    ImGui::End();
}
void repo_dialogs(app::AppState &s) {
    if (s.confirm_exit) {
        ImGui::OpenPopup("Discard unsaved edits and quit?");
        if (ImGui::BeginPopupModal("Discard unsaved edits and quit?", nullptr,
                                   ImGuiWindowFlags_AlwaysAutoResize)) {
            for (const auto &t : s.tabs)
                if (t.editor_saved != t.editor_text)
                    ImGui::TextUnformatted(t.editor_path.c_str());
            if (ImGui::Button("Quit and discard")) {
                s.confirm_exit = false;
                s.discard_on_exit = true;
                s.quit_requested = true;
                ImGui::CloseCurrentPopup();
            }
            ImGui::SameLine();
            if (ImGui::Button("Keep editing")) {
                s.confirm_exit = false;
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndPopup();
        }
    }
    if (s.search_open) {
        ImGui::OpenPopup("Find in repository");
        if (ImGui::BeginPopupModal("Find in repository", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
            if (ImGui::IsWindowAppearing())
                ImGui::SetKeyboardFocusHere();
            ImGui::SetNextItemWidth(ImGui::GetFontSize() * 35);
            ImGui::InputTextWithHint("##Search", "Commit, file or action", &s.search);
            auto matches = [&](const std::string &text) {
                return s.search.empty() || std::search(text.begin(), text.end(), s.search.begin(), s.search.end(),
                                                       [](unsigned char a, unsigned char b) {
                                                           return std::tolower(a) == std::tolower(b);
                                                       }) != text.end();
            };
            std::optional<Action> next;
            if (ImGui::BeginChild("Results", {0, ImGui::GetFontSize() * 17})) {
                for (auto command : {Action::Refresh, Action::Init, Action::Clone, Action::Branch, Action::Stash,
                                     Action::Merge, Action::Rebase}) {
                    if (!s.tab() && !opening(command))
                        continue;
                    if (matches(form(command).title) && ImGui::Selectable(form(command).title)) {
                        next = command;
                        s.search_open = false;
                    }
                }
                if (auto *t = s.tab(); t && !s.search.empty()) {
                    int hits = 0;
                    for (const auto &c : t->repo.history)
                        if (hits < 15 && (matches(c.subject) || matches(c.id))) {
                            ++hits;
                            if (ImGui::Selectable((c.id.substr(0, 8) + "   " + c.subject).c_str())) {
                                repo_select(*t, c.id);
                                t->scroll_to = c.id;
                                s.settings.show_home = true;
                                s.search_open = false;
                            }
                        }
                    if (!t->files_loaded)
                        platform::list_files(*t, s.error);
                    int files = 0;
                    for (const auto &path : t->files)
                        if (files < 25 && matches(path)) {
                            ++files;
                            if (ImGui::Selectable(path.c_str()) && platform::edit_file(*t, path, s.error)) {
                                s.settings.show_log = true;
                                s.search_open = false;
                            }
                        }
                }
            }
            ImGui::EndChild();
            if (ImGui::Button("Close") || ImGui::IsKeyPressed(ImGuiKey_Escape))
                s.search_open = false;
            if (!s.search_open)
                ImGui::CloseCurrentPopup();
            if (next)
                repo_dialog(s, *next);
            ImGui::EndPopup();
        }
    }
    if (auto *t = s.tab(); t && t->signing_options) {
        ImGui::OpenPopup("Commit signing");
        if (ImGui::BeginPopupModal("Commit signing", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
            ImGui::TextWrapped("Choose an exported OpenPGP secret key for this repository session.");
            ImGui::SetNextItemWidth(ImGui::GetFontSize() * 32);
            ImGui::InputTextWithHint("Key file", "Absolute path to .asc or .gpg", &t->signing_key);
            ImGui::InputText("Passphrase", &t->passphrase, ImGuiInputTextFlags_Password);
            if (ImGui::Button("Done")) {
                t->signing_options = false;
                ImGui::CloseCurrentPopup();
            }
            ImGui::SameLine();
            if (ImGui::Button("Clear key")) {
                t->signing_key.clear();
                t->passphrase.clear();
            }
            ImGui::EndPopup();
        }
    }
    if (!s.dialog)
        return;
    auto a = *s.dialog;
    const auto spec = form(a);
    const std::string title = s.dialog_title + "###Repository action";
    if (!ImGui::IsPopupOpen(title.c_str()))
        ImGui::OpenPopup(title.c_str());
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, {0.5f, 0.5f});
    if (ImGui::BeginPopupModal(title.c_str(), nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        const float width = ImGui::GetFontSize() * 26;
        bool focus = s.focus_dialog;
        s.focus_dialog = false;
        if (spec.notice) {
            ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + width);
            ImGui::TextWrapped("%s", spec.notice);
            ImGui::PopTextWrapPos();
            ImGui::Spacing();
        }
        if (spec.field) {
            ImGui::TextUnformatted(spec.field);
            ImGui::SetNextItemWidth(width);
            if (focus)
                ImGui::SetKeyboardFocusHere();
            ImGui::InputText("##Value", &s.input);
            if (opening(a)) {
                ImGui::SameLine();
                if (ImGui::Button("Browse…"))
                    s.browse = true;
            }
        }
        if (a == Action::InteractiveRebase && ImGui::Button("Load commits")) {
            platform::rebase_plan(s.tab()->repo.root, s.input, s.extra, s.error);
        }
        if (spec.extra) {
            ImGui::TextUnformatted(spec.extra);
            ImGui::SetNextItemWidth(width);
            if (a == Action::InteractiveRebase)
                ImGui::InputTextMultiline("##Extra", &s.extra, {width * 1.5f, ImGui::GetFontSize() * 8});
            else
                ImGui::InputText("##Extra", &s.extra);
        }
        if (network(a) && ImGui::CollapsingHeader("HTTPS credentials")) {
            ImGui::InputText("Username", &s.user);
            ImGui::InputText("Access token", &s.secret, ImGuiInputTextFlags_Password);
        }
        ImGui::Spacing();
        const bool valid =
            (!spec.field || !s.input.empty() || a == Action::Stash) && (!spec.extra || !s.extra.empty());
        ImGui::BeginDisabled(!valid);
        if (ImGui::Button("Apply") ||
            (valid && a != Action::InteractiveRebase && ImGui::IsKeyPressed(ImGuiKey_Enter))) {
            app::Request q;
            q.action = a;
            q.root = opening(a) ? s.input : s.tab()->repo.root;
            q.value = a == Action::Clone ? s.extra : s.input;
            q.extra = s.extra;
            q.username = s.user;
            q.token = std::move(s.secret);
            if (s.tab())
                q.depth = s.tab()->depth;
            s.pending = std::move(q);
            s.dialog.reset();
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::Button("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape)) {
            s.secret.clear();
            s.dialog.reset();
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
}
} // namespace tpl::ui
