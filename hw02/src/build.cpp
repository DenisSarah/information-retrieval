#include "rank.hpp"
#include "blocks.hpp"
#include "search/index.hpp"
#include "search/text.hpp"

#include <algorithm>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <unordered_map>

namespace l1 {
namespace fs = std::filesystem;
namespace {
struct List {
    std::string bytes;
    unsigned df = 0, last_doc = 0, last_pos = 0;

    void add(unsigned doc, unsigned pos) {
        if (!df || doc != last_doc) {
            encode(bytes, 0);
            encode(bytes, doc - last_doc);
            ++df;
            last_doc = doc;
            last_pos = 0;
        }
        encode(bytes, pos - last_pos);
        last_pos = pos;
    }
};

void build_segment(const search::Index& source, unsigned first, unsigned count,
                   const fs::path& path, uint64_t& tokens) {
    SegmentWriter out(path, count);
    std::unordered_map<std::string, List> lists;
    for (unsigned d = 0; d < count; ++d) {
        auto row = source.document(first + d);
        auto words = search::tokenize(row.text);
        if (words.size() >= UINT32_MAX)
            throw std::runtime_error("Слишком длинный документ");
        out.document(row.external_id, row.title, static_cast<unsigned>(words.size()));
        tokens += words.size();
        for (unsigned p = 0; p < words.size(); ++p)
            lists[words[p]].add(d, p + 1);
    }
    std::vector<decltype(lists)::const_iterator> sorted;
    for (auto it = lists.begin(); it != lists.end(); ++it)
        sorted.push_back(it);
    std::sort(sorted.begin(), sorted.end(), [](auto a, auto b) { return a->first < b->first; });
    for (auto it : sorted)
        out.term(it->first, it->second.df, encode_blocks(it->second.bytes, it->second.df));
    out.finish();
}

}

void build(const fs::path& input, const fs::path& output) {
    auto source = search::Index::load(input);
    fs::path tmp = output.string() + ".building";
    if (fs::exists(output) || !fs::create_directory(tmp))
        throw std::runtime_error("Укажите новый каталог индекса");
    try {
        uint64_t tokens = 0;
        for (uint64_t d = 0; d < source.document_count(); d += segment_docs) {
            unsigned n = std::min<uint64_t>(segment_docs, source.document_count() - d);
            build_segment(source, d, n, segment(tmp, d / segment_docs), tokens);
            std::cerr << d + n << '/' << source.document_count() << '\n';
        }
        std::ofstream meta;
        meta.exceptions(std::ios::failbit | std::ios::badbit);
        meta.open(tmp / "meta");
        meta << index_version << ' ' << source.document_count() << ' ' << tokens << ' '
             << segment_docs << '\n';
        meta.close();
        fs::rename(tmp, output);
    } catch (...) {
        fs::remove_all(tmp);
        throw;
    }
}
}
