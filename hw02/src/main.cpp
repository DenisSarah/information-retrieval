#include "rank.hpp"
#include "inspect.hpp"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <string_view>

namespace {
constexpr auto usage = "hw02 build HW1_INDEX NEW_DIR\n"
                       "hw02 stats DIR\n"
                       "hw02 positions DIR TERM DOC_ID\n"
                       "hw02 search DIR 'слова запроса' K [--bm25 k1 b] [weight]\n"
                       "hw02 run DIR topics.tsv K [--bm25 k1 b]... weight [weight ...]";

double parameter(const std::string& arg, const char* name, double maximum) {
    size_t end;
    double value = std::stod(arg, &end);
    if (end != arg.size() || !std::isfinite(value) || value < 0 || value > maximum)
        throw std::runtime_error(std::string("Параметр вне диапазона: ") + name);
    return value;
}

std::vector<l1::Query> topics(const std::string& path) {
    std::ifstream in(path);
    if (!in)
        throw std::runtime_error("Не удалось открыть " + path);
    std::vector<l1::Query> out;
    for (std::string line; std::getline(in, line);) {
        auto sep = line.find('\t');
        if (sep == std::string::npos || !sep)
            throw std::runtime_error("Ожидался qid<TAB>запрос");
        out.push_back({line.substr(0, sep), line.substr(sep + 1)});
    }
    if (!in.eof())
        throw std::runtime_error("Ошибка чтения запросов");
    return out;
}
}

int main(int argc, char** argv) {
    try {
        std::string cmd = argc > 1 ? argv[1] : "";
        if (cmd == "build" && argc == 4) {
            l1::build(argv[2], argv[3]);
            return 0;
        }
        if (cmd == "stats" && argc == 3) {
            l1::print_stats(argv[2]);
            return 0;
        }
        if (cmd == "positions" && argc == 5) {
            unsigned doc;
            std::string_view arg(argv[4]);
            auto result = std::from_chars(arg.data(), arg.data() + arg.size(), doc);
            if (result.ec != std::errc() || result.ptr != arg.data() + arg.size())
                throw std::runtime_error("Ожидался внутренний числовой docID с нуля");
            l1::print_positions(argv[2], argv[3], doc);
            return 0;
        }
        bool batch = cmd == "run";
        if ((cmd != "search" && !batch) || argc < (batch ? 6 : 5))
            throw std::runtime_error(usage);
        unsigned k = 0;
        std::string limit = argv[4];
        auto parsed = std::from_chars(limit.data(), limit.data() + limit.size(), k);
        if (parsed.ec != std::errc() || parsed.ptr != limit.data() + limit.size() || !k)
            throw std::runtime_error("K должно быть положительным целым числом");
        int i = 5;
        std::vector<l1::BM25> models;
        while (i < argc && std::string(argv[i]) == "--bm25") {
            if (argc - i < 3 || (!batch && !models.empty()))
                throw std::runtime_error(usage);
            models.push_back({parameter(argv[i + 1], "k1", 100), parameter(argv[i + 2], "b", 1)});
            i += 3;
        }
        bool explicit_bm25 = !models.empty();
        if (models.empty())
            models.push_back({});
        if ((batch && i == argc) || (!batch && argc - i > 1))
            throw std::runtime_error(usage);
        std::vector<double> weights;
        for (; i < argc; ++i)
            weights.push_back(parameter(argv[i], "weight", 100));
        if (weights.empty())
            weights.push_back(l1::default_weight);
        auto queries = batch ? topics(argv[3]) : std::vector<l1::Query>{{"1", argv[3]}};
        auto result = l1::search_batch(argv[2], queries, k, weights, models);
        if (!batch && result.front().rankings.front().empty())
            std::cout << "Совпадений нет\n";
        std::cout << std::setprecision(12);
        for (size_t q = 0; q < queries.size(); ++q) {
            for (size_t n = 0; n < result[q].rankings.size(); ++n) {
                size_t rank = 0;
                for (const auto& hit : result[q].rankings[n]) {
                    ++rank;
                    if (batch) {
                        std::cout << queries[q].id << " Q0 " << hit.external << ' ' << rank << ' '
                                  << (k - rank + 1) << " l1-";
                        if (explicit_bm25) {
                            const auto& model = models[n / weights.size()];
                            std::cout << model.k1 << '-' << model.b << '-';
                        }
                        std::cout << weights[n % weights.size()] << '\n';
                    } else {
                        auto title = hit.title;
                        std::replace_if(
                            title.begin(), title.end(),
                            [](unsigned char c) { return c < 32 || c == 127; }, ' ');
                        std::cout << rank << '\t' << hit.score << '\t' << hit.external << '\t'
                                  << title << '\n';
                    }
                }
            }
        }
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
