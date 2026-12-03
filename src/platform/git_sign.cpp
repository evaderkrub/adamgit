#include "platform/git_internal.h"
#include <fstream>
#include <array>
namespace tpl::platform::git {
extern "C" bool gitslop_pgp_sign(const unsigned char *, size_t, const char *, const unsigned char *, size_t,
                                 unsigned char *, size_t);
Signing::Signing(git_repository *repo, const app::Request &q) : r(repo), request(q) {
    using app::Action;
    switch(q.action) {
    case Action::Commit: case Action::Amend: case Action::Merge: case Action::Rebase:
    case Action::InteractiveRebase: case Action::CherryPick: case Action::Revert:
    case Action::Continue: case Action::Pull: break;
    default: return;
    }
    Handle<git_config, git_config_free> cfg;
    check(git_repository_config_snapshot(cfg.out(), r));
    int value = 0;
    auto rc = git_config_get_bool(&value, cfg, "commit.gpgsign");
    if (rc != GIT_ENOTFOUND)
        check(rc);
    required = value != 0 || !q.signing_key.empty();
}
void Signing::create(git_oid &id, const git_signature *author, const git_signature *committer, const char *message,
                     const git_tree *tree, size_t count, const git_commit **parents) const {
    if (!required) {
        check(git_commit_create(&id, r, nullptr, author, committer, nullptr, message, tree, count, parents));
        return;
    }
    const auto file = utf8path(request.signing_key);
    if (!file.is_absolute())
        throw std::runtime_error("Select an exported OpenPGP secret key under Repository > Commit signing.");
    std::ifstream in(file, std::ios::binary | std::ios::ate);
    auto n = in.tellg();
    if (!in || n <= 0 || n > 16 * 1024 * 1024)
        throw std::runtime_error("Cannot read the selected OpenPGP key.");
    std::vector<unsigned char> key(static_cast<size_t>(n));
    in.seekg(0);
    if (!in.read(reinterpret_cast<char *>(key.data()), n))
        throw std::runtime_error("OpenPGP key read failed.");
    Buffer content;
    check(git_commit_create_buffer(&content.value, r, author, committer, nullptr, message, tree, count, parents));
    std::array<unsigned char, 65536> output{};
    bool ok = gitslop_pgp_sign(key.data(), key.size(), request.passphrase.c_str(),
                               reinterpret_cast<unsigned char *>(content.value.ptr), content.value.size,
                               output.data(), output.size());
    volatile unsigned char *wipe = key.data();
    for (size_t i = 0; i < key.size(); ++i)
        wipe[i] = 0;
    const char *text = reinterpret_cast<const char *>(output.data());
    if (!ok)
        throw std::runtime_error(text);
    check(git_commit_create_with_signature(&id, r, content.value.ptr, text, nullptr));
}
} // namespace tpl::platform::git
