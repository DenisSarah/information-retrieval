#pragma once

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace l1 {
constexpr unsigned segment_docs = 32768;
inline constexpr auto index_version = "L1v5";
struct IndexInfo {
    uint32_t docs;
    uint64_t tokens;
    unsigned segments() const;
    unsigned count_in(unsigned segment) const;
};
IndexInfo read_info(const std::filesystem::path& dir);

std::filesystem::path segment(const std::filesystem::path& dir, unsigned number);
void encode(std::string& bytes, uint32_t value);
uint32_t decode(std::string_view& bytes);

class SegmentWriter {
public:
    SegmentWriter(const std::filesystem::path& base, unsigned docs);
    void document(const std::string& id, const std::string& title, unsigned length);
    void term(std::string_view word, unsigned df, std::string_view postings);
    void finish();

private:
    void flush();
    std::ofstream data;
    std::filesystem::path lex_path;
    std::string directory, keys, lists;
    unsigned group_words = 0;
};

struct Term {
    uint64_t offset = 0;
    uint32_t size = 0, df = 0;
};

class Segment {
public:
    Segment(const std::filesystem::path& base, unsigned docs);
    Term find(std::string_view word);
    std::string read(uint64_t offset, uint32_t size);
    std::pair<std::string, std::string> document(unsigned id);
    std::pair<uint64_t, uint64_t> posting_stats();
    std::vector<uint32_t> lengths;

private:
    struct Group {
        std::string first;
        uint64_t offset;
        uint32_t keys_size, lists_size;
    };
    std::ifstream data;
    std::vector<uint64_t> doc_offsets;
    std::vector<Group> groups;
};
}
