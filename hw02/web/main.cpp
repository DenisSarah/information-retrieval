#include "rank.hpp"
#include "web/app.hpp"

int main(int argc, char** argv) {
    const std::filesystem::path dir = argc > 4 ? argv[4] : "build/l1";
    return web::run(
        argc, argv, true,
        [dir](const search::Index&, const std::string& query, std::size_t limit, double weight) {
            auto batch = l1::search_batch(dir, {{"1", query}}, limit, {weight == 0 ? 0 : l1::default_weight});
            auto& result = batch.front();
            web::Matches matches;
            matches.total = result.total;
            for (auto& hit : result.rankings.front())
                matches.hits.push_back({hit.doc, hit.score, std::move(hit.external)});
            return matches;
        });
}
