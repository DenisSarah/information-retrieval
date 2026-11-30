#include "web/app.hpp"
#include "search/query.hpp"

int main(int argc, char** argv) {
    return web::run(
        argc, argv, false,
        [](const search::Index& index, const std::string& query, std::size_t limit, double) {
            auto cursor = search::make_query(index, query);
            web::Matches matches;
            while (cursor->doc() != search::end_doc) {
                if (matches.hits.size() < limit)
                    matches.hits.push_back({cursor->doc(), std::nullopt, {}});
                ++matches.total;
                cursor->next();
            }
            return matches;
        });
}
