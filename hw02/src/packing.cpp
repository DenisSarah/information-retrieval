#include "packing.hpp"
#include "storage.hpp"
#include "index/binary_io.hpp"

#include <algorithm>

namespace l1 {
namespace {
constexpr unsigned frame = 128;
constexpr unsigned variable = 33;

unsigned bits(uint32_t value) {
    unsigned n = 0;
    while (value) {
        ++n;
        value >>= 1;
    }
    return n;
}
}

void pack(std::string& out, const uint32_t* values, size_t count) {
    while (count) {
        size_t n = std::min<size_t>(count, frame);
        if (n == 1) {
            encode(out, *values);
            return;
        }
        uint32_t mask = 0;
        size_t var_bytes = n;
        for (size_t i = 0; i < n; ++i) {
            auto x = values[i];
            mask |= x;
            for (; x >= 128; x >>= 7)
                ++var_bytes;
        }
        unsigned width = bits(mask);
        if (var_bytes < (width * n + 7) / 8) {
            out.push_back(variable);
            for (size_t i = 0; i < n; ++i)
                encode(out, values[i]);
        } else {
            out.push_back(static_cast<char>(width));
            uint64_t buffer = 0;
            unsigned used = 0;
            for (size_t i = 0; width && i < n; ++i) {
                buffer |= uint64_t(values[i]) << used;
                used += width;
                while (used >= 8) {
                    out.push_back(static_cast<char>(buffer));
                    buffer >>= 8;
                    used -= 8;
                }
            }
            if (used)
                out.push_back(static_cast<char>(buffer));
        }
        values += n;
        count -= n;
    }
}

void unpack(std::string_view& bytes, uint32_t* values, size_t count) {
    while (count) {
        size_t n = std::min<size_t>(count, frame);
        if (n == 1) {
            *values = decode(bytes);
            return;
        }
        if (bytes.empty())
            search::detail::invalid_index();
        auto width = static_cast<unsigned char>(bytes.front());
        bytes.remove_prefix(1);
        if (width == variable) {
            for (size_t i = 0; i < n; ++i)
                values[i] = decode(bytes);
        } else {
            size_t length = (width * n + 7) / 8;
            if (width > 32 || length > bytes.size())
                search::detail::invalid_index();
            uint64_t mask = (uint64_t{1} << width) - 1, buffer = 0;
            size_t cursor = 0;
            unsigned available = 0;
            for (size_t i = 0; i < n; ++i) {
                while (available < width) {
                    buffer |= uint64_t(static_cast<unsigned char>(bytes[cursor++])) << available;
                    available += 8;
                }
                values[i] = static_cast<uint32_t>(buffer & mask);
                buffer >>= width;
                available -= width;
            }
            bytes.remove_prefix(length);
        }
        values += n;
        count -= n;
    }
}
}
