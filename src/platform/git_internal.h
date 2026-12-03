#pragma once
#include "platform/repository.h"
#include <git2.h>
#include <filesystem>
#include <stdexcept>
#include <utility>

namespace tpl::platform::git {
template <class T, void (*Free)(T *)> class Handle {
    T *ptr = nullptr;

  public:
    Handle() = default;
    ~Handle() { Free(ptr); }
    Handle(const Handle &) = delete;
    Handle &operator=(const Handle &) = delete;
    Handle(Handle &&other) noexcept : ptr(std::exchange(other.ptr, nullptr)) {}
    Handle &operator=(Handle &&other) noexcept {
        if (this != &other) {
            Free(ptr);
            ptr = std::exchange(other.ptr, nullptr);
        }
        return *this;
    }
    T **out() {
        Free(std::exchange(ptr, nullptr));
        return &ptr;
    }
    operator T *() const { return ptr; }
};
using Repo = Handle<git_repository, git_repository_free>;
using Index = Handle<git_index, git_index_free>;
using Ref = Handle<git_reference, git_reference_free>;
using Obj = Handle<git_object, git_object_free>;
using Commit = Handle<git_commit, git_commit_free>;
using Tree = Handle<git_tree, git_tree_free>;
using Diff = Handle<git_diff, git_diff_free>;
using Sig = Handle<git_signature, git_signature_free>;
using Remote = Handle<git_remote, git_remote_free>;
using Annotated = Handle<git_annotated_commit, git_annotated_commit_free>;
using Rebase = Handle<git_rebase, git_rebase_free>;
struct Runtime {
    Runtime() { git_libgit2_init(); }
    ~Runtime() { git_libgit2_shutdown(); }
};
inline std::string str(const char *value) { return value ? value : ""; }
inline void check(int code) {
    if (code < 0) {
        auto *e = git_error_last();
        throw std::runtime_error(e && e->message ? e->message : "Git operation failed.");
    }
}
inline std::filesystem::path utf8path(const std::string &text) {
    return std::filesystem::path(std::u8string(text.begin(), text.end()));
}
inline Repo open(const std::string &path) {
    Repo r;
    check(git_repository_open(r.out(), path.c_str()));
    return r;
}
inline std::string oid(const git_oid *id) {
    if (!id)
        return {};
    char text[GIT_OID_HEXSZ + 1]{};
    git_oid_tostr(text, sizeof(text), id);
    return text;
}
inline Commit revision(git_repository *r, const std::string &spec) {
    Obj obj;
    check(git_revparse_single(obj.out(), r, (spec + "^{commit}").c_str()));
    Commit c;
    check(git_commit_lookup(c.out(), r, git_object_id(obj)));
    return c;
}
inline Tree tree(git_repository *r, const std::string &spec) {
    Tree t;
    if (spec.empty() || (spec == "HEAD" && git_repository_head_unborn(r) == 1))
        return t;
    auto c = revision(r, spec);
    check(git_commit_tree(t.out(), c));
    return t;
}
inline Index index(git_repository *r) {
    Index i;
    check(git_repository_index(i.out(), r));
    return i;
}
inline Sig signature(git_repository *r) {
    Sig s;
    if (git_signature_default(s.out(), r) < 0)
        throw std::runtime_error("Set your commit name and email under Repository > Identity.");
    return s;
}
struct Strings {
    git_strarray value{};
    ~Strings() { git_strarray_dispose(&value); }
};
struct Buffer {
    git_buf value{};
    ~Buffer() { git_buf_dispose(&value); }
};
void snapshot(git_repository *repo, const app::Request &request, app::Snapshot &result);
struct Signing {
    git_repository *r;
    const app::Request &request;
    bool required = false;
    Signing(git_repository *, const app::Request &);
    void create(git_oid &, const git_signature *, const git_signature *, const char *, const git_tree *, size_t,
                const git_commit **) const;
};
void replay(git_repository *repo, const app::Request &request, const Signing &signing);
void mutate(git_repository *repo, const app::Request &request);
void clone(const app::Request &request, Repo &result);
} // namespace tpl::platform::git
