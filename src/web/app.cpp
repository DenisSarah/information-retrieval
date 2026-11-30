#include "web/http.hpp"
#include "web/urls.hpp"
#include "cli/output.hpp"
#include "search/index.hpp"
#include "web/app.hpp"

#include <charconv>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
#include <stdexcept>
#include <string>
#include <string_view>

namespace {

std::uint64_t number(std::string_view value) {
    std::uint64_t result = 0;
    const auto parsed = std::from_chars(value.data(), value.data() + value.size(), result);
    if (value.empty() || parsed.ec != std::errc{} || parsed.ptr != value.data() + value.size()) {
        throw std::runtime_error("Требуется целое неотрицательное число");
    }
    return result;
}

std::string read_file(const std::filesystem::path& path) {
    std::ifstream input(path, std::ios::binary);
    if (!input)
        throw std::runtime_error("Не удалось открыть " + path.string());
    std::string result{std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
    if (input.bad())
        throw std::runtime_error("Не удалось прочитать " + path.string());
    return result;
}

std::map<std::string, std::string> parameters(std::string_view input) {
    std::map<std::string, std::string> result;
    while (!input.empty()) {
        const auto end = input.find('&');
        const auto item = input.substr(0, end);
        const auto equals = item.find('=');
        if (equals == std::string_view::npos)
            throw std::runtime_error("Некорректный параметр запроса");
        if (!result
                 .emplace(web::decode_query(item.substr(0, equals)),
                          web::decode_query(item.substr(equals + 1)))
                 .second) {
            throw std::runtime_error("Параметр запроса указан несколько раз");
        }
        if (end == std::string_view::npos)
            break;
        input.remove_prefix(end + 1);
    }
    return result;
}

web::Response search_results(const search::Index& index, const std::string& query,
                             std::size_t limit, double weight, const web::Find& find) {
    const auto started = std::chrono::steady_clock::now();
    const auto matches = find(index, query, limit, weight);
    const auto elapsed =
        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started)
            .count();
    std::string body = "{\"query\":" + web::json_string(query) +
                       ",\"documents\":" + std::to_string(index.document_count()) +
                       ",\"total\":" + std::to_string(matches.total) +
                       ",\"limit\":" + std::to_string(limit) +
                       ",\"elapsed_ms\":" + std::to_string(elapsed) +
                       ",\"has_more\":" + (matches.total > matches.hits.size() ? "true" : "false") +
                       ",\"results\":[";
    for (const auto& hit : matches.hits) {
        if (hit.id != matches.hits.front().id)
            body += ',';
        const auto document = index.document(hit.id);
        if (hit.score && document.external_id != hit.external_id)
            throw std::runtime_error("Для этих результатов нужен исходный индекс того же корпуса");
        body += "{\"id\":" + std::to_string(hit.id) +
                ",\"external_id\":" + web::json_string(document.external_id) +
                ",\"title\":" + web::json_string(document.title) +
                ",\"snippet\":" + web::json_string(cli::snippet(document.text));
        if (hit.score)
            body += ",\"score\":" + std::to_string(*hit.score);
        body += '}';
    }
    return {200, "application/json; charset=utf-8", body + "]}", {}};
}

web::Response route(const search::Index& index, const std::filesystem::path& corpus,
                    const std::string& page, std::string_view target, bool ranked,
                    const web::Find& find) {
    const auto separator = target.find('?');
    const auto path = target.substr(0, separator);
    if (path == "/")
        return {200, "text/html; charset=utf-8", page, {}};
    if (path == "/favicon.ico")
        return {204, "image/x-icon", {}, {}};
    if (path == "/api/search") {
        try {
            const auto values =
                parameters(separator == std::string_view::npos ? std::string_view{}
                                                               : target.substr(separator + 1));
            if (!values.count("q")) {
                throw std::runtime_error("Не указан поисковый запрос");
            }
            const auto limit = values.count("limit") ? number(values.at("limit")) : 10;
            if (limit == 0 || limit > 1000) {
                throw std::runtime_error("Число результатов должно быть от 1 до 1000");
            }
            double weight = 1;
            if (ranked && values.count("weight")) {
                if (values.at("weight") == "0")
                    weight = 0;
                else if (values.at("weight") != "1")
                    throw std::runtime_error("Выберите BM25 или BM25 с учётом близости слов");
            }
            return search_results(index, values.at("q"), static_cast<std::size_t>(limit), weight,
                                  find);
        } catch (const std::exception& error) {
            return {400,
                    "application/json; charset=utf-8",
                    "{\"error\":" + web::json_string(error.what()) + '}',
                    {}};
        }
    }
    const bool open = path.substr(0, 6) == "/open/";
    if (open || path.substr(0, 10) == "/document/") {
        const auto id = number(path.substr(open ? 6 : 10));
        if (id >= index.document_count()) {
            return {404, "text/plain; charset=utf-8", "Документ не найден", {}};
        }
        const auto document = index.document(static_cast<search::DocId>(id));
        if (open)
            return {303, "text/plain; charset=utf-8", "Открываем исходную страницу…",
                    web::source_url(corpus, document.external_id)};
        return {200,
                "text/plain; charset=utf-8",
                document.title + "\n" + document.external_id + "\n\n" + document.text,
                {}};
    }
    return {404, "text/plain; charset=utf-8", "Страница не найдена", {}};
}

}

int web::run(int argc, char** argv, bool ranked, const Find& find) {
    try {
        if (argc > (ranked ? 5 : 4))
            throw std::runtime_error(ranked ? "hw02-web [INDEX] [CORPUS] [PORT] [L1_DIR]"
                                            : "search-web [INDEX] [CORPUS] [PORT]");
        const auto index = search::Index::load(argc > 1 ? argv[1] : "build/msmarco.idx");
        const std::filesystem::path corpus = argc > 2 ? argv[2] : "data/msmarco/msmarco_v2.1_doc";
        const auto port = argc > 3 ? number(argv[3]) : (ranked ? 8001 : 8000);
        if (port == 0 || port > 65535)
            throw std::runtime_error("PORT должен быть от 1 до 65535");
        const auto root = std::filesystem::absolute(argv[0]).parent_path().parent_path();
        auto page = read_file(root / "web/index.html");
        const std::string marker = "{{mode}}";
        page.replace(page.find(marker), marker.size(), ranked ? "ranked" : "boolean");
        std::cout << "Поиск: http://127.0.0.1:" << port
                  << "\nДокументов: " << index.document_count() << "\nОстановить: Ctrl+C\n"
                  << std::flush;
        web::serve(static_cast<std::uint16_t>(port),
                   [index, corpus, page, ranked, find](std::string_view target) {
                       return route(index, corpus, page, target, ranked, find);
                   });
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "Ошибка: " << error.what() << '\n';
        return 1;
    }
}
