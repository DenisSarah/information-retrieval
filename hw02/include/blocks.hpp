#pragma once

#include "storage.hpp"

namespace l1 {
inline constexpr unsigned block_docs = 128;

struct Block {
    uint64_t offset;
    uint32_t size, docs_size, count, lower, upper;
};

struct Posting {
    uint32_t doc, begin, end;
};

std::string encode_blocks(std::string_view postings, unsigned df);
std::vector<Block> blocks(Segment& segment, Term entry);
std::vector<Block>::const_iterator block_for(const std::vector<Block>& list, unsigned doc);
void read_docs(Segment& segment, const Block& block, std::vector<Posting>& out);
std::vector<uint32_t> read_positions(Segment& segment, const Block& block, const Posting* docs);
}
