#include "ui/repo_ui.h"
#include "app_info.h"
#include "ui/code_text.h"
#include "app/conflict.h"
#include "ui/theme.h"
#include "ui/workspace.h"
#include "platform/repository.h"
#include "platform/session.h"
#include "IconsMaterialDesign.h"
#include "imgui_internal.h"
#include "imgui_stdlib.h"
#include "TextEditor.h"
#include <algorithm>
#include <cctype>
#include <map>

namespace tpl::ui {
using app::Action;
void repo_select(app::Tab &t, std::string revision, std::string path, bool staged) {
    if (t.selected != revision) {
        t.revision_files.clear();
        t.compare.clear();
    }
    t.selected = std::move(revision);
    t.path = std::move(path);
    t.staged = staged;
    t.details_key.clear();
    t.blame_text.clear();
    t.selected_hunk = t.selected_line = -1;
}
namespace {
float em(float x) { return ImGui::GetFontSize() * x; }
void tint(ImU32 color, const std::string &text) {
    ImGui::PushStyleColor(ImGuiCol_Text, color);
    ImGui::TextUnformatted(text.c_str());
    ImGui::PopStyleColor();
}
void title(const std::string &text, float scale = 1.2f) {
    ImGui::PushFont(fonts().bold, ImGui::GetStyle().FontSizeBase * scale);
    ImGui::TextUnformatted(text.c_str());
    ImGui::PopFont();
}
bool primary(const char *label) {
    const auto &p = palette();
    ImGui::PushStyleColor(ImGuiCol_Button, p.accent);
    ImGui::PushStyleColor(ImGuiCol_Text, p.accentText);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, p.accentHovered);
    bool pressed = ImGui::Button(label);
    ImGui::PopStyleColor(3);
    return pressed;
}
bool contains(const std::string &value, const std::string &query) {
    return std::search(value.begin(), value.end(), query.begin(), query.end(),
                       [](unsigned char a, unsigned char b) { return std::tolower(a) == std::tolower(b); }) !=
               value.end() ||
           query.empty();
}
void welcome(app::AppState &s, ImTextureID icon) {
    const float available = ImGui::GetContentRegionAvail().x;
    const float width = std::min(em(39), available);
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + std::max(0.f, (available - width) * 0.5f));
    ImGui::SetCursorPosY(ImGui::GetCursorPosY() + std::max(em(1), ImGui::GetContentRegionAvail().y * 0.15f));
    ImGui::BeginGroup();
    ImGui::PushFont(fonts().bold, ImGui::GetStyle().FontSizeBase * 2.6f);
    ImGui::Image(icon, ImVec2(em(1), em(1)));
    ImGui::SameLine();
    ImGui::TextUnformatted(APP_DISPLAY_NAME);
    ImGui::PopFont();
    ImGui::Spacing();
    title("Open a repository", 1.45f);
    tint(palette().textMuted, "Choose a working tree, or drop its folder here.");
    ImGui::Dummy({0, em(.45f)});
    if (primary(ICON_MD_FOLDER_OPEN "  Open repository###Open repository"))
        repo_dialog(s, Action::Refresh);
    ImGui::SameLine();
    if (ImGui::Button("Clone…"))
        repo_dialog(s, Action::Clone);
    ImGui::SameLine();
    if (ImGui::Button("Create…"))
        repo_dialog(s, Action::Init);
    if (!s.recent.empty()) {
        ImGui::Dummy({0, em(.8f)});
        title("Recent repositories", 1.05f);
        for (const auto &p : s.recent) {
            if (ImGui::Selectable(p.c_str(), false, 0, {width, 0})) {
                app::Request q;
                q.root = p;
                s.pending = q;
            }
        }
    }
    ImGui::EndGroup();
}
void sidebar(app::AppState &s, app::Tab &t) {
    if (!ImGui::Begin("Repository")) {
        ImGui::End();
        return;
    }
    title(t.repo.name);
    tint(palette().accent, ICON_MD_CALL_SPLIT "  " + t.repo.branch);
    ImGui::Separator();
    auto refs = [&](const char *label, const auto &entries, bool tags, bool stashes) {
        if (!ImGui::CollapsingHeader(label, ImGuiTreeNodeFlags_DefaultOpen))
            return;
        ImGui::PushID(label);
        for (const auto &v : entries) {
            ImGui::PushID(v.name.c_str());
            if (ImGui::Selectable(v.name.c_str(), v.name == t.repo.branch,
                                  ImGuiSelectableFlags_AllowDoubleClick)) {
                repo_select(t, v.id);
                if (!stashes && ImGui::IsMouseDoubleClicked(0))
                    repo_dialog(s, Action::Checkout, v.name);
            }
            if (ImGui::BeginPopupContextItem()) {
                if (stashes) {
                    if (ImGui::MenuItem("Apply stash"))
                        repo_dialog(s, Action::ApplyStash, v.id);
                    if (ImGui::MenuItem("Pop stash"))
                        repo_dialog(s, Action::PopStash, v.id);
                    if (ImGui::MenuItem("Drop stash"))
                        repo_dialog(s, Action::DropStash, v.id);
                } else {
                    if (ImGui::MenuItem("Check out"))
                        repo_dialog(s, Action::Checkout, v.name);
                    if (ImGui::MenuItem("Merge into current branch"))
                        repo_dialog(s, Action::Merge, v.name);
                    if (ImGui::MenuItem("Delete"))
                        repo_dialog(s, tags ? Action::DeleteTag : Action::DeleteBranch, v.name);
                }
                ImGui::EndPopup();
            }
            ImGui::PopID();
        }
        if (entries.empty())
            tint(palette().textFaint, "None");
        ImGui::PopID();
    };
    refs("Branches", t.repo.branches, false, false);
    refs("Tags", t.repo.tags, true, false);
    refs("Stashes", t.repo.stashes, false, true);
    if (ImGui::CollapsingHeader("Remotes", ImGuiTreeNodeFlags_DefaultOpen)) {
        for (const auto &v : t.repo.remotes) {
            if (ImGui::Selectable(v.name.c_str()))
                repo_dialog(s, Action::Fetch, v.name);
            ImGui::SetItemTooltip("%s", v.id.c_str());
        }
        if (ImGui::SmallButton("Add remote…"))
            repo_dialog(s, Action::AddRemote);
    }
    auto folders = [&](const char *label, const auto &list, bool relative) {
        if (list.empty() || !ImGui::CollapsingHeader(label))
            return;
        for (const auto &f : list)
            if (ImGui::Selectable(f.name.c_str())) {
                app::Request q;
                q.root = relative ? t.repo.root + f.id : f.id;
                s.pending = q;
            }
    };
    folders("Submodules", t.repo.submodules, true);
    folders("Worktrees", t.repo.worktrees, false);
    ImGui::End();
}
void graph(const app::Revision &c, float h) {
    const auto p = ImGui::GetCursorScreenPos();
    const float spacing = em(.65f);
    float center = p.y + h * .5f;
    auto x = [&](int lane) { return p.x + spacing * (.6f + lane); };
    const auto &colors = palette();
    const ImU32 tones[] = {colors.accent, colors.link, colors.success, colors.warning};
    auto draw = ImGui::GetWindowDrawList();
    int last = c.lane;
    for (auto [from, to] : c.edges) {
        last = std::max({last, from, to});
        draw->AddLine({x(from), p.y - ImGui::GetStyle().CellPadding.y}, {x(from), center}, tones[from % 4], 1.6f);
        draw->AddLine({x(from), center}, {x(to), p.y + h + ImGui::GetStyle().CellPadding.y}, tones[to % 4], 1.6f);
    }
    draw->AddCircleFilled({x(c.lane), center}, em(.23f), tones[c.lane % 4]);
    ImGui::Dummy({spacing * (last + 1.4f), h});
}
void history(app::AppState &s, app::Tab &t) {
    title("Commit history");
    ImGui::SetNextItemWidth(-em(4));
    ImGui::InputTextWithHint("##Search", "Search message, author or SHA", &t.filter);
    ImGui::SameLine();
    if (ImGui::Button("Filter"))
        ImGui::OpenPopup("Filters");
    if (ImGui::BeginPopup("Filters")) {
        ImGui::InputText("Author", &t.author_filter);
        ImGui::InputTextWithHint("Since", "YYYY-MM-DD", &t.date_from);
        ImGui::InputTextWithHint("Until", "YYYY-MM-DD", &t.date_to);
        ImGui::InputTextWithHint("Path", "File, folder or glob", &t.path_filter);
        if (ImGui::Button("Apply path filter")) {
            t.history_path = t.path_filter;
            repo_run(s, Action::Refresh);
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    if (!t.history_path.empty())
        tint(palette().link, t.history_path);
    if (ImGui::Selectable(ICON_MD_EDIT "  Working tree###Working tree", t.selected.empty()))
        repo_select(t, {});
    std::vector<int> visible;
    for (int i = 0; i < static_cast<int>(t.repo.history.size()); ++i) {
        const auto &v = t.repo.history[i];
        if (!contains(v.author, t.author_filter) || (!t.date_from.empty() && v.date.substr(0, 10) < t.date_from) ||
            (!t.date_to.empty() && v.date.substr(0, 10) > t.date_to))
            continue;
        if (contains(v.subject, t.filter) || contains(v.author, t.filter) || contains(v.id, t.filter))
            visible.push_back(i);
    }
    if (ImGui::BeginTable("Commit graph", 3,
                          ImGuiTableFlags_ScrollY | ImGuiTableFlags_RowBg | ImGuiTableFlags_Resizable,
                          {0, -ImGui::GetFrameHeightWithSpacing()})) {
        ImGui::TableSetupScrollFreeze(0, 1);
        ImGui::TableSetupColumn("Graph", ImGuiTableColumnFlags_WidthFixed, em(3.2f));
        ImGui::TableSetupColumn("Commit", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("Author", ImGuiTableColumnFlags_WidthFixed, em(6));
        ImGui::TableHeadersRow();
        ImGuiListClipper clip;
        clip.Begin(static_cast<int>(visible.size()));
        if (!t.scroll_to.empty()) {
            auto it = std::find_if(visible.begin(), visible.end(),
                                   [&](int i) { return t.repo.history[i].id == t.scroll_to; });
            if (it != visible.end())
                clip.IncludeItemByIndex(static_cast<int>(it - visible.begin()));
        }
        while (clip.Step())
            for (int i = clip.DisplayStart; i < clip.DisplayEnd; ++i) {
                const auto &c = t.repo.history[visible[i]];
                ImGui::PushID(c.id.c_str());
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                graph(c, ImGui::GetTextLineHeight());
                ImGui::TableNextColumn();
                auto pos = ImGui::GetCursorScreenPos();
                if (ImGui::Selectable("##revision", t.selected == c.id || t.compare == c.id,
                                      ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowDoubleClick,
                                      {0, ImGui::GetTextLineHeight()})) {
                    const auto prior = t.selected;
                    repo_select(t, c.id);
                    if (ImGui::GetIO().KeyCtrl && prior != c.id)
                        t.compare = prior;
                    if (ImGui::IsMouseDoubleClicked(0))
                        repo_dialog(s, Action::Checkout, c.id);
                }
                if (t.scroll_to == c.id) {
                    ImGui::SetScrollHereY(.5f);
                    t.scroll_to.clear();
                }
                ImGui::SetItemTooltip("%s\n%s  ·  %s", c.id.c_str(), c.author.c_str(), c.date.c_str());
                if (ImGui::BeginPopupContextItem()) {
                    if (ImGui::MenuItem("Copy commit ID"))
                        ImGui::SetClipboardText(c.id.c_str());
                    if (ImGui::MenuItem("Create branch here"))
                        repo_dialog(s, Action::Branch, {}, c.id);
                    if (ImGui::MenuItem("Create tag here"))
                        repo_dialog(s, Action::Tag, {}, c.id);
                    if (ImGui::MenuItem("Cherry-pick"))
                        repo_dialog(s, Action::CherryPick, c.id);
                    if (ImGui::MenuItem("Revert"))
                        repo_dialog(s, Action::Revert, c.id);
                    ImGui::EndPopup();
                }
                auto *draw = ImGui::GetWindowDrawList();
                for (const auto &label : c.labels) {
                    auto w = ImGui::CalcTextSize(label.c_str()).x + em(.6f);
                    draw->AddRectFilled(pos, {pos.x + w, pos.y + ImGui::GetTextLineHeight()}, palette().accentFill,
                                        3);
                    draw->AddText({pos.x + em(.3f), pos.y}, palette().accent, label.c_str());
                    pos.x += w + em(.3f);
                }
                draw->AddText(pos, palette().text, c.subject.c_str());
                ImGui::TableNextColumn();
                tint(palette().textMuted, c.author);
                ImGui::PopID();
            }
        ImGui::EndTable();
    }
    if (static_cast<int>(t.repo.history.size()) >= t.depth && ImGui::SmallButton("Load more history")) {
        t.depth += 300;
        repo_run(s, Action::Refresh);
    } else
        tint(palette().textFaint, std::to_string(visible.size()) + " commits");
}
void working(app::AppState &s, app::Tab &t) {
    if (!t.repo.operation.empty()) {
        tint(palette().warning, t.repo.operation + " in progress");
        if (ImGui::Button("Continue"))
            repo_run(s, Action::Continue, t.message);
        ImGui::SameLine();
        if (ImGui::Button("Abort…"))
            repo_dialog(s, Action::Abort);
    }
    ImGui::Checkbox("Group by folder", &t.tree_view);
    ImGui::BeginChild("Working files", {0, std::min(ImGui::GetContentRegionAvail().y * .52f, em(22))});
    for (bool staged : {false, true}) {
        int count = static_cast<int>(std::count_if(t.repo.changes.begin(), t.repo.changes.end(),
                                                   [&](auto &c) { return c.staged == staged; }));
        ImGui::Spacing();
        title(std::string(staged ? "Staged" : "Unstaged") + "  " + std::to_string(count), 1.0f);
        if (count) {
            ImGui::SameLine();
            if (ImGui::SmallButton(staged ? "Unstage all" : "Stage all"))
                repo_run(s, staged ? Action::UnstageAll : Action::StageAll);
        }
        ImGui::Separator();
        std::vector<const app::Change *> files;
        for (const auto &c : t.repo.changes)
            if (c.staged == staged)
                files.push_back(&c);
        auto row = [&](const app::Change &c, const std::string &name) {
            ImGui::PushID(staged);
            ImGui::PushID(c.path.c_str());
            if (ImGui::SmallButton(staged ? "−###Unstage" : "+###Stage"))
                repo_run(s, staged ? Action::Unstage : Action::Stage, c.path);
            ImGui::SameLine();
            tint(c.status == 'D'   ? palette().danger
                 : c.status == 'U' ? palette().warning
                                   : palette().success,
                 std::string(1, c.status));
            ImGui::SameLine();
            if (ImGui::Selectable(name.c_str(), t.selected.empty() && t.staged == staged && t.path == c.path)) {
                repo_select(t, {}, c.path, staged);
                if (c.status == 'U')
                    platform::edit_file(t, c.path, s.error);
            }
            ImGui::SetItemTooltip("%s   +%zu  −%zu", c.path.c_str(), c.added, c.removed);
            if (ImGui::BeginPopupContextItem()) {
                if (ImGui::MenuItem("Edit working file"))
                    platform::edit_file(t, c.path, s.error);
                if (!staged && c.status != 'U' && ImGui::MenuItem("Discard unstaged changes…"))
                    repo_dialog(s, Action::DiscardFile, c.path);
                if (!staged && c.status == 'A') {
                    if (ImGui::MenuItem("Ignore file"))
                        repo_run(s, Action::IgnoreFile, c.path);
                    if (c.path.find('/') != std::string::npos && ImGui::MenuItem("Ignore enclosing folder…"))
                        repo_dialog(s, Action::IgnoreFolder, c.path);
                }
                if (c.status == 'U') {
                    if (ImGui::MenuItem("Accept ours"))
                        repo_dialog(s, Action::ResolveOurs, c.path);
                    if (ImGui::MenuItem("Accept theirs"))
                        repo_dialog(s, Action::ResolveTheirs, c.path);
                }
                ImGui::EndPopup();
            }
            ImGui::PopID();
            ImGui::PopID();
        };
        auto group = [&](auto &&self, const std::vector<const app::Change *> &paths, size_t start) -> void {
            std::map<std::string, std::vector<const app::Change *>> directories;
            for (auto *c : paths) {
                auto slash = c->path.find('/', start);
                if (!t.tree_view || slash == std::string::npos)
                    row(*c, c->path.substr(start));
                else
                    directories[c->path.substr(start, slash - start)].push_back(c);
            }
            for (auto &[name, children] : directories)
                if (ImGui::TreeNodeEx(name.c_str(), ImGuiTreeNodeFlags_DefaultOpen)) {
                    self(self, children, start + name.size() + 1);
                    ImGui::TreePop();
                }
        };
        ImGui::PushID(staged ? "Index tree" : "Work tree");
        group(group, files, 0);
        ImGui::PopID();
        if (!count)
            tint(palette().textFaint, staged ? "Nothing staged" : "Working tree clean");
    }
    ImGui::EndChild();
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();
    ImGui::SetNextItemWidth(-1);
    ImGui::InputTextMultiline("##Message", &t.message, {-1, em(4)});
    if (t.message.empty() && !ImGui::IsItemActive())
        ImGui::GetWindowDrawList()->AddText(
            {ImGui::GetItemRectMin().x + em(.5f), ImGui::GetItemRectMin().y + em(.4f)}, palette().textFaint,
            "Commit message");
    ImGui::BeginDisabled(
        t.message.empty() || !t.repo.operation.empty() ||
        std::none_of(t.repo.changes.begin(), t.repo.changes.end(), [](auto &c) { return c.staged; }));
    if (primary("Commit staged changes"))
        repo_run(s, Action::Commit, t.message);
    ImGui::EndDisabled();
}
void file_list(app::AppState &s, app::Tab &t) {
    if (!t.files_loaded && !platform::list_files(t, s.error))
        return;
    ImGui::SetNextItemWidth(-1);
    ImGui::InputTextWithHint("##Find file", "Find file by path", &t.file_filter);
    for (const auto &p : t.files)
        if (contains(p, t.file_filter) && ImGui::Selectable(p.c_str(), t.editor_path == p))
            platform::edit_file(t, p, s.error);
}
void refresh_patch(app::AppState &s, app::Tab &t) {
    const std::string key = t.selected + "\n" + t.compare + "\n" + t.path + (t.staged ? "#S" : "#W");
    if (t.details_key == key)
        return;
    t.details_key = key;
    t.patch = {};
    t.selected_hunk = t.selected_line = -1;
    t.blame_text.clear();
    if (!t.selected.empty() || !t.path.empty()) {
        if (platform::diff(t, t.patch, s.error) && t.path.empty())
            t.revision_files = t.patch.files;
    }
}
void editor(app::AppState &s, app::Tab &t) {
    tint(palette().accent, t.editor_path);
    bool dirty = t.editor_saved != t.editor_text;
    ImGui::BeginDisabled(!dirty);
    if (ImGui::Button("Save") || ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_S, ImGuiInputFlags_RouteGlobal))
        if (platform::save_file(t, s.error))
            repo_run(s, Action::Refresh);
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ImGui::Button(dirty ? "Discard edit…" : "Close editor")) {
        if (dirty)
            ImGui::OpenPopup("Discard unsaved edit?");
        else
            t.editor_path.clear();
    }
    if (ImGui::BeginPopupModal("Discard unsaved edit?", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextWrapped("%s", t.editor_path.c_str());
        if (ImGui::Button("Discard")) {
            t.editor_path.clear();
            t.editor_text = t.editor_saved;
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Keep editing"))
            ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    if (std::any_of(t.repo.changes.begin(), t.repo.changes.end(),
                    [&](auto &c) { return c.path == t.editor_path && c.status == 'U'; })) {
        auto chunks = app::conflicts(t.editor_text);
        if (chunks.empty()) {
            if (primary("Save and mark resolved") && platform::save_file(t, s.error)) {
                repo_run(s, Action::Stage, t.editor_path);
                t.editor_path.clear();
            }
        } else {
            for (size_t i = 0; i < chunks.size(); ++i) {
                auto &c = chunks[i];
                ImGui::PushID(static_cast<int>(i));
                ImGui::Separator();
                ImGui::Text("Conflict %d of %d", static_cast<int>(i + 1), static_cast<int>(chunks.size()));
                ImGui::TextWrapped("Ours\n%s", c.ours.c_str());
                if (!c.base.empty())
                    ImGui::TextWrapped("Base\n%s", c.base.c_str());
                ImGui::TextWrapped("Theirs\n%s", c.theirs.c_str());
                const std::string *choice = nullptr;
                auto both = c.ours + c.theirs;
                if (ImGui::SmallButton("Accept ours"))
                    choice = &c.ours;
                ImGui::SameLine();
                if (ImGui::SmallButton("Accept theirs"))
                    choice = &c.theirs;
                ImGui::SameLine();
                if (ImGui::SmallButton("Accept both"))
                    choice = &both;
                ImGui::PopID();
                if (choice) {
                    t.editor_text.replace(c.start, c.end - c.start, *choice);
                    break;
                }
            }
        }
    }
    static TextEditor widget;
    static std::string document, observed;
    static int editor_theme = -1;
    const auto id = t.repo.root + t.editor_path;
    if (document != id || observed != t.editor_text) {
        widget.SetText(t.editor_text);
        auto pos = t.editor_path.rfind('.');
        widget.SetLanguage(
            pos == std::string::npos ? nullptr : TextEditor::LookupLanguageByExtension(t.editor_path.substr(pos)));
        observed = t.editor_text;
        document = id;
    }
    if (editor_theme != current_theme()) {
        editor_theme = current_theme();
        widget.SetPalette(theme_at(editor_theme).dark ? TextEditor::GetDarkPalette()
                                                      : TextEditor::GetLightPalette());
    }
    ImGui::PushFont(fonts().mono, 0);
    if (widget.Render("##Editor")) {
        auto edited = widget.GetText();
        if (t.editor_saved.find("\r\n") != std::string::npos && edited.find("\r\n") == std::string::npos) {
            std::string crlf;
            for (char ch : edited) {
                if (ch == '\n')
                    crlf += '\r';
                crlf += ch;
            }
            edited = std::move(crlf);
        }
        observed = t.editor_text = std::move(edited);
    }
    ImGui::PopFont();
}
void draw_terminal(app::Tab &t) {
    ImGui::SetNextWindowSize({em(46), em(21)}, ImGuiCond_FirstUseEver);
    if (ImGui::Begin("Terminal", &t.terminal_open)) {
        ImGui::PushFont(fonts().mono, 0);
        ImGui::BeginChild("Terminal output", {0, 0});
        bool follow = ImGui::GetScrollY() >= ImGui::GetScrollMaxY() - 1;
        auto origin = ImGui::GetCursorScreenPos();
        auto available = ImGui::GetWindowSize();
        float cw = ImGui::CalcTextSize("M").x, ch = ImGui::GetTextLineHeight();
        t.terminal_columns = std::clamp(static_cast<int>(available.x / cw), 10, 300);
        t.terminal_rows = std::clamp(static_cast<int>(available.y / ch), 3, 150);
        ImGui::GetWindowDrawList()->AddText(origin, palette().text, t.terminal_output.c_str());
        if (ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) && t.terminal_running) {
            auto &io = ImGui::GetIO();
            ImGui::GetCurrentContext()->PlatformImeData.WantTextInput = true;
            ImGui::GetCurrentContext()->PlatformImeData.ViewportId = ImGui::GetWindowViewport()->ID;
            ImVec2 cursor{origin.x + t.terminal_cursor_column * cw,
                          origin.y + (t.terminal_history_rows + t.terminal_cursor_row + 1) * ch - 2};
            ImGui::GetWindowDrawList()->AddRectFilled(cursor, {cursor.x + cw, cursor.y + 2}, palette().accent);
            if (io.KeyCtrl && io.KeyShift && ImGui::IsKeyPressed(ImGuiKey_C)) {
                ImGui::SetClipboardText(t.terminal_output.c_str());
            } else if (io.KeyCtrl && io.KeyShift && ImGui::IsKeyPressed(ImGuiKey_V)) {
                if (auto *text = ImGui::GetClipboardText())
                    t.terminal_input += text;
            } else if (io.KeyCtrl) {
                for (int k = 0; k < 26; ++k)
                    if (ImGui::IsKeyPressed(static_cast<ImGuiKey>(ImGuiKey_A + k)))
                        t.terminal_input += static_cast<char>(1 + k);
            } else {
                for (auto c : io.InputQueueCharacters)
                    if (c >= 32) {
                        char utf8[5]{};
                        ImTextCharToUtf8(utf8, c);
                        t.terminal_input += utf8;
                    }
            }
            const std::pair<ImGuiKey, const char *> keys[] = {
                {ImGuiKey_Enter, "\r"},          {ImGuiKey_Backspace, "\x7f"},   {ImGuiKey_Tab, "\t"},
                {ImGuiKey_Escape, "\x1b"},       {ImGuiKey_UpArrow, "\x1b[A"},   {ImGuiKey_DownArrow, "\x1b[B"},
                {ImGuiKey_RightArrow, "\x1b[C"}, {ImGuiKey_LeftArrow, "\x1b[D"}, {ImGuiKey_Delete, "\x1b[3~"}};
            for (auto [key, value] : keys)
                if (ImGui::IsKeyPressed(key))
                    t.terminal_input += value;
        }
        ImGui::Dummy({0, ch * (t.terminal_history_rows + t.terminal_rows)});
        if (follow)
            ImGui::SetScrollHereY(1);
        ImGui::EndChild();
        ImGui::PopFont();
    }
    ImGui::End();
}
void draw_patch(app::AppState &s, app::Tab &t) {
    if (!t.editor_path.empty()) {
        editor(s, t);
        return;
    }
    if (t.path.empty() && t.selected.empty()) {
        tint(palette().textMuted, "Select a changed file or a commit to review its patch.");
        return;
    }
    title(t.path.empty() ? t.patch.title : t.path, 1.03f);
    ImGui::Checkbox("Split view", &t.split);
    if (!t.path.empty()) {
        ImGui::SameLine();
        if (ImGui::SmallButton("Blame"))
            platform::blame(t, t.blame_text, s.error);
        ImGui::SameLine();
        if (ImGui::SmallButton("Edit file"))
            platform::edit_file(t, t.path, s.error);
        if (!t.blame_text.empty()) {
            ImGui::SameLine();
            if (ImGui::SmallButton("Back to diff"))
                t.blame_text.clear();
        }
    }
    if (t.selected.empty() && !t.path.empty() && !t.split && t.blame_text.empty()) {
        ImGui::SameLine();
        ImGui::BeginDisabled(t.selected_hunk < 0);
        if (ImGui::SmallButton(t.staged ? "Unstage hunk" : "Stage hunk") &&
            platform::apply_selection(t, t.selected_hunk, -1, s.error))
            repo_run(s, Action::Refresh);
        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::BeginDisabled(t.selected_line < 0);
        if (ImGui::SmallButton(t.staged ? "Unstage line" : "Stage line") &&
            platform::apply_selection(t, t.selected_hunk, t.selected_line, s.error))
            repo_run(s, Action::Refresh);
        ImGui::EndDisabled();
    }
    ImGui::Separator();
    ImGui::PushFont(fonts().mono, ImGui::GetStyle().FontSizeBase * .92f);
    ImGui::BeginChild("Diff content", {0, 0}, 0, ImGuiWindowFlags_HorizontalScrollbar);
    if (!t.blame_text.empty())
        ImGui::TextUnformatted(t.blame_text.c_str());
    else if (t.split) {
        if (ImGui::BeginTable("Diff sides", 2, ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_Resizable)) {
            ImGui::TableSetupColumn("Before");
            ImGui::TableSetupColumn("After");
            ImGui::TableHeadersRow();
            auto cell = [&](const app::PatchRow &r) {
                tint(r.kind == '+'   ? palette().success
                     : r.kind == '-' ? palette().danger
                                     : palette().text,
                     r.text);
            };
            for (size_t i = 0; i < t.patch.rows.size();) {
                const auto &r = t.patch.rows[i];
                if (r.kind != '-' && r.kind != '+') {
                    ImGui::TableNextRow();
                    ImGui::TableNextColumn();
                    cell(r);
                    ImGui::TableNextColumn();
                    cell(r);
                    ++i;
                    continue;
                }
                auto a = i;
                while (i < t.patch.rows.size() && t.patch.rows[i].kind == '-')
                    ++i;
                auto b = i;
                while (i < t.patch.rows.size() && t.patch.rows[i].kind == '+')
                    ++i;
                for (size_t n = 0; n < std::max(b - a, i - b); ++n) {
                    ImGui::TableNextRow();
                    ImGui::TableNextColumn();
                    if (n < b - a)
                        cell(t.patch.rows[a + n]);
                    ImGui::TableNextColumn();
                    if (n < i - b)
                        cell(t.patch.rows[b + n]);
                }
            }
            ImGui::EndTable();
        }
    } else {
        ImGuiListClipper clip;
        clip.Begin(static_cast<int>(t.patch.rows.size()));
        while (clip.Step())
            for (int i = clip.DisplayStart; i < clip.DisplayEnd; ++i) {
                const auto &r = t.patch.rows[i];
                ImGui::PushID(i);
                auto k = r.kind;
                auto color = k == '+'   ? palette().success
                             : k == '-' ? palette().danger
                             : k == '@' ? palette().link
                             : k == 'F' ? palette().accent
                                        : palette().text;
                ImGui::PushStyleColor(ImGuiCol_Text, color);
                auto p = ImGui::GetCursorScreenPos();
                std::string label = k == 'F' || k == '@' ? r.text : std::string(1, k) + " " + r.text;
                if (ImGui::Selectable(
                        "##line",
                        r.hunk >= 0 && t.selected_hunk == r.hunk &&
                            (t.selected_line < 0 || t.selected_line == r.line),
                        0,
                        {std::max(ImGui::GetContentRegionAvail().x, ImGui::CalcTextSize(label.c_str()).x),
                         ImGui::GetTextLineHeight()})) {
                    t.selected_hunk = r.hunk;
                    t.selected_line = (k == '+' || k == '-') ? r.line : -1;
                }
                if (k == '+' || k == '-' || k == ' ') {
                    if (k != ' ')
                        ImGui::GetWindowDrawList()->AddRectFilled(
                            p,
                            {ImGui::GetWindowPos().x + ImGui::GetWindowWidth(), p.y + ImGui::GetTextLineHeight()},
                            k == '+' ? palette().successFill : palette().dangerFill);
                    ImGui::GetWindowDrawList()->AddText(p, color, label.c_str(), label.c_str() + 1);
                    p.x += ImGui::CalcTextSize("  ").x;
                    draw_code_line(p, r.text, palette().text);
                } else
                    ImGui::GetWindowDrawList()->AddText(p, color, label.c_str());
                ImGui::PopStyleColor();
                ImGui::PopID();
            }
    }
    ImGui::EndChild();
    ImGui::PopFont();
}
} // namespace
void draw_repository(app::AppState &s, ImTextureID icon) {
    auto t = s.tab();
    ImGui::BeginDisabled(s.busy);
    if (t)
        refresh_patch(s, *t);
    if (s.settings.show_home || !t) {
        if (ImGui::Begin(t ? kHomeWindow : kWelcomeWindow, t ? &s.settings.show_home : nullptr)) {
            if (t)
                history(s, *t);
            else
                welcome(s, icon);
        }
        ImGui::End();
    }
    if (t) {
        sidebar(s, *t);
        if (s.settings.show_inspector) {
            if (ImGui::Begin(kInspectorWindow, &s.settings.show_inspector) && ImGui::BeginTabBar("Review")) {
                if (ImGui::BeginTabItem("Changes")) {
                    working(s, *t);
                    ImGui::EndTabItem();
                }
                if (ImGui::BeginTabItem("Files")) {
                    file_list(s, *t);
                    ImGui::EndTabItem();
                }
                ImGui::EndTabBar();
                if (!t->selected.empty() &&
                    ImGui::CollapsingHeader("Commit details", ImGuiTreeNodeFlags_DefaultOpen)) {
                    ImGui::TextWrapped("%s", t->patch.message.c_str());
                    tint(palette().textFaint, t->selected.substr(0, 12));
                    for (const auto &path : t->revision_files)
                        if (ImGui::Selectable(path.c_str(), t->path == path))
                            repo_select(*t, t->selected, path);
                }
            }
            ImGui::End();
        }
        if (s.settings.show_log) {
            if (ImGui::Begin(kLogWindow, &s.settings.show_log))
                draw_patch(s, *t);
            ImGui::End();
        }
    }
    ImGui::EndDisabled();
    if (s.show_activity) {
        if (ImGui::Begin("Activity", &s.show_activity))
            for (const auto &e : s.log)
                ImGui::TextWrapped("%s", e.text.c_str());
        ImGui::End();
    }
    if (t && t->hosting.open)
        hosted_window(s, *t);
    if (t && t->terminal_open)
        draw_terminal(*t);
    repo_dialogs(s);
}
} // namespace tpl::ui
