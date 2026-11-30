#include "storage.hpp"
#include "index/binary_io.hpp"

#include <algorithm>
#include <iterator>

namespace l1 {
using search::detail::checked_size32;
using search::detail::invalid_index;

unsigned IndexInfo::segments() const {
    return docs / segment_docs + (docs % segment_docs != 0);
}

unsigned IndexInfo::count_in(unsigned s) const {
    if (s >= segments())
        invalid_index();
    return std::min(segment_docs, docs - s * segment_docs);
}

IndexInfo read_info(const std::filesystem::path& dir) {
    std::string version;
    uint64_t docs, tokens, limit;
    if (!(std::ifstream(dir / "meta") >> version >> docs >> tokens >> limit) ||
        version != index_version || docs > UINT32_MAX || limit != segment_docs)
        throw std::runtime_error("Ожидался завершённый индекс L1v5");
    return {static_cast<uint32_t>(docs), tokens};
}

std::filesystem::path segment(const std::filesystem::path& dir, unsigned number) {
    return dir / std::to_string(number);
}

void encode(std::string& bytes, uint32_t x) {
    while (x >= 128) {
        bytes.push_back(static_cast<char>((x & 127) | 128));
        x >>= 7;
    }
    bytes.push_back(static_cast<char>(x));
}

uint32_t decode(std::string_view& bytes) {
    uint32_t x = 0;
    for (unsigned shift = 0; shift <= 28 && !bytes.empty(); shift += 7) {
        auto b = static_cast<unsigned char>(bytes.front());
        bytes.remove_prefix(1);
        if (shift == 28 && b > 15)
            break;
        x |= (b & 127u) << shift;
        if (b < 128)
            return x;
    }
    invalid_index();
}

namespace {
void put_string(std::string& out, std::string_view value) {
    encode(out, checked_size32(value.size()));
    out.append(value);
}

std::string_view get_string(std::string_view& bytes) {
    unsigned length = decode(bytes);
    if (length > bytes.size())
        invalid_index();
    auto value = bytes.substr(0, length);
    bytes.remove_prefix(length);
    return value;
}

struct Key {
    std::string_view word;
    uint32_t df, size;
};

Key read_key(std::string_view& keys, size_t docs, uint32_t& remaining) {
    Key key{get_string(keys), decode(keys), decode(keys)};
    if (!key.df || key.df > docs || !key.size || key.size > remaining)
        invalid_index();
    remaining -= key.size;
    return key;
}
}

SegmentWriter::SegmentWriter(const std::filesystem::path& base, unsigned docs)
    : data(base.string() + ".bin", std::ios::binary), lex_path(base.string() + ".lex") {
    data.exceptions(std::ios::failbit | std::ios::badbit);
    encode(directory, docs);
}

void SegmentWriter::document(const std::string& id, const std::string& title, unsigned length) {
    std::string record;
    put_string(record, id);
    record += title;
    encode(directory, length);
    encode(directory, checked_size32(record.size()));
    data.write(record.data(), record.size());
}

void SegmentWriter::term(std::string_view word, unsigned df, std::string_view postings) {
    if (group_words == 64 || lists.size() + postings.size() > 1024 * 1024)
        flush();
    if (!group_words)
        put_string(directory, word);
    put_string(keys, word);
    encode(keys, df);
    encode(keys, checked_size32(postings.size()));
    lists.append(postings);
    ++group_words;
}

void SegmentWriter::flush() {
    if (!group_words)
        return;
    encode(directory, checked_size32(keys.size()));
    encode(directory, checked_size32(lists.size()));
    data.write(keys.data(), keys.size());
    data.write(lists.data(), lists.size());
    group_words = 0;
    keys.clear();
    lists.clear();
}

void SegmentWriter::finish() {
    flush();
    data.close();
    std::ofstream lex(lex_path, std::ios::binary);
    lex.exceptions(std::ios::failbit | std::ios::badbit);
    lex.write(directory.data(), directory.size());
    lex.close();
}

Segment::Segment(const std::filesystem::path& base, unsigned docs)
    : data(base.string() + ".bin", std::ios::binary) {
    data.exceptions(std::ios::failbit | std::ios::badbit);
    search::detail::BinaryReader lex(base.string() + ".lex");
    std::string buffer(checked_size32(lex.remaining()), '\0');
    lex.bytes(buffer.data(), buffer.size());
    std::string_view bytes(buffer);
    if (decode(bytes) != docs || docs > segment_docs)
        invalid_index();
    uint64_t offset = 0;
    doc_offsets.push_back(0);
    for (unsigned i = 0; i < docs; ++i) {
        lengths.push_back(decode(bytes));
        offset += decode(bytes);
        doc_offsets.push_back(offset);
    }
    while (!bytes.empty()) {
        auto first = get_string(bytes);
        auto keys = decode(bytes);
        auto lists = decode(bytes);
        if (first.empty() || !keys || !lists || (!groups.empty() && groups.back().first >= first))
            invalid_index();
        groups.push_back({std::string(first), offset, keys, lists});
        offset += uint64_t(keys) + lists;
    }
    if (offset != std::filesystem::file_size(base.string() + ".bin"))
        invalid_index();
}

std::string Segment::read(uint64_t offset, uint32_t size) {
    std::string bytes(size, '\0');
    data.seekg(offset);
    data.read(bytes.data(), size);
    return bytes;
}

Term Segment::find(std::string_view word) {
    auto it = std::upper_bound(groups.begin(), groups.end(), word,
                               [](auto key, const Group& group) { return key < group.first; });
    if (it == groups.begin())
        return {};
    const auto& group = *std::prev(it);
    auto header = read(group.offset, group.keys_size);
    std::string_view keys(header);
    uint64_t offset = group.offset + group.keys_size;
    uint32_t remaining = group.lists_size;
    while (!keys.empty()) {
        auto key = read_key(keys, lengths.size(), remaining);
        if (key.word == word)
            return {offset, key.size, key.df};
        if (key.word > word)
            break;
        offset += key.size;
    }
    return {};
}

std::pair<uint64_t, uint64_t> Segment::posting_stats() {
    uint64_t pairs = 0, bytes = 0;
    for (const auto& group : groups) {
        bytes += group.lists_size;
        auto header = read(group.offset, group.keys_size);
        std::string_view keys(header);
        uint32_t remaining = group.lists_size;
        while (!keys.empty())
            pairs += read_key(keys, lengths.size(), remaining).df;
        if (remaining)
            invalid_index();
    }
    return {pairs, bytes};
}

std::pair<std::string, std::string> Segment::document(unsigned id) {
    auto begin = doc_offsets.at(id);
    auto record = read(begin, checked_size32(doc_offsets.at(id + 1) - begin));
    std::string_view bytes(record);
    auto external = get_string(bytes);
    return {std::string(external), std::string(bytes)};
}
}
