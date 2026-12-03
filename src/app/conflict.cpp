#include "app/conflict.h"
#include <string_view>
namespace tpl::app {
std::vector<Conflict> conflicts(const std::string &content) {
    std::vector<Conflict> out;
    Conflict part{};
    enum { Text, Ours, Base, Theirs } state = Text;
    size_t width = 0;
    for (size_t pos = 0; pos < content.size();) {
        auto end = content.find('\n', pos);
        end = end == content.npos ? content.size() : end + 1;
        std::string_view line(content.data() + pos, end - pos);
        char ch = line.front();
        auto count = line.find_first_not_of(ch);
        if (count == line.npos)
            count = line.size();
        const bool marker = count >= 7 && (count == line.size() || line[count] == ' ' || line[count] == '\r' ||
                                           line[count] == '\n');
        if (marker && state == Text && ch == '<') {
            part = {};
            part.start = pos;
            state = Ours;
            width = count;
        } else if (marker && count == width && state == Ours && ch == '|')
            state = Base;
        else if (marker && count == width && (state == Ours || state == Base) && ch == '=')
            state = Theirs;
        else if (marker && count == width && state == Theirs && ch == '>') {
            part.end = end;
            out.push_back(std::move(part));
            state = Text;
        } else if (state == Ours)
            part.ours += line;
        else if (state == Base)
            part.base += line;
        else if (state == Theirs)
            part.theirs += line;
        pos = end;
    }
    return out;
}
} // namespace tpl::app
