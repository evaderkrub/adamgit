#pragma once
#include "app/hosting.h"
#include <string>
#include <vector>

namespace tpl::app {
struct Change {
    std::string path;
    std::string previous;
    char status = 'M';
    bool staged = false;
    size_t added = 0, removed = 0;
};
struct Revision {
    std::string id, subject, author, date;
    std::vector<std::string> parents, labels;
    int lane = 0;
    // Each pair connects a lane above this commit to a lane below it.
    std::vector<std::pair<int, int>> edges;
};
struct Reference {
    std::string name, id;
};
struct Snapshot {
    std::string root, name, branch, head, operation, author, email;
    size_t ahead = 0, behind = 0;
    std::vector<Change> changes;
    std::vector<Revision> history;
    std::vector<Reference> branches, tags, remotes, stashes, submodules, worktrees;
};
enum class Action {
    Refresh,
    Init,
    Clone,
    DiscardFile,
    IgnoreFile,
    IgnoreFolder,
    Stage,
    Unstage,
    StageAll,
    UnstageAll,
    Commit,
    Amend,
    Branch,
    Checkout,
    RenameBranch,
    SetUpstream,
    WorktreeAdd,
    WorktreeRemove,
    WorktreeLock,
    WorktreeUnlock,
    SubmoduleAdd,
    SubmoduleUpdate,
    SubmoduleSync,
    SetRemoteUrl,
    PushTag,
    DeleteBranch,
    Tag,
    DeleteTag,
    AddRemote,
    DeleteRemote,
    Fetch,
    Push,
    Pull,
    Stash,
    ApplyStash,
    PopStash,
    DropStash,
    Merge,
    CherryPick,
    Revert,
    Rebase,
    Continue,
    Abort,
    InteractiveRebase,
    ResetSoft,
    ResetMixed,
    ResetHard,
    Identity,
    ResolveOurs,
    ResolveTheirs
};
struct Request {
    Action action = Action::Refresh;
    std::string root, value, extra, username, token;
    int depth = 300;
    bool auto_stash = true, background = false;
    std::string history_path;
    std::string credential_origin, signing_key, passphrase;
};
struct PatchRow {
    std::string text;
    int hunk = -1, line = -1;
    char kind = ' ';
};
struct Patch {
    std::string title, message, text;
    std::vector<std::string> files;
    std::vector<PatchRow> rows;
};
struct Tab {
    Snapshot repo;
    Hosting hosting;
    int depth = 300;
    std::string filter, author_filter, date_from, date_to, path_filter;
    std::string selected, compare, path, scroll_to, message, details_key;
    bool staged = false, split = false, tree_view = false;
    std::string history_path;
    Patch patch;
    std::vector<std::string> files;
    std::vector<std::string> revision_files;
    std::string file_filter, editor_path, editor_text, editor_saved, blame_text;
    int selected_hunk = -1, selected_line = -1;
    bool files_loaded = false;
    std::string signing_key, passphrase;
    bool signing_options = false;
    bool terminal_open = false, terminal_running = false;
    int terminal_rows = 20, terminal_columns = 80;
    std::string terminal_output, terminal_input;
    int terminal_cursor_row = 0, terminal_cursor_column = 0, terminal_history_rows = 0;
};
void assign_lanes(std::vector<Revision> &history);
} // namespace tpl::app
