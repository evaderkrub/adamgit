#include "app/repository.h"
#include <algorithm>
namespace tpl::app {
void assign_lanes(std::vector<Revision> &history) {
    std::vector<std::string> tips;
    for (auto &commit : history) {
        auto pos = std::find(tips.begin(), tips.end(), commit.id);
        commit.lane = static_cast<int>(pos - tips.begin());
        if (pos == tips.end())
            tips.push_back(commit.id);
        const auto before = tips;
        tips.erase(tips.begin() + commit.lane);
        int insert = commit.lane;
        for (const auto &parent : commit.parents) {
            if (std::find(tips.begin(), tips.end(), parent) == tips.end())
                tips.insert(tips.begin() + insert++, parent);
        }
        commit.edges.clear();
        for (int i = 0; i < static_cast<int>(before.size()); ++i) {
            auto edge = [&](const std::string &id) {
                commit.edges.emplace_back(
                    i, static_cast<int>(std::find(tips.begin(), tips.end(), id) - tips.begin()));
            };
            if (i == commit.lane)
                for (const auto &parent : commit.parents)
                    edge(parent);
            if (i != commit.lane)
                edge(before[i]);
        }
    }
}
} // namespace tpl::app
