#pragma once
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace l1 {
void build(const std::filesystem::path& input, const std::filesystem::path& output);
struct Query {
    std::string id, text;
};
struct Hit {
    uint32_t doc;
    double score;
    std::string external, title;
};
using Ranking = std::vector<Hit>;
struct QueryResult {
    uint64_t total = 0;
    std::vector<Ranking> rankings;
};
struct BM25 {
    double k1 = 1.8, b = 0.5;
};
inline constexpr double default_weight = 0.5;
std::vector<QueryResult> search_batch(const std::filesystem::path& dir,
                                      const std::vector<Query>& queries, size_t k,
                                      const std::vector<double>& weights,
                                      const std::vector<BM25>& models = {{}});
}
