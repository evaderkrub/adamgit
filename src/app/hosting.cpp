#include "app/hosting.h"
#include <algorithm>
#include <cctype>
namespace tpl::app {
bool parse_remote(std::string remote, HostProject &out) {
    std::string host, path;
    if (remote.starts_with("git@")) {
        auto end = remote.find(':', 4);
        if (end == remote.npos)
            return false;
        host = remote.substr(4, end - 4);
        path = remote.substr(end + 1);
    } else {
        size_t start = remote.starts_with("https://") ? 8 : remote.starts_with("ssh://") ? 6 : 0;
        if (!start)
            return false;
        auto end = remote.find('/', start);
        if (end == remote.npos)
            return false;
        host = remote.substr(start, end - start);
        path = remote.substr(end + 1);
        if (auto at = host.rfind('@'); at != host.npos)
            host.erase(0, at + 1);
    }
    if (path.ends_with('/'))
        path.pop_back();
    if (path.ends_with(".git"))
        path.resize(path.size() - 4);
    if (host.empty() || path.empty() || path.front() == '/' || path.find('/') == path.npos ||
        path.find("..") != path.npos || path.find_first_of("?#\\\r\n") != path.npos ||
        host.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.-:") != host.npos)
        return false;
    std::transform(host.begin(), host.end(), host.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    out = {host != "github.com", "https://" + host, std::move(path)};
    return true;
}
} // namespace tpl::app
