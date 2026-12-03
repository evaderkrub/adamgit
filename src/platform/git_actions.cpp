#include "platform/git_internal.h"
#include "app_info.h"
#include <git2/sys/errors.h>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <algorithm>

namespace tpl::platform::git {
using app::Action;
namespace {
void update_index(git_repository *r, const app::Request &q) {
    auto idx = index(r);
    if (q.action == Action::StageAll)
        check(git_index_add_all(idx, nullptr, GIT_INDEX_ADD_DEFAULT, nullptr, nullptr));
    else if (q.action == Action::UnstageAll) {
        auto baseline = tree(r, "HEAD");
        if (baseline)
            check(git_index_read_tree(idx, baseline));
        else
            check(git_index_clear(idx));
    } else if (q.action == Action::Stage) {
        unsigned status = 0;
        check(git_status_file(&status, r, q.value.c_str()));
        if (status & GIT_STATUS_WT_DELETED)
            check(git_index_remove_bypath(idx, q.value.c_str()));
        else
            check(git_index_add_bypath(idx, q.value.c_str()));
    } else {
        auto baseline = tree(r, "HEAD");
        Handle<git_tree_entry, git_tree_entry_free> e;
        int rc = baseline ? git_tree_entry_bypath(e.out(), baseline, q.value.c_str()) : GIT_ENOTFOUND;
        if (rc == GIT_ENOTFOUND)
            check(git_index_remove_bypath(idx, q.value.c_str()));
        else {
            check(rc);
            git_index_entry entry{};
            entry.path = q.value.c_str();
            entry.mode = git_tree_entry_filemode(e);
            entry.id = *git_tree_entry_id(e);
            check(git_index_add(idx, &entry));
        }
    }
    check(git_index_write(idx));
}
void commit(git_repository *r, const std::string &message, bool amend, const Signing &signing) {
    if (message.find_first_not_of(" \t\r\n") == std::string::npos)
        throw std::runtime_error("Enter a commit message.");
    auto sig = signature(r);
    auto idx = index(r);
    git_oid tree_id{}, id{};
    check(git_index_write_tree(&tree_id, idx));
    Tree t;
    check(git_tree_lookup(t.out(), r, &tree_id));
    std::vector<Commit> parents;
    if (git_repository_head_unborn(r) != 1)
        parents.push_back(revision(r, "HEAD"));
    const int state = git_repository_state(r);
    if (state == GIT_REPOSITORY_STATE_MERGE) {
        std::vector<git_oid> ids;
        check(git_repository_mergehead_foreach(
            r,
            [](const git_oid *merge, void *data) {
                static_cast<std::vector<git_oid> *>(data)->push_back(*merge);
                return 0;
            },
            &ids));
        for (const auto &merge : ids)
            parents.push_back(revision(r, oid(&merge)));
    }
    std::vector<const git_commit *> ptrs;
    for (auto &p : parents)
        ptrs.push_back(p);
    const git_signature *author = sig;
    Commit original;
    Ref before;
    auto status = git_repository_head(before.out(), r);
    if (status != GIT_EUNBORNBRANCH)
        check(status);
    if (amend) {
        if (parents.empty() || state != GIT_REPOSITORY_STATE_NONE)
            throw std::runtime_error("Amend requires an existing HEAD and no active operation.");
        original = std::move(parents.front());
        author = git_commit_author(original);
        parents.clear();
        ptrs.clear();
        for (unsigned i = 0; i < git_commit_parentcount(original); ++i)
            parents.push_back(revision(r, oid(git_commit_parent_id(original, i))));
        for (auto &p : parents)
            ptrs.push_back(p);
    } else if (parents.size() == 1 && state == GIT_REPOSITORY_STATE_NONE &&
               git_oid_equal(git_commit_tree_id(parents.front()), &tree_id))
        throw std::runtime_error("Stage changes before committing.");
    if (state == GIT_REPOSITORY_STATE_CHERRYPICK) {
        original = revision(r, "CHERRY_PICK_HEAD");
        author = git_commit_author(original);
    }
    signing.create(id, author, sig, message.c_str(), t, ptrs.size(), ptrs.data());
    Ref updated;
    if (status == GIT_EUNBORNBRANCH) {
        Ref symbolic;
        check(git_reference_lookup(symbolic.out(), r, "HEAD"));
        check(git_reference_create(updated.out(), r, git_reference_symbolic_target(symbolic), &id, 0,
                                   message.c_str()));
    } else {
        auto expected = amend ? git_commit_id(original) : git_commit_id(parents.front());
        check(git_reference_create_matching(updated.out(), r, git_reference_name(before), &id, 1, expected,
                                            message.c_str()));
    }
    if (state != GIT_REPOSITORY_STATE_NONE)
        check(git_repository_state_cleanup(r));
}
void switch_to(git_repository *r, const std::string &target) {
    auto c = revision(r, target);
    Ref branch;
    auto opts = git_checkout_options GIT_CHECKOUT_OPTIONS_INIT;
    opts.checkout_strategy = GIT_CHECKOUT_SAFE | GIT_CHECKOUT_RECREATE_MISSING;
    const bool local = git_branch_lookup(branch.out(), r, target.c_str(), GIT_BRANCH_LOCAL) == 0;
    check(git_checkout_tree(r, reinterpret_cast<git_object *>(static_cast<git_commit *>(c)), &opts));
    if (local)
        check(git_repository_set_head(r, git_reference_name(branch)));
    else
        check(git_repository_set_head_detached(r, git_commit_id(c)));
}
void stash(git_repository *r, const app::Request &q) {
    if (q.action == Action::Stash) {
        auto sig = signature(r);
        git_oid id{};
        check(git_stash_save(&id, r, sig, q.value.c_str(), GIT_STASH_INCLUDE_UNTRACKED));
        return;
    }
    std::vector<std::string> ids;
    check(git_stash_foreach(
        r,
        [](size_t, const char *, const git_oid *id, void *data) {
            static_cast<std::vector<std::string> *>(data)->push_back(oid(id));
            return 0;
        },
        &ids));
    auto at = std::find(ids.begin(), ids.end(), q.value);
    if (at == ids.end())
        throw std::runtime_error("This stash no longer exists.");
    auto i = static_cast<size_t>(at - ids.begin());
    if (q.action == Action::PopStash)
        check(git_stash_pop(r, i, nullptr));
    else if (q.action == Action::ApplyStash)
        check(git_stash_apply(r, i, nullptr));
    else
        check(git_stash_drop(r, i));
}
bool conflicted(git_repository *r) {
    auto i = index(r);
    return git_index_has_conflicts(i) != 0;
}
int rebase_sign(git_oid *id, const git_signature *author, const git_signature *committer, const char *,
                const char *message, const git_tree *tree, size_t count, const git_commit *parents[], void *data) {
    try {
        static_cast<const Signing *>(data)->create(*id, author, committer, message, tree, count, parents);
        return 0;
    } catch (const std::exception &e) {
        git_error_set_str(GIT_ERROR_CALLBACK, e.what());
        return -1;
    }
}
git_rebase_options rebase_options(const Signing &signing) {
    git_rebase_options opts = GIT_REBASE_OPTIONS_INIT;
    opts.commit_create_cb = rebase_sign;
    opts.payload = const_cast<Signing *>(&signing);
    return opts;
}
void advance(git_repository *r, git_rebase *rb, bool resume) {
    auto sig = signature(r);
    for (;;) {
        if (!resume) {
            git_rebase_operation *op = nullptr;
            int rc = git_rebase_next(&op, rb);
            if (rc == GIT_ITEROVER)
                break;
            check(rc);
        }
        if (conflicted(r))
            return;
        git_oid id{};
        int rc = git_rebase_commit(&id, rb, nullptr, sig, nullptr, nullptr);
        if (rc != GIT_EAPPLIED)
            check(rc);
        resume = false;
    }
    check(git_rebase_finish(rb, sig));
}
void integrate(git_repository *r, Action action, const std::string &target, const Signing &signing) {
    auto c = revision(r, target);
    Annotated annotation;
    check(git_annotated_commit_lookup(annotation.out(), r, git_commit_id(c)));
    if (action == Action::Rebase) {
        Rebase rb;
        auto opts = rebase_options(signing);
        check(git_rebase_init(rb.out(), r, nullptr, annotation, nullptr, &opts));
        advance(r, rb, false);
        return;
    }
    std::string message;
    if (action == Action::Merge || action == Action::Pull) {
        const git_annotated_commit *heads[] = {annotation};
        git_merge_analysis_t analysis{};
        git_merge_preference_t pref{};
        check(git_merge_analysis(&analysis, &pref, r, heads, 1));
        if (analysis & GIT_MERGE_ANALYSIS_UP_TO_DATE)
            return;
        if ((analysis & GIT_MERGE_ANALYSIS_FASTFORWARD) && !(pref & GIT_MERGE_PREFERENCE_NO_FASTFORWARD)) {
            git_checkout_options opts = GIT_CHECKOUT_OPTIONS_INIT;
            opts.checkout_strategy = GIT_CHECKOUT_SAFE;
            Ref head, updated;
            check(git_repository_head(head.out(), r));
            check(git_checkout_tree(r, reinterpret_cast<git_object *>(static_cast<git_commit *>(c)), &opts));
            check(git_reference_set_target(updated.out(), head, git_commit_id(c), "Fast-forward"));
            return;
        }
        if (pref & GIT_MERGE_PREFERENCE_FASTFORWARD_ONLY)
            throw std::runtime_error("A fast-forward merge is unavailable.");
        check(git_merge(r, heads, 1, nullptr, nullptr));
        message = "Merge " + target;
    } else if (action == Action::CherryPick) {
        check(git_cherrypick(r, c, nullptr));
        message = str(git_commit_message(c));
    } else {
        check(git_revert(r, c, nullptr));
        message = "Revert \"" + str(git_commit_summary(c)) + "\"";
    }
    if (!conflicted(r))
        commit(r, message, false, signing);
}

} // namespace
void transfer(git_repository *r, const app::Request &q);
void manage_checkout(git_repository *r, const app::Request &q);
void mutate(git_repository *r, const app::Request &q) {
    const Signing signing(r, q);
    const int state = git_repository_state(r);
    if (state != GIT_REPOSITORY_STATE_NONE) {
        if (q.action != Action::Refresh && q.action != Action::Stage && q.action != Action::StageAll &&
            q.action != Action::Identity && q.action != Action::ResolveOurs && q.action != Action::ResolveTheirs &&
            q.action != Action::Continue && q.action != Action::Abort)
            throw std::runtime_error("Finish or abort the active repository operation first.");
    }
    Ref ref;
    switch (q.action) {
    case Action::Refresh:
    case Action::Init:
    case Action::Clone:
        return;
    case Action::DiscardFile:
    case Action::IgnoreFile:
    case Action::IgnoreFolder: {
        unsigned status = 0;
        check(git_status_file(&status, r, q.value.c_str()));
        auto relative = utf8path(q.value);
        if (relative.empty() || relative.is_absolute() || relative.lexically_normal() != relative ||
            *relative.begin() == "..")
            throw std::runtime_error("Select a working-tree file.");
        if (q.action == Action::DiscardFile) {
            if (status & GIT_STATUS_CONFLICTED)
                throw std::runtime_error("Resolve this file using the conflict editor.");
            if (status & GIT_STATUS_WT_NEW) {
                const auto path = utf8path(git_repository_workdir(r)) / relative;
                if (std::filesystem::is_directory(std::filesystem::symlink_status(path)))
                    throw std::runtime_error("Select an individual untracked file.");
                std::filesystem::remove(path);
            } else {
                auto idx = index(r);
                if (!git_index_get_bypath(idx, q.value.c_str(), 0))
                    throw std::runtime_error("The path is absent from the index.");
                git_checkout_options opts = GIT_CHECKOUT_OPTIONS_INIT;
                opts.checkout_strategy = GIT_CHECKOUT_FORCE | GIT_CHECKOUT_DISABLE_PATHSPEC_MATCH;
                char *path = const_cast<char *>(q.value.c_str());
                opts.paths = {&path, 1};
                check(git_checkout_index(r, idx, &opts));
            }
            return;
        }
        if (!(status & GIT_STATUS_WT_NEW))
            throw std::runtime_error("Ignore rules apply to untracked files.");
        std::string target = q.value;
        if (q.action == Action::IgnoreFolder) {
            auto slash = target.rfind('/');
            if (slash == target.npos)
                throw std::runtime_error("Select a file inside a folder.");
            target.resize(slash + 1);
        }
        if (target.find_first_of("\r\n") != target.npos)
            throw std::runtime_error("This path cannot be represented on one ignore line.");
        std::string pattern = "/";
        for (char c : target) {
            if (std::string_view("*?[]\\!# ").find(c) != std::string_view::npos)
                pattern += '\\';
            pattern += c;
        }
        const auto path = utf8path(git_repository_workdir(r)) / ".gitignore";
        if (std::filesystem::is_symlink(path))
            throw std::runtime_error("The ignore file is a symbolic link.");
        std::ifstream input(path, std::ios::binary);
        std::string content((std::istreambuf_iterator<char>(input)), {});
        input.close();
        std::istringstream lines(content);
        std::string line;
        while (std::getline(lines, line)) {
            if (line.ends_with('\r'))
                line.pop_back();
            if (line == pattern)
                return;
        }
        std::ofstream out(path, std::ios::binary | std::ios::app);
        if (!content.empty() && !content.ends_with('\n'))
            out << '\n';
        out << pattern << '\n';
        out.close();
        if (!out)
            throw std::runtime_error("Could not update .gitignore.");
        return;
    }
    case Action::Stage:
    case Action::Unstage:
    case Action::StageAll:
    case Action::UnstageAll:
        update_index(r, q);
        return;
    case Action::Commit:
    case Action::Amend:
        commit(r, q.value, q.action == Action::Amend, signing);
        return;
    case Action::Branch: {
        auto c = revision(r, q.extra.empty() ? "HEAD" : q.extra);
        check(git_branch_create(ref.out(), r, q.value.c_str(), c, 0));
        return;
    }
    case Action::InteractiveRebase:
        replay(r, q, signing);
        return;
    case Action::Checkout:
        switch_to(r, q.value);
        return;
    case Action::WorktreeAdd:
    case Action::WorktreeRemove:
    case Action::WorktreeLock:
    case Action::WorktreeUnlock:
    case Action::SubmoduleAdd:
    case Action::SubmoduleUpdate:
    case Action::SubmoduleSync:
        manage_checkout(r, q);
        return;
    case Action::SetRemoteUrl:
        check(git_remote_set_url(r, q.value.c_str(), q.extra.c_str()));
        return;
    case Action::RenameBranch: {
        Ref renamed;
        check(git_branch_lookup(ref.out(), r, q.value.c_str(), GIT_BRANCH_LOCAL));
        check(git_branch_move(renamed.out(), ref, q.extra.c_str(), 0));
        return;
    }
    case Action::SetUpstream: {
        check(git_repository_head(ref.out(), r));
        check(git_branch_set_upstream(ref, q.value.c_str()));
        return;
    }
    case Action::PushTag:
        transfer(r, q);
        return;
    case Action::DeleteBranch:
        check(git_branch_lookup(ref.out(), r, q.value.c_str(), GIT_BRANCH_LOCAL));
        check(git_branch_delete(ref));
        return;
    case Action::Tag: {
        auto c = revision(r, q.extra.empty() ? "HEAD" : q.extra);
        auto sig = signature(r);
        git_oid id{};
        check(git_tag_create(&id, r, q.value.c_str(), reinterpret_cast<git_object *>(static_cast<git_commit *>(c)),
                             sig, q.value.c_str(), 0));
        return;
    }
    case Action::DeleteTag:
        check(git_tag_delete(r, q.value.c_str()));
        return;
    case Action::AddRemote: {
        Remote remote;
        check(git_remote_create(remote.out(), r, q.value.c_str(), q.extra.c_str()));
        return;
    }
    case Action::DeleteRemote:
        check(git_remote_delete(r, q.value.c_str()));
        return;
    case Action::Fetch:
    case Action::Push:
    case Action::Pull: {
        transfer(r, q);
        if (q.action == Action::Pull) {
            Ref head, up;
            check(git_repository_head(head.out(), r));
            check(git_branch_upstream(up.out(), head));
            git_oid autosaved{};
            bool saved = false;
            if (q.auto_stash) {
                git_status_options opts = GIT_STATUS_OPTIONS_INIT;
                opts.flags = GIT_STATUS_OPT_INCLUDE_UNTRACKED;
                Handle<git_status_list, git_status_list_free> list;
                check(git_status_list_new(list.out(), r, &opts));
                if (git_status_list_entrycount(list)) {
                    auto sig = signature(r);
                    check(git_stash_save(&autosaved, r, sig, APP_DISPLAY_NAME ": before pull", GIT_STASH_INCLUDE_UNTRACKED));
                    saved = true;
                }
            }
            try {
                integrate(r, Action::Pull, git_reference_name(up), signing);
            } catch (...) {
                if (saved && git_repository_state(r) == GIT_REPOSITORY_STATE_NONE) {
                    app::Request pop;
                    pop.action = Action::PopStash;
                    pop.value = oid(&autosaved);
                    stash(r, pop);
                }
                throw;
            }
            if (saved) {
                if (conflicted(r))
                    throw std::runtime_error(
                        "Resolve the merge, then reapply the saved stash named " APP_DISPLAY_NAME ": before pull.");
                app::Request pop;
                pop.action = Action::PopStash;
                pop.value = oid(&autosaved);
                stash(r, pop);
            }
        }
        return;
    }
    case Action::Identity: {
        Sig validated;
        check(git_signature_now(validated.out(), q.value.c_str(), q.extra.c_str()));
        Handle<git_config, git_config_free> cfg, local;
        check(git_repository_config(cfg.out(), r));
        check(git_config_open_level(local.out(), cfg, GIT_CONFIG_LEVEL_LOCAL));
        check(git_config_set_string(local, "user.name", q.value.c_str()));
        check(git_config_set_string(local, "user.email", q.extra.c_str()));
        return;
    }
    case Action::Stash:
    case Action::PopStash:
    case Action::ApplyStash:
    case Action::DropStash:
        stash(r, q);
        return;
    case Action::Merge:
    case Action::Rebase:
    case Action::CherryPick:
    case Action::Revert:
        integrate(r, q.action, q.value, signing);
        return;
    case Action::Continue: {
        if (state == GIT_REPOSITORY_STATE_REBASE_MERGE) {
            Rebase rb;
            auto opts = rebase_options(signing);
            check(git_rebase_open(rb.out(), r, &opts));
            advance(r, rb, true);
            return;
        }
        if (state != GIT_REPOSITORY_STATE_MERGE && state != GIT_REPOSITORY_STATE_CHERRYPICK &&
            state != GIT_REPOSITORY_STATE_REVERT)
            throw std::runtime_error("This repository operation cannot be continued here.");
        Buffer msg;
        check(git_repository_message(&msg.value, r));
        commit(r, q.value.empty() ? str(msg.value.ptr) : q.value, false, signing);
        return;
    }
    case Action::Abort: {
        if (state == GIT_REPOSITORY_STATE_REBASE_MERGE) {
            Rebase rb;
            check(git_rebase_open(rb.out(), r, nullptr));
            check(git_rebase_abort(rb));
            return;
        }
        if (state != GIT_REPOSITORY_STATE_MERGE && state != GIT_REPOSITORY_STATE_REVERT &&
            state != GIT_REPOSITORY_STATE_CHERRYPICK)
            throw std::runtime_error("This repository operation cannot be aborted here.");
        auto head = revision(r, "HEAD");
        check(git_reset(r, reinterpret_cast<git_object *>(static_cast<git_commit *>(head)), GIT_RESET_HARD,
                        nullptr));
        return;
    }
    case Action::ResetSoft:
    case Action::ResetMixed:
    case Action::ResetHard: {
        auto c = revision(r, q.value);
        auto type = q.action == Action::ResetSoft    ? GIT_RESET_SOFT
                    : q.action == Action::ResetMixed ? GIT_RESET_MIXED
                                                     : GIT_RESET_HARD;
        check(git_reset(r, reinterpret_cast<git_object *>(static_cast<git_commit *>(c)), type, nullptr));
        return;
    }
    case Action::ResolveOurs:
    case Action::ResolveTheirs: {
        auto idx = index(r);
        const git_index_entry *base = nullptr, *ours = nullptr, *theirs = nullptr;
        check(git_index_conflict_get(&base, &ours, &theirs, idx, q.value.c_str()));
        const auto *choice = q.action == Action::ResolveOurs ? ours : theirs;
        if (!choice) {
            auto path = git::utf8path(git_repository_workdir(r)) / git::utf8path(q.value);
            std::filesystem::remove(path);
            check(git_index_remove_bypath(idx, q.value.c_str()));
        } else {
            git_checkout_options opts = GIT_CHECKOUT_OPTIONS_INIT;
            opts.checkout_strategy =
                GIT_CHECKOUT_FORCE | GIT_CHECKOUT_DISABLE_PATHSPEC_MATCH |
                (q.action == Action::ResolveOurs ? GIT_CHECKOUT_USE_OURS : GIT_CHECKOUT_USE_THEIRS);
            char *path = const_cast<char *>(q.value.c_str());
            opts.paths = {&path, 1};
            check(git_checkout_index(r, idx, &opts));
            check(git_index_add_bypath(idx, q.value.c_str()));
        }
        check(git_index_write(idx));
        return;
    }
    }
}
} // namespace tpl::platform::git
