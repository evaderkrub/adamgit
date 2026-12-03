#include "ui/code_text.h"
#include "ui/theme.h"
#include <cctype>
#include <string>
namespace tpl::ui {
void draw_code_line(ImVec2 pos, std::string_view line, ImU32 normal) {
    static constexpr std::string_view words =
        "|auto|bool|break|case|catch|char|class|const|constexpr|continue|def|default|double|else|enum|export|"
        "false|float|fn|for|from|func|function|if|import|int|interface|let|long|namespace|new|null|nullptr|"
        "override|private|public|return|static|std|string|struct|switch|template|this|throw|true|try|typedef|"
        "using|var|virtual|void|while|";
    auto draw = ImGui::GetWindowDrawList();
    for (size_t i = 0; i < line.size();) {
        size_t start = i++;
        unsigned char c = static_cast<unsigned char>(line[start]);
        auto color = normal;
        if (c == '/' && i < line.size() && line[i] == '/') {
            i = line.size();
            color = palette().textFaint;
        } else if (c == '"' || c == '\'' || c == '`') {
            while (i < line.size()) {
                char ch = line[i++];
                if (ch == '\\' && i < line.size())
                    ++i;
                else if (ch == c)
                    break;
            }
            color = palette().success;
        } else if (std::isalpha(c) || c == '_') {
            while (i < line.size() && (std::isalnum(static_cast<unsigned char>(line[i])) || line[i] == '_'))
                ++i;
            if (words.find("|" + std::string(line.substr(start, i - start)) + "|") != words.npos)
                color = palette().link;
        } else if (std::isdigit(c)) {
            while (i < line.size() && (std::isalnum(static_cast<unsigned char>(line[i])) || line[i] == '.'))
                ++i;
            color = palette().warning;
        }
        const char *begin = line.data() + start;
        const char *end = line.data() + i;
        draw->AddText(pos, color, begin, end);
        pos.x += ImGui::CalcTextSize(begin, end).x;
    }
}
} // namespace tpl::ui
