#include "inspect.hpp"
#include "blocks.hpp"
#include "search/text.hpp"

#include <algorithm>
#include <iomanip>
#include <iostream>

namespace l1 {
void print_stats(const std::filesystem::path& dir) {
    const auto info = read_info(dir);
    uint64_t pairs = 0, postings = 0, size = std::filesystem::file_size(dir / "meta");
    for (unsigned s = 0; s < info.segments(); ++s) {
        auto base = segment(dir, s);
        Segment index(base, info.count_in(s));
        auto [df, bytes] = index.posting_stats();
        pairs += df;
        postings += bytes;
        size += std::filesystem::file_size(base.string() + ".bin");
        size += std::filesystem::file_size(base.string() + ".lex");
    }
    uint64_t raw = 4 * (2 * pairs + info.tokens);
    std::cout << "documents " << info.docs << "\npostings " << pairs << "\npositions " << info.tokens
              << "\nraw_postings_bytes " << raw << "\ncompressed_postings_bytes " << postings
              << "\nindex_bytes " << size << '\n';
    if (postings)
        std::cout << std::fixed << std::setprecision(4) << "compression_ratio "
                  << static_cast<double>(raw) / postings << '\n';
}

void print_positions(const std::filesystem::path& dir, const std::string& term, unsigned doc) {
    const auto info = read_info(dir);
    if (doc >= info.docs)
        throw std::runtime_error("docID вне диапазона индекса");
    const auto words = search::tokenize(term);
    if (words.size() != 1)
        throw std::runtime_error("Ожидался один терм");
    const unsigned s = doc / segment_docs, local = doc % segment_docs;
    Segment index(segment(dir, s), info.count_in(s));
    auto directory = blocks(index, index.find(words.front()));
    auto b = block_for(directory, local);
    if (b != directory.end()) {
        std::vector<Posting> docs;
        read_docs(index, *b, docs);
        std::cout << "segment " << s << ", block " << (b - directory.begin() + 1)
                  << '/' << directory.size() << ", postings " << b->count << '\n';
        auto hit = std::lower_bound(docs.begin(), docs.end(), local,
                                    [](Posting p, unsigned target) { return p.doc < target; });
        if (hit != docs.end() && hit->doc == local) {
            auto positions = read_positions(index, *b, docs.data());
            std::cout << "docID " << doc << ", tf " << hit->end - hit->begin << ", positions";
            for (auto i = hit->begin; i < hit->end; ++i)
                std::cout << ' ' << positions[i];
            std::cout << '\n';
            return;
        }
    }
    std::cout << "Совпадений нет\n";
}
}
