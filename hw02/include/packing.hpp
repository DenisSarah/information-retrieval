#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace l1 {
void pack(std::string& out, const uint32_t* values, size_t count);
void unpack(std::string_view& bytes, uint32_t* values, size_t count);
}
