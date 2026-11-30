#include "blocks.hpp"
#include "packing.hpp"
#include "index/binary_io.hpp"

#include <algorithm>
#include <array>

namespace l1 {
namespace {
using search::detail::checked_size32;
using search::detail::invalid_index;

void put(std::string& out, uint32_t x, unsigned width) {
    for (unsigned i = 0; i < width; ++i) {
        out.push_back(static_cast<char>(x));
        x >>= 8;
    }
}

uint32_t get(std::string_view& bytes, unsigned width) {
    if (width > bytes.size())
        invalid_index();
    uint32_t x = 0;
    for (unsigned i = 0; i < width; ++i)
        x |= uint32_t(static_cast<unsigned char>(bytes[i])) << (8 * i);
    bytes.remove_prefix(width);
    return x;
}
}

std::string encode_blocks(std::string_view postings, unsigned df) {
    if (!df || df > segment_docs)
        invalid_index();
    std::string table, payload;
    std::array<uint32_t, block_docs> gaps, frequencies;
    std::vector<uint32_t> positions;
    unsigned doc = 0;
    for (unsigned first = 0; first < df; first += block_docs) {
        auto count = std::min(block_docs, df - first);
        auto start = payload.size();
        positions.clear();
        for (unsigned i = 0; i < count; ++i) {
            if (decode(postings) != 0)
                invalid_index();
            auto gap = decode(postings);
            if ((!gap && (first || i)) || gap >= segment_docs - doc)
                invalid_index();
            doc += gap;
            if (!i)
                encode(payload, doc);
            else
                gaps[i - 1] = gap - 1;
            auto begin = positions.size();
            while (!postings.empty() && postings.front() != 0) {
                auto delta = decode(postings);
                if (!delta)
                    invalid_index();
                positions.push_back(delta - 1);
            }
            if (positions.size() == begin)
                invalid_index();
            frequencies[i] = checked_size32(positions.size() - begin) - 1;
        }
        pack(payload, gaps.data(), count - 1);
        pack(payload, frequencies.data(), count);
        auto docs_size = checked_size32(payload.size() - start);
        pack(payload, positions.data(), checked_size32(positions.size()));
        if (df > block_docs)
            put(table, doc, 2);
        put(table, docs_size, 2);
        if (df > block_docs)
            put(table, checked_size32(payload.size()), 4);
    }
    if (!postings.empty())
        invalid_index();
    table += payload;
    return table;
}

std::vector<Block> blocks(Segment& segment, Term entry) {
    if (!entry.df)
        return {};
    unsigned n = (entry.df + block_docs - 1) / block_docs;
    uint32_t table_size = n == 1 ? 2 : 8 * n;
    if (table_size >= entry.size)
        invalid_index();
    auto header = segment.read(entry.offset, table_size);
    std::string_view table(header);
    uint32_t begin = 0, lower = 0, payload_size = entry.size - table_size;
    std::vector<Block> result;
    result.reserve(n);
    for (unsigned i = 0; i < n; ++i) {
        auto count = std::min(block_docs, entry.df - i * block_docs);
        uint32_t upper = n == 1 ? checked_size32(segment.lengths.size() - 1) : get(table, 2);
        auto docs_size = get(table, 2);
        auto end = n == 1 ? payload_size : get(table, 4);
        if (upper >= segment.lengths.size() || lower > upper || count > upper - lower + 1 ||
            end <= begin || end > payload_size || !docs_size || docs_size >= end - begin)
            invalid_index();
        result.push_back(
            {entry.offset + table_size + begin, end - begin, docs_size, count, lower, upper});
        lower = upper + 1;
        begin = end;
    }
    if (begin != payload_size)
        invalid_index();
    return result;
}

std::vector<Block>::const_iterator block_for(const std::vector<Block>& list, unsigned doc) {
    return std::lower_bound(list.begin(), list.end(), doc,
                            [](const Block& b, unsigned target) { return b.upper < target; });
}

void read_docs(Segment& segment, const Block& block, std::vector<Posting>& out) {
    auto data = segment.read(block.offset, block.docs_size);
    std::string_view bytes(data);
    uint32_t doc = decode(bytes), end = 0;
    std::array<uint32_t, block_docs> gaps, frequencies;
    unpack(bytes, gaps.data(), block.count - 1);
    unpack(bytes, frequencies.data(), block.count);
    if (!bytes.empty() || doc < block.lower || doc > block.upper)
        invalid_index();
    for (unsigned i = 0; i < block.count; ++i) {
        if (i) {
            if (gaps[i - 1] >= block.upper - doc)
                invalid_index();
            doc += gaps[i - 1] + 1;
        }
        if (frequencies[i] >= UINT32_MAX - end || frequencies[i] >= segment.lengths[doc])
            invalid_index();
        auto begin = end;
        end += frequencies[i] + 1;
        out.push_back({doc, begin, end});
    }
}

std::vector<uint32_t> read_positions(Segment& segment, const Block& block, const Posting* docs) {
    auto data = segment.read(block.offset + block.docs_size, block.size - block.docs_size);
    std::string_view bytes(data);
    uint32_t n = docs[block.count - 1].end;
    if ((uint64_t(n) + 127) / 128 > bytes.size())
        invalid_index();
    std::vector<uint32_t> positions(n);
    unpack(bytes, positions.data(), n);
    if (!bytes.empty())
        invalid_index();
    for (unsigned i = 0; i < block.count; ++i) {
        uint32_t pos = 0, length = segment.lengths[docs[i].doc];
        for (auto p = docs[i].begin; p < docs[i].end; ++p) {
            if (positions[p] >= length - pos)
                invalid_index();
            pos += positions[p] + 1;
            positions[p] = pos;
        }
    }
    return positions;
}
}
