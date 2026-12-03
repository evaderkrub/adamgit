#include "platform/git_internal.h"
#include <algorithm>
namespace tpl::platform::git {
namespace {
struct Login {
    const app::Request &q;
    bool used = false;
    std::string url, rejected;
};
git_remote_callbacks callbacks(Login &login) {
    git_remote_callbacks cb = GIT_REMOTE_CALLBACKS_INIT;
    cb.payload = &login;
    cb.credentials = [](git_credential **out, const char *url, const char *username, unsigned allowed,
                        void *data) {
        auto &l = *static_cast<Login *>(data);
        if ((allowed & GIT_CREDENTIAL_USERNAME) && username)
            return git_credential_username_new(out, username);
        if ((allowed & GIT_CREDENTIAL_SSH_KEY) && !l.used) {
            l.used = true;
            return git_credential_ssh_key_from_agent(out, username ? username : "git");
        }
        app::HostProject p;
        if (!l.q.credential_origin.empty() && (!app::parse_remote(l.url, p) || p.origin != l.q.credential_origin))
            return static_cast<int>(GIT_PASSTHROUGH);
        if (l.used || l.q.token.empty() || !(allowed & GIT_CREDENTIAL_USERPASS_PLAINTEXT) ||
            !l.url.starts_with("https://") || l.url != str(url))
            return static_cast<int>(GIT_PASSTHROUGH);
        l.used = true;
        return git_credential_userpass_plaintext_new(out, l.q.username.empty() ? "oauth2" : l.q.username.c_str(),
                                                     l.q.token.c_str());
    };
    cb.push_update_reference = [](const char *, const char *status, void *data) {
        if (status)
            static_cast<Login *>(data)->rejected = status;
        return 0;
    };
    return cb;
}
} // namespace
void clone(const app::Request &q, Repo &result) {
    Login login{q, false, q.value, {}};
    git_clone_options opts = GIT_CLONE_OPTIONS_INIT;
    opts.fetch_opts.callbacks = callbacks(login);
    check(git_clone(result.out(), q.value.c_str(), q.root.c_str(), &opts));
}
void transfer(git_repository *r, const app::Request &q) {
    Remote remote;
    check(git_remote_lookup(remote.out(), r, q.value.c_str()));
    bool push = q.action == app::Action::Push || q.action == app::Action::PushTag;
    const char *url = push ? git_remote_pushurl(remote) : nullptr;
    Login login{q, false, str(url ? url : git_remote_url(remote)), {}};
    if (push) {
        Ref head;
        if (q.action == app::Action::PushTag)
            check(git_reference_lookup(head.out(), r, ("refs/tags/" + q.extra).c_str()));
        else
            check(git_repository_head(head.out(), r));
        if (q.action != app::Action::PushTag && !git_reference_is_branch(head))
            throw std::runtime_error("Check out a local branch before pushing.");
        std::string full = git_reference_name(head);
        std::string spec = full + ":" + full;
        char *ptr = spec.data();
        git_strarray specs{&ptr, 1};
        git_push_options opts = GIT_PUSH_OPTIONS_INIT;
        opts.callbacks = callbacks(login);
        check(git_remote_push(remote, &specs, &opts));
        if (!login.rejected.empty())
            throw std::runtime_error(login.rejected);
        if (q.action == app::Action::PushTag)
            return;
        Ref upstream;
        if (git_branch_upstream(upstream.out(), head) == GIT_ENOTFOUND)
            check(git_branch_set_upstream(head, (q.value + "/" + git_reference_shorthand(head)).c_str()));
    } else {
        if (q.action == app::Action::Pull) {
            Ref head, upstream;
            Buffer name;
            check(git_repository_head(head.out(), r));
            check(git_branch_upstream(upstream.out(), head));
            check(git_branch_remote_name(&name.value, r, git_reference_name(upstream)));
            if (q.value != str(name.value.ptr))
                throw std::runtime_error("Choose the remote tracked by the current branch.");
        }
        git_fetch_options opts = GIT_FETCH_OPTIONS_INIT;
        opts.callbacks = callbacks(login);
        check(git_remote_fetch(remote, nullptr, &opts, nullptr));
    }
}
void manage_checkout(git_repository *r, const app::Request &q) {
    using app::Action;
    Handle<git_worktree, git_worktree_free> wt;
    if (q.action == Action::WorktreeAdd) {
        if (!utf8path(q.extra).is_absolute())
            throw std::runtime_error("Enter an absolute destination folder.");
        git_worktree_add_options opts = GIT_WORKTREE_ADD_OPTIONS_INIT;
        Ref existing;
        if (git_branch_lookup(existing.out(), r, q.value.c_str(), GIT_BRANCH_LOCAL) == 0)
            opts.ref = existing;
        check(git_worktree_add(wt.out(), r, q.value.c_str(), q.extra.c_str(), &opts));
        return;
    }
    if (q.action == Action::WorktreeLock || q.action == Action::WorktreeUnlock ||
        q.action == Action::WorktreeRemove) {
        check(git_worktree_lookup(wt.out(), r, q.value.c_str()));
        if (q.action == Action::WorktreeLock) {
            check(git_worktree_lock(wt, q.extra.c_str()));
            return;
        }
        if (q.action == Action::WorktreeUnlock) {
            check(git_worktree_unlock(wt));
            return;
        }
        auto linked = open(git_worktree_path(wt));
        git_status_options status = GIT_STATUS_OPTIONS_INIT;
        status.flags = GIT_STATUS_OPT_INCLUDE_UNTRACKED | GIT_STATUS_OPT_INCLUDE_IGNORED;
        Handle<git_status_list, git_status_list_free> files;
        check(git_status_list_new(files.out(), linked, &status));
        if (git_status_list_entrycount(files))
            throw std::runtime_error(
                "Save or move local, untracked and ignored files before removing this worktree.");
        git_worktree_prune_options opts = GIT_WORKTREE_PRUNE_OPTIONS_INIT;
        opts.flags = GIT_WORKTREE_PRUNE_VALID | GIT_WORKTREE_PRUNE_WORKING_TREE;
        if (git_worktree_is_prunable(wt, &opts) != 1)
            throw std::runtime_error("The worktree is locked or unavailable.");
        check(git_worktree_prune(wt, &opts));
        return;
    }
    Handle<git_submodule, git_submodule_free> sub;
    if (q.action == Action::SubmoduleAdd) {
        auto path = utf8path(q.value);
        if (path.empty() || path.is_absolute() || path.lexically_normal() != path || *path.begin() == "..")
            throw std::runtime_error("Enter a relative path inside the current repository.");
        check(git_submodule_add_setup(sub.out(), r, q.extra.c_str(), q.value.c_str(), 1));
    } else
        check(git_submodule_lookup(sub.out(), r, q.value.c_str()));
    if (q.action == Action::SubmoduleSync) {
        check(git_submodule_sync(sub));
        return;
    }
    Login login{q, false, str(git_submodule_url(sub)), {}};
    git_submodule_update_options opts = GIT_SUBMODULE_UPDATE_OPTIONS_INIT;
    opts.fetch_opts.callbacks = callbacks(login);
    if (q.action == Action::SubmoduleAdd) {
        Repo cloned;
        check(git_submodule_clone(cloned.out(), sub, &opts));
        check(git_submodule_add_finalize(sub));
    } else
        check(git_submodule_update(sub, 1, &opts));
}
} // namespace tpl::platform::git
