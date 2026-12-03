#include "platform/git_internal.h"
#include <algorithm>
#include <ctime>
#include <filesystem>
#include <map>

namespace tpl::platform::git {
namespace {
char kind(unsigned flags, bool staged) {
    if (flags & GIT_STATUS_CONFLICTED)
        return 'U';
    if (flags & (staged ? GIT_STATUS_INDEX_NEW : GIT_STATUS_WT_NEW))
        return 'A';
    if (flags & (staged ? GIT_STATUS_INDEX_DELETED : GIT_STATUS_WT_DELETED))
        return 'D';
    if (flags & (staged ? GIT_STATUS_INDEX_RENAMED : GIT_STATUS_WT_RENAMED))
        return 'R';
    return 'M';
}
std::string date(git_time_t timestamp, int offset) {
    auto t = static_cast<std::time_t>(timestamp + 60LL * offset);
    std::tm tm{};
#ifdef _WIN32
    if (gmtime_s(&tm, &t))
        return {};
#else
    if (!gmtime_r(&t, &tm))
        return {};
#endif
    char buf[24]{};
    std::strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M", &tm);
    return buf;
}
} // namespace
void snapshot(git_repository *r, const app::Request &q, app::Snapshot &s) {
    if (git_repository_is_bare(r))
        throw std::runtime_error("Open a repository with a working tree.");
    s.root = git_repository_workdir(r);
    auto path = git::utf8path(s.root);
    if (path.filename().empty())
        path = path.parent_path();
    auto name = path.filename().u8string();
    s.name.assign(name.begin(), name.end());
    Ref head;
    const int head_code = git_repository_head(head.out(), r);
    if (head_code == GIT_EUNBORNBRANCH) {
        check(git_reference_lookup(head.out(), r, "HEAD"));
        s.branch = str(git_reference_symbolic_target(head));
        if (s.branch.starts_with("refs/heads/"))
            s.branch.erase(0, 11);
    } else {
        check(head_code);
        s.head = oid(git_reference_target(head));
        s.branch = git_repository_head_detached(r) == 1 ? "Detached " + s.head.substr(0, 8)
                                                        : str(git_reference_shorthand(head));
    }
    Ref upstream;
    if (!s.head.empty() && git_branch_upstream(upstream.out(), head) == 0 && git_reference_target(upstream))
        check(git_graph_ahead_behind(&s.ahead, &s.behind, r, git_reference_target(head),
                                     git_reference_target(upstream)));
    switch (git_repository_state(r)) {
    case GIT_REPOSITORY_STATE_NONE:
        break;
    case GIT_REPOSITORY_STATE_MERGE:
        s.operation = "Merge";
        break;
    case GIT_REPOSITORY_STATE_CHERRYPICK:
        s.operation = "Cherry-pick";
        break;
    case GIT_REPOSITORY_STATE_REVERT:
        s.operation = "Revert";
        break;
    case GIT_REPOSITORY_STATE_REBASE_MERGE:
        s.operation = "Rebase";
        break;
    default:
        s.operation = "Git operation";
        break;
    }
    Sig sig;
    if (git_signature_default(sig.out(), r) == 0) {
        s.author = str(static_cast<git_signature *>(sig)->name);
        s.email = str(static_cast<git_signature *>(sig)->email);
    }
    git_status_options opts = GIT_STATUS_OPTIONS_INIT;
    opts.flags = GIT_STATUS_OPT_INCLUDE_UNTRACKED | GIT_STATUS_OPT_RECURSE_UNTRACKED_DIRS;
    Handle<git_status_list, git_status_list_free> status;
    check(git_status_list_new(status.out(), r, &opts));
    for (size_t i = 0; i < git_status_list_entrycount(status); ++i) {
        const auto *e = git_status_byindex(status, i);
        auto add = [&](const git_diff_delta *d, bool staged) {
            if (d)
                s.changes.push_back(
                    {str(d->new_file.path), str(d->old_file.path), kind(e->status, staged), staged});
        };
        add(e->head_to_index, true);
        add(e->index_to_workdir, false);
    }
    for (bool staged : {false, true}) {
        if (std::none_of(s.changes.begin(), s.changes.end(), [&](auto &c) { return c.staged == staged; }))
            continue;
        git_diff_options opts_diff = GIT_DIFF_OPTIONS_INIT;
        opts_diff.flags =
            GIT_DIFF_INCLUDE_UNTRACKED | GIT_DIFF_RECURSE_UNTRACKED_DIRS | GIT_DIFF_SHOW_UNTRACKED_CONTENT;
        Diff d;
        if (staged) {
            auto base = tree(r, "HEAD");
            check(git_diff_tree_to_index(d.out(), r, base, nullptr, &opts_diff));
        } else
            check(git_diff_index_to_workdir(d.out(), r, nullptr, &opts_diff));
        std::map<std::string, app::Change *> entries;
        for (auto &change : s.changes)
            if (change.staged == staged)
                entries[change.path] = &change;
        for (size_t i = 0; i < git_diff_num_deltas(d); ++i) {
            const auto *delta = git_diff_get_delta(d, i);
            auto it = entries.find(str(delta->new_file.path));
            if (it == entries.end())
                continue;
            Handle<git_patch, git_patch_free> patch;
            check(git_patch_from_diff(patch.out(), d, i));
            size_t context = 0;
            if (patch)
                check(git_patch_line_stats(&context, &it->second->added, &it->second->removed, patch));
        }
    }
    Handle<git_revwalk, git_revwalk_free> walk;
    check(git_revwalk_new(walk.out(), r));
    check(git_revwalk_sorting(walk, GIT_SORT_TOPOLOGICAL | GIT_SORT_TIME));
    if (!s.head.empty())
        check(git_revwalk_push_head(walk));
    std::map<std::string, std::vector<std::string>> labels;
    Handle<git_reference_iterator, git_reference_iterator_free> iter;
    check(git_reference_iterator_new(iter.out(), r));
    Ref ref;
    int rc = 0;
    while ((rc = git_reference_next(ref.out(), iter)) == 0) {
        if (!git_reference_is_branch(ref) && !git_reference_is_remote(ref) && !git_reference_is_tag(ref))
            continue;
        Obj obj;
        if (git_reference_peel(obj.out(), ref, GIT_OBJECT_COMMIT) < 0)
            continue;
        auto id = oid(git_object_id(obj));
        auto shortname = str(git_reference_shorthand(ref));
        (git_reference_is_tag(ref) ? s.tags : s.branches).push_back({shortname, id});
        labels[id].push_back(shortname);
        check(git_revwalk_push(walk, git_object_id(obj)));
    }
    if (rc != GIT_ITEROVER)
        check(rc);
    git_oid id{};
    while (static_cast<int>(s.history.size()) < q.depth && (rc = git_revwalk_next(&id, walk)) == 0) {
        Commit c;
        check(git_commit_lookup(c.out(), r, &id));
        if (!q.history_path.empty()) {
            Tree current, previous;
            check(git_commit_tree(current.out(), c));
            if (git_commit_parentcount(c))
                previous = tree(r, oid(git_commit_parent_id(c, 0)));
            git_diff_options path_opts = GIT_DIFF_OPTIONS_INIT;
            char *pattern = const_cast<char *>(q.history_path.c_str());
            path_opts.pathspec = {&pattern, 1};
            Diff changes;
            check(git_diff_tree_to_tree(changes.out(), r, previous, current, &path_opts));
            if (!git_diff_num_deltas(changes))
                continue;
        }
        app::Revision v;
        v.id = oid(&id);
        v.subject = str(git_commit_summary(c));
        v.author = str(git_commit_author(c)->name);
        v.date = date(git_commit_time(c), git_commit_time_offset(c));
        for (unsigned i = 0; i < git_commit_parentcount(c); ++i)
            v.parents.push_back(oid(git_commit_parent_id(c, i)));
        v.labels = labels[v.id];
        s.history.push_back(std::move(v));
    }
    if (rc != GIT_ITEROVER)
        check(rc);
    app::assign_lanes(s.history);
    Strings remotes;
    check(git_remote_list(&remotes.value, r));
    for (size_t i = 0; i < remotes.value.count; ++i) {
        Remote remote;
        check(git_remote_lookup(remote.out(), r, remotes.value.strings[i]));
        s.remotes.push_back({remotes.value.strings[i], str(git_remote_url(remote))});
    }
    check(git_stash_foreach(
        r,
        [](size_t, const char *message, const git_oid *id, void *data) {
            static_cast<app::Snapshot *>(data)->stashes.push_back({str(message), oid(id)});
            return 0;
        },
        &s));
    check(git_submodule_foreach(
        r,
        [](git_submodule *sub, const char *name, void *data) {
            static_cast<app::Snapshot *>(data)->submodules.push_back({str(name), str(git_submodule_path(sub))});
            return 0;
        },
        &s));
    Strings worktrees;
    check(git_worktree_list(&worktrees.value, r));
    for (size_t i = 0; i < worktrees.value.count; ++i) {
        Handle<git_worktree, git_worktree_free> wt;
        if (git_worktree_lookup(wt.out(), r, worktrees.value.strings[i]) == 0)
            s.worktrees.push_back({worktrees.value.strings[i], str(git_worktree_path(wt))});
    }
}
} // namespace tpl::platform::git

namespace tpl::platform {
bool execute(const app::Request &q, app::Snapshot &out, std::string &error) {
    try {
        git::Runtime runtime;
        git::Repo repo;
        if (!git::utf8path(q.root).is_absolute())
            throw std::runtime_error("Enter an absolute repository folder path.");
        if (q.action == app::Action::Clone)
            git::clone(q, repo);
        else if (q.action == app::Action::Init) {
            git_repository_init_options opts = GIT_REPOSITORY_INIT_OPTIONS_INIT;
            opts.flags = GIT_REPOSITORY_INIT_MKPATH | GIT_REPOSITORY_INIT_NO_REINIT;
            opts.initial_head = "main";
            git::check(git_repository_init_ext(repo.out(), q.root.c_str(), &opts));
        } else
            git::check(git_repository_open(repo.out(), q.root.c_str()));
        git::mutate(repo, q);
        app::Snapshot next;
        git::snapshot(repo, q, next);
        out = std::move(next);
        error.clear();
        return true;
    } catch (const std::exception &e) {
        error = e.what();
        return false;
    }
}
} // namespace tpl::platform
