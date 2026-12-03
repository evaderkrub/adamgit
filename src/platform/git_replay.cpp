#include "platform/git_internal.h"
#include "app_info.h"
#include <algorithm>
#include <set>
#include <sstream>
namespace tpl::platform::git {
namespace {
std::vector<std::string> series(git_repository *r, const std::string &base) {
    auto c = revision(r, "HEAD"), stop = revision(r, base);
    std::vector<std::string> ids;
    while (!git_oid_equal(git_commit_id(c), git_commit_id(stop))) {
        if (git_commit_parentcount(c) != 1)
            throw std::runtime_error("Choose a first-parent ancestor with a linear sequence of commits above it.");
        ids.push_back(oid(git_commit_id(c)));
        git_oid parent = *git_commit_parent_id(c, 0);
        check(git_commit_lookup(c.out(), r, &parent));
    }
    std::reverse(ids.begin(), ids.end());
    return ids;
}
} // namespace
void replay(git_repository *r, const app::Request &q, const Signing &signing) {
    auto src = series(r, q.value);
    std::set<std::string> available(src.begin(), src.end());
    if (src.empty())
        throw std::runtime_error("There are no commits above this base.");
    git_status_options opts = GIT_STATUS_OPTIONS_INIT;
    opts.flags = 0;
    Handle<git_status_list, git_status_list_free> status;
    check(git_status_list_new(status.out(), r, &opts));
    if (git_status_list_entrycount(status))
        throw std::runtime_error("Commit or stash tracked changes before rewriting history.");
    auto old = revision(r, "HEAD"), base = revision(r, q.value);
    git_oid tip = *git_commit_id(base);
    auto sig = signature(r);
    std::istringstream lines(q.extra);
    std::string line;
    while (std::getline(lines, line)) {
        std::istringstream fields(line);
        std::string action, spec;
        if (!(fields >> action) || action.starts_with("#"))
            continue;
        if (!(fields >> spec))
            throw std::runtime_error("Each replay instruction needs a commit SHA.");
        auto source = revision(r, spec);
        auto id = oid(git_commit_id(source));
        if (!available.erase(id))
            throw std::runtime_error("The plan contains a duplicate or out-of-range commit.");
        if (action == "drop")
            continue;
        const bool squash = action == "squash" || action == "fixup";
        if (!squash && action != "pick" && action != "reword")
            throw std::runtime_error("Unknown replay instruction: " + action);
        if (squash && git_oid_equal(&tip, git_commit_id(base)))
            throw std::runtime_error("Squash and fixup need a preceding replayed commit.");
        auto prior = revision(r, oid(&tip));
        Index idx;
        check(git_cherrypick_commit(idx.out(), r, source, prior, 0, nullptr));
        if (git_index_has_conflicts(idx))
            throw std::runtime_error("This plan conflicts at " + id.substr(0, 8) +
                                     ". The branch still points to its original commit.");
        git_oid tree_id{};
        check(git_index_write_tree_to(&tree_id, idx, r));
        Tree tree;
        check(git_tree_lookup(tree.out(), r, &tree_id));
        auto parent = revision(r, squash ? oid(git_commit_parent_id(prior, 0)) : oid(&tip));
        const git_commit *parents[] = {parent};
        std::string msg = str(git_commit_message(source));
        if (squash)
            msg = str(git_commit_message(prior)) + (action == "squash" ? "\n\n" + msg : "");
        if (action == "reword") {
            std::getline(fields >> std::ws, msg);
            if (msg.empty())
                throw std::runtime_error("Add a new subject after the SHA for reword.");
        }
        signing.create(tip, squash ? git_commit_author(prior) : git_commit_author(source), sig, msg.c_str(), tree,
                       1, parents);
    }
    if (!available.empty())
        throw std::runtime_error("Include every commit in the plan. Use drop to omit one.");
    Ref head;
    check(git_repository_head(head.out(), r));
    if (!git_reference_is_branch(head))
        throw std::runtime_error("Check out a local branch before replaying history.");
    Handle<git_transaction, git_transaction_free> tx;
    check(git_transaction_new(tx.out(), r));
    std::string branch = git_reference_name(head);
    check(git_transaction_lock_ref(tx, "HEAD"));
    check(git_transaction_lock_ref(tx, branch.c_str()));
    Ref current;
    check(git_repository_head(current.out(), r));
    if (str(git_reference_name(current)) != branch ||
        !git_oid_equal(git_reference_target(current), git_commit_id(old)))
        throw std::runtime_error("HEAD changed while preparing this plan.");
    check(git_transaction_set_target(tx, branch.c_str(), &tip, sig, APP_DISPLAY_NAME " interactive rebase"));
    auto target = revision(r, oid(&tip));
    git_checkout_options checkout = GIT_CHECKOUT_OPTIONS_INIT;
    checkout.checkout_strategy = GIT_CHECKOUT_SAFE;
    check(git_checkout_tree(r, reinterpret_cast<git_object *>(static_cast<git_commit *>(target)), &checkout));
    check(git_transaction_commit(tx));
}
} // namespace tpl::platform::git
namespace tpl::platform {
bool rebase_plan(const std::string &root, const std::string &base, std::string &plan, std::string &error) {
    try {
        git::Runtime runtime;
        auto r = git::open(root);
        std::string result;
        for (const auto &id : git::series(r, base)) {
            auto c = git::revision(r, id);
            result += "pick " + id + " " + git::str(git_commit_summary(c)) + "\n";
        }
        plan = std::move(result);
        return true;
    } catch (const std::exception &e) {
        error = e.what();
        return false;
    }
}
} // namespace tpl::platform
