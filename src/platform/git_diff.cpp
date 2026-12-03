#include "platform/git_internal.h"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace tpl::platform {
namespace {
using namespace git;
Diff differences(git_repository *r, const app::Tab &tab, bool reverse = false) {
    git_diff_options opts = GIT_DIFF_OPTIONS_INIT;
    opts.flags = GIT_DIFF_INCLUDE_UNTRACKED | GIT_DIFF_RECURSE_UNTRACKED_DIRS | GIT_DIFF_SHOW_UNTRACKED_CONTENT |
                 GIT_DIFF_DISABLE_PATHSPEC_MATCH;
    if (reverse)
        opts.flags |= GIT_DIFF_REVERSE;
    char *file = const_cast<char *>(tab.path.c_str());
    if (!tab.path.empty())
        opts.pathspec = {&file, 1};
    Diff d;
    if (!tab.selected.empty()) {
        std::string base = tab.compare;
        auto c = revision(r, tab.selected);
        if (base.empty() && git_commit_parentcount(c))
            base = oid(git_commit_parent_id(c, 0));
        auto a = tree(r, base), b = tree(r, tab.selected);
        check(git_diff_tree_to_tree(d.out(), r, a, b, &opts));
    } else if (tab.staged) {
        auto base = tree(r, "HEAD");
        check(git_diff_tree_to_index(d.out(), r, base, nullptr, &opts));
    } else
        check(git_diff_index_to_workdir(d.out(), r, nullptr, &opts));
    return d;
}
using GitPatch = Handle<git_patch, git_patch_free>;
std::string bytes(git_diff *d) {
    Buffer b;
    check(git_diff_to_buf(&b.value, d, GIT_DIFF_FORMAT_PATCH));
    return b.value.ptr ? std::string(b.value.ptr, b.value.size) : std::string{};
}
std::vector<std::string> lines(std::string_view text) {
    std::vector<std::string> v;
    while (!text.empty()) {
        size_t n = text.find('\n');
        n = n == text.npos ? text.size() : n + 1;
        v.emplace_back(text.substr(0, n));
        text.remove_prefix(n);
    }
    return v;
}
} // namespace
bool diff(const app::Tab &tab, app::Patch &result, std::string &error) {
    try {
        git::Runtime runtime;
        auto r = git::open(tab.repo.root);
        app::Patch p;
        if (!tab.selected.empty()) {
            auto c = git::revision(r, tab.selected);
            p.title = git::str(git_commit_summary(c));
            p.message = git::str(git_commit_message(c));
        } else
            p.title = tab.path.empty() ? "Working tree" : tab.path;
        auto d = differences(r, tab);
        for (size_t i = 0; i < git_diff_num_deltas(d); ++i)
            p.files.push_back(git::str(git_diff_get_delta(d, i)->new_file.path));
        p.text = bytes(d);
        for (size_t file = 0; file < git_diff_num_deltas(d); ++file) {
            GitPatch patch;
            git::check(git_patch_from_diff(patch.out(), d, file));
            auto *delta = git_diff_get_delta(d, file);
            p.rows.push_back({git::str(delta->new_file.path), -1, -1, 'F'});
            if (delta->flags & GIT_DIFF_FLAG_BINARY)
                p.rows.push_back({"Binary content", -1, -1, 'B'});
            for (size_t h = 0; h < git_patch_num_hunks(patch); ++h) {
                const git_diff_hunk *header;
                size_t n = 0;
                git::check(git_patch_get_hunk(&header, &n, patch, h));
                std::string heading(header->header, header->header_len);
                if (heading.ends_with('\n'))
                    heading.pop_back();
                p.rows.push_back({std::move(heading), static_cast<int>(h), -1, '@'});
                for (size_t i = 0; i < n; ++i) {
                    const git_diff_line *l = nullptr;
                    git::check(git_patch_get_line_in_hunk(&l, patch, h, i));
                    std::string text(l->content, l->content_len);
                    while (!text.empty() && (text.back() == '\n' || text.back() == '\r'))
                        text.pop_back();
                    p.rows.push_back({std::move(text), static_cast<int>(h), static_cast<int>(i), l->origin});
                }
            }
        }
        result = std::move(p);
        error.clear();
        return true;
    } catch (const std::exception &e) {
        error = e.what();
        return false;
    }
}
bool apply_selection(const app::Tab &tab, int hunk, int line, std::string &error) {
    try {
        git::Runtime runtime;
        auto r = git::open(tab.repo.root);
        if (tab.path.empty() || !tab.selected.empty() || hunk < 0)
            throw std::runtime_error("Select a working-tree patch.");
        auto d = differences(r, tab);
        if (bytes(d) != tab.patch.text)
            throw std::runtime_error("The file changed. Refresh the diff and select the change again.");
        if (git_diff_num_deltas(d) != 1)
            throw std::runtime_error("Select a single file.");
        GitPatch p;
        git::check(git_patch_from_diff(p.out(), d, 0));
        const git_diff_hunk *info = nullptr;
        size_t count = 0;
        git::check(git_patch_get_hunk(&info, &count, p, static_cast<size_t>(hunk)));
        auto idx = git::index(r);
        auto entry = git_index_get_bypath(idx, tab.path.c_str(), 0);
        if (git_index_has_conflicts(idx) && !entry)
            throw std::runtime_error("Resolve the conflict before partial staging.");
        std::vector<std::string> original;
        if (entry) {
            git::Handle<git_blob, git_blob_free> blob;
            git::check(git_blob_lookup(blob.out(), r, &entry->id));
            auto data = static_cast<const char *>(git_blob_rawcontent(blob));
            if (data)
                original = lines({data, static_cast<size_t>(git_blob_rawsize(blob))});
        }
        // Rebuild the index side of the hunk; untouched bytes (including final newline) stay intact.
        const int start = tab.staged ? info->new_start : info->old_start;
        const int length = tab.staged ? info->new_lines : info->old_lines;
        size_t cursor = static_cast<size_t>(std::max(0, start - (length != 0)));
        if (cursor > original.size())
            throw std::runtime_error("Index content changed.");
        std::string output;
        for (size_t i = 0; i < cursor; ++i)
            output += original[i];
        bool changed = false;
        for (size_t i = 0; i < count; ++i) {
            const git_diff_line *l = nullptr;
            git::check(git_patch_get_line_in_hunk(&l, p, hunk, i));
            char kind = l->origin;
            if (kind != ' ' && kind != '+' && kind != '-')
                continue;
            if (tab.staged && kind != ' ')
                kind = kind == '+' ? '-' : '+';
            bool apply = line < 0 || static_cast<size_t>(line) == i;
            if (kind != ' ' && apply)
                changed = true;
            if (kind == '+') {
                if (apply)
                    output.append(l->content, l->content_len);
            } else {
                if (cursor >= original.size() || original[cursor] != std::string_view(l->content, l->content_len))
                    throw std::runtime_error("Index content changed. Refresh the file.");
                if (kind == ' ' || !apply)
                    output += original[cursor];
                ++cursor;
            }
        }
        if (!changed)
            throw std::runtime_error("Select an added or removed line.");
        for (; cursor < original.size(); ++cursor)
            output += original[cursor];
        auto delta = git_patch_get_delta(p);
        if (output.empty() && (tab.staged ? delta->old_file.mode : delta->new_file.mode) == 0) {
            git::check(git_index_remove_bypath(idx, tab.path.c_str()));
        } else {
            git_index_entry next{};
            if (entry)
                next = *entry;
            next.path = tab.path.c_str();
            if (!next.mode)
                next.mode = tab.staged ? delta->old_file.mode : delta->new_file.mode;
            git::check(git_index_add_from_buffer(idx, &next, output.data(), output.size()));
        }
        git::check(git_index_write(idx));
        error.clear();
        return true;
    } catch (const std::exception &e) {
        error = e.what();
        return false;
    }
}
bool blame(const app::Tab &tab, std::string &result, std::string &error) {
    try {
        git::Runtime runtime;
        auto r = git::open(tab.repo.root);
        auto c = git::revision(r, tab.selected.empty() ? "HEAD" : tab.selected);
        auto t = git::tree(r, git::oid(git_commit_id(c)));
        git::Handle<git_tree_entry, git_tree_entry_free> entry;
        git::check(git_tree_entry_bypath(entry.out(), t, tab.path.c_str()));
        git::Handle<git_blob, git_blob_free> blob;
        git::check(git_blob_lookup(blob.out(), r, git_tree_entry_id(entry)));
        if (git_blob_is_binary(blob))
            throw std::runtime_error("Blame is available for text files.");
        git_blame_options opts = GIT_BLAME_OPTIONS_INIT;
        opts.newest_commit = *git_commit_id(c);
        git::Handle<git_blame, git_blame_free> b;
        git::check(git_blame_file(b.out(), r, tab.path.c_str(), &opts));
        std::string out;
        size_t line = 0;
        auto data = static_cast<const char *>(git_blob_rawcontent(blob));
        if (data)
            for (const auto &l : lines({data, static_cast<size_t>(git_blob_rawsize(blob))})) {
                auto *h = git_blame_get_hunk_byline(b, ++line);
                if (h)
                    out += git::oid(&h->final_commit_id).substr(0, 8) + "  " +
                           git::str(h->final_signature ? h->final_signature->name : nullptr) + "  ";
                out += std::to_string(line) + "  " + l;
            }
        result = std::move(out);
        error.clear();
        return true;
    } catch (const std::exception &e) {
        error = e.what();
        return false;
    }
}
} // namespace tpl::platform
