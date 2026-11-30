#pragma once

#include <filesystem>
#include <string>

namespace l1 {
void print_stats(const std::filesystem::path& dir);
void print_positions(const std::filesystem::path& dir, const std::string& term, unsigned doc);
}
