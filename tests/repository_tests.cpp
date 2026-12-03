#include "platform/repository.h"
#include "app/conflict.h"
#include "platform/hosting.h"
#include <algorithm>
#include <chrono>
#include <git2.h>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace fs = std::filesystem;
using namespace tpl;
using app::Action;
namespace {
void require(bool result, const std::string &what) {
    if (!result)
        throw std::runtime_error(what);
}
struct Temp {
    fs::path root =
        fs::temp_directory_path() /
        ("adamgit-check-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    Temp() { fs::create_directories(root); }
    ~Temp() {
        std::error_code ec;
        fs::remove_all(root, ec);
    }
};
struct Driver {
    app::Tab tab;
    std::string error;
    void run(Action a, std::string value = {}, std::string extra = {}) {
        app::Request q;
        q.root = tab.repo.root;
        q.action = a;
        q.value = value;
        q.extra = extra;
        bool ok = platform::execute(q, tab.repo, error);
        require(ok, "Action " + std::to_string(static_cast<int>(a)) + " " + value + ": " + error);
    }
    void diff(bool staged, const std::string &path) {
        tab.selected.clear();
        tab.path = path;
        tab.staged = staged;
        bool ok = platform::diff(tab, tab.patch, error);
        require(ok, error);
    }
    void add(const std::string &file, const std::string &data) {
        std::ofstream out(fs::path(tab.repo.root) / file, std::ios::binary);
        out << data;
        out.close();
        require(static_cast<bool>(out), "write fixture");
    }
};
void conflict_flow() {
    Temp temp;
    Driver d;
    d.tab.repo.root = (temp.root / "conflict").string();
    d.run(Action::Init);
    d.run(Action::Identity, "Merge Test", "merge@example.test");
    d.add("story.txt", "start\n");
    d.run(Action::StageAll);
    d.run(Action::Commit, "Base");
    d.run(Action::Branch, "alternate");
    d.run(Action::Checkout, "alternate");
    d.add("story.txt", "theirs\n");
    d.run(Action::StageAll);
    d.run(Action::Commit, "Alternate");
    d.run(Action::Checkout, "main");
    d.add("story.txt", "ours\n");
    d.run(Action::StageAll);
    d.run(Action::Commit, "Main");
    d.run(Action::Merge, "alternate");
    require(d.tab.repo.operation == "Merge" && std::any_of(d.tab.repo.changes.begin(), d.tab.repo.changes.end(),
                                                           [](auto &c) { return c.status == 'U'; }),
            "conflict state");
    std::ifstream in(fs::path(d.tab.repo.root) / "story.txt", std::ios::binary);
    std::string working((std::istreambuf_iterator<char>(in)), {});
    in.close();
    auto chunks = app::conflicts(working);
    require(chunks.size() == 1 && chunks[0].ours.find("ours") != std::string::npos, "conflict segments");
    working.replace(chunks[0].start, chunks[0].end - chunks[0].start, chunks[0].ours + chunks[0].theirs);
    d.add("story.txt", working);
    d.run(Action::Stage, "story.txt");
    d.run(Action::Continue, "Resolved merge");
    require(d.tab.repo.operation.empty() && d.tab.repo.changes.empty(), "merge completed after resolution");
}
void repository() {
    Temp temp;
    Driver d;
    d.tab.repo.root = (temp.root / "project with spaces").string();
    d.run(Action::Init);
    require(d.tab.repo.branch == "main", "unborn branch");
    d.run(Action::Identity, "Native Tester", "tester@example.test");
    d.add("sample.txt", "one\ntwo\nthree\n");
    d.run(Action::Stage, "sample.txt");
    d.run(Action::Unstage, "sample.txt");
    require(d.tab.repo.changes.size() == 1 && !d.tab.repo.changes.front().staged, "unstage on unborn branch");
    d.run(Action::StageAll);
    d.run(Action::Commit, "First commit\n\nBody");
    auto first = d.tab.repo.head;
    d.add("sample.txt", "one\nTWO\nthree\nfour\n");
    d.diff(false, "sample.txt");
    auto line = d.tab.patch.rows.back();
    require(line.kind == '+', "locate added line");
    bool ok = platform::apply_selection(d.tab, line.hunk, line.line, d.error);
    require(ok, "partial stage " + d.error);
    d.diff(true, "sample.txt");
    require(d.tab.patch.text.find("+four") != std::string::npos &&
                d.tab.patch.text.find("+TWO") == std::string::npos,
            "selected line only");
    ok = platform::apply_selection(d.tab, 0, -1, d.error);
    require(ok, "unstage hunk " + d.error);
    d.diff(true, "sample.txt");
    require(d.tab.patch.text.empty(), "index restored");
    d.run(Action::Stash, "draft");
    require(d.tab.repo.stashes.size() == 1 && d.tab.repo.changes.empty(), "stash");
    d.run(Action::PopStash, d.tab.repo.stashes.front().id);
    require(d.tab.repo.stashes.empty() && !d.tab.repo.changes.empty(), "pop stash");
    d.run(Action::Branch, "topic");
    d.run(Action::Checkout, "topic");
    d.run(Action::StageAll);
    d.run(Action::Commit, "Topic");
    auto topic = d.tab.repo.head;
    d.run(Action::Tag, "v1");
    require(!d.tab.repo.tags.empty(), "annotated tag");
    d.run(Action::Checkout, "main");
    d.add("main.txt", "main\n");
    d.run(Action::StageAll);
    d.run(Action::Commit, "Main");
    d.run(Action::Merge, "topic");
    require(d.tab.repo.history.front().parents.size() == 2, "real merge commit");
    d.tab.selected = topic;
    d.tab.compare = first;
    d.tab.path = "sample.txt";
    ok = platform::diff(d.tab, d.tab.patch, d.error);
    require(ok && d.tab.patch.text.find("+TWO") != std::string::npos, "comparison");
    std::string blame;
    ok = platform::blame(d.tab, blame, d.error);
    require(ok && blame.find("Native Tester") != std::string::npos, "blame");
    Driver copy;
    copy.tab.repo.root = (temp.root / "copy").string();
    copy.run(Action::Clone, d.tab.repo.root);
    require(copy.tab.repo.head == d.tab.repo.head, "local clone");
    copy.run(Action::Identity, "Second Tester", "second@example.test");
    copy.run(Action::Branch, "delivery");
    copy.run(Action::Checkout, "delivery");
    copy.add("delivered.txt", "payload\n");
    copy.run(Action::StageAll);
    copy.run(Action::Commit, "Delivery");
    git_libgit2_init();
    git_repository *bare = nullptr;
    auto dest = (temp.root / "server.git").string();
    int rc = git_repository_init(&bare, dest.c_str(), 1);
    git_repository_free(bare);
    git_libgit2_shutdown();
    require(rc == 0, "bare test remote");
    copy.run(Action::AddRemote, "publish", dest);
    copy.run(Action::Push, "publish");
    copy.run(Action::Fetch, "publish");
    d.run(Action::AddRemote, "publish", dest);
    d.run(Action::Fetch, "publish");
    d.run(Action::Checkout, "publish/delivery");
    require(d.tab.repo.head == copy.tab.repo.head, "remote push");
    copy.run(Action::SetUpstream, "publish/delivery");
    d.run(Action::Branch, "deliver-next");
    d.run(Action::Checkout, "deliver-next");
    d.add("incoming.txt", "from remote");
    d.run(Action::StageAll);
    d.run(Action::Commit, "Incoming file");
    d.run(Action::RenameBranch, "deliver-next", "delivery");
    d.run(Action::Push, "publish");
    copy.add("draft.txt", "keep draft");
    copy.run(Action::Pull, "publish");
    require(fs::exists(fs::path(copy.tab.repo.root) / "incoming.txt") &&
                fs::exists(fs::path(copy.tab.repo.root) / "draft.txt"),
            "auto-stash pull");
    require(copy.tab.repo.stashes.empty(), "successful pull restored stash");
    d.run(Action::Checkout, "main");
    d.run(Action::Revert, topic);
    require(d.tab.repo.operation.empty(), "revert completed");
    d.run(Action::ResetSoft, first);
    require(d.tab.repo.head == first && !d.tab.repo.changes.empty(), "soft reset");
    d.run(Action::ResetHard, first);
    require(d.tab.repo.changes.empty(), "hard reset");
    d.run(Action::CherryPick, topic);
    require(std::any_of(d.tab.repo.history.begin(), d.tab.repo.history.end(),
                        [&](auto &c) { return c.id == d.tab.repo.head && c.subject == "Topic"; }),
            "cherry-pick");
    d.run(Action::Amend, "Amended subject");
    require(std::any_of(d.tab.repo.history.begin(), d.tab.repo.history.end(),
                        [&](auto &c) { return c.id == d.tab.repo.head && c.subject == "Amended subject"; }),
            "amend");
    std::string plan;
    ok = platform::rebase_plan(d.tab.repo.root, first, plan, d.error);
    require(ok && plan.starts_with("pick "), "rebase plan");
    plan = "reword " + d.tab.repo.head + " Replayed subject";
    d.run(Action::InteractiveRebase, first, plan);
    require(std::any_of(d.tab.repo.history.begin(), d.tab.repo.history.end(),
                        [&](auto &c) { return c.id == d.tab.repo.head && c.subject == "Replayed subject"; }),
            "reword replay");
    auto linked = (temp.root / "linked checkout").string();
    d.run(Action::WorktreeAdd, "linked-topic", linked);
    require(!d.tab.repo.worktrees.empty() && fs::exists(fs::path(linked) / "sample.txt"), "linked checkout");
    d.run(Action::WorktreeLock, "linked-topic", "test");
    d.run(Action::WorktreeUnlock, "linked-topic");
    d.run(Action::WorktreeRemove, "linked-topic");
    require(!fs::exists(linked), "clean worktree removal");
    Driver module;
    module.tab.repo.root = (temp.root / "module-source").string();
    module.run(Action::Init);
    module.run(Action::Identity, "Module Author", "module@example.test");
    module.add("lib.txt", "library\n");
    module.run(Action::StageAll);
    module.run(Action::Commit, "Submodule content");
    d.run(Action::SubmoduleAdd, "deps/library", module.tab.repo.root);
    require(d.tab.repo.submodules.size() == 1 && fs::exists(fs::path(d.tab.repo.root) / "deps/library/lib.txt"),
            "add submodule");
    d.run(Action::Commit, "Add library");
    d.run(Action::SubmoduleSync, "deps/library");
    d.run(Action::SubmoduleUpdate, "deps/library");
    d.add("scratch.txt", "temporary");
    d.run(Action::IgnoreFile, "scratch.txt");
    require(fs::exists(fs::path(d.tab.repo.root) / ".gitignore"), "ignore rule written");
    d.run(Action::StageAll);
    d.run(Action::Commit, "Ignore scratch");
    d.add("wip.txt", "temporary");
    d.run(Action::DiscardFile, "wip.txt");
    require(!fs::exists(fs::path(d.tab.repo.root) / "wip.txt"), "discard selected untracked file");
    fs::remove(fs::path(d.tab.repo.root) / "sample.txt");
    d.run(Action::StageAll);
    require(d.tab.repo.changes.size() == 1 && d.tab.repo.changes.front().status == 'D' &&
                d.tab.repo.changes.front().staged,
            "stage deleted file");
}
} // namespace
int main(int argc, char **argv) {
    try {
        std::vector<app::HostAccount> accounts{
            {"https://example.test", "tester", "fixture-token", "refresh", "id", 147}};
        std::string vault, error;
        bool saved = platform::account_vault(true, "fixture password", accounts, vault, error);
        require(saved && vault.find("fixture-token") == vault.npos, "encrypted account vault");
        accounts.clear();
        require(!platform::account_vault(false, "wrong", accounts, vault, error) && accounts.empty(),
                "reject wrong vault key");
        bool unlocked = platform::account_vault(false, "fixture password", accounts, vault, error);
        require(unlocked && accounts.size() == 1 && accounts[0].token == "fixture-token",
                "account vault round trip");
        app::HostProject p;
        require(app::parse_remote("git@gitlab.com:group/sub/project.git", p) && p.gitlab &&
                    p.path == "group/sub/project",
                "GitLab group parsing");
        require(app::parse_remote("https://github.com/Rising-Edge-Systems/gitslop.git", p) && !p.gitlab,
                "GitHub parsing");
        require(!app::parse_remote("C:/local/project", p), "local path detection");
        if (argc == 4 && std::string(argv[1]) == "--sign") {
            Driver signed_repo;
            signed_repo.tab.repo.root = argv[2];
            signed_repo.run(Action::Init);
            signed_repo.run(Action::Identity, "Signing Test", "test@example.test");
            signed_repo.add("test.txt", "signed\n");
            signed_repo.run(Action::StageAll);
            app::Request request;
            request.action = Action::Commit;
            request.root = argv[2];
            request.signing_key = argv[3];
            request.value = "Signed commit";
            bool ok = platform::execute(request, signed_repo.tab.repo, signed_repo.error);
            require(ok, signed_repo.error);
        } else if (argc > 1) {
            app::Hosting h;
            h.project = p;
            h.request = app::HostAction::Issues;
            auto result = platform::host_request(h, {});
            require(result.error.empty(), result.error);
            std::cout << "GitHub issue API returned " << result.state.items.size() << " issues\n";
        } else {
            repository();
            conflict_flow();
        }
        std::cout << "Repository checks passed\n";
        return 0;
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
