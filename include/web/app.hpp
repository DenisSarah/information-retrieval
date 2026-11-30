#pragma once

#include "search/index.hpp"

#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace web {
struct Match {
    search::DocId id;
    std::optional<double> score;
    std::string external_id;
};

struct Matches {
    uint64_t total = 0;
    std::vector<Match> hits;
};

using Find = std::function<Matches(const search::Index&, const std::string&, std::size_t, double)>;
int run(int argc, char** argv, bool ranked, const Find& find);
}
