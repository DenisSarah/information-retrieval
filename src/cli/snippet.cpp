#include "cli/output.hpp"

namespace cli {

std::string snippet(std::string_view text) {
    constexpr std::size_t max_characters = 180;
    std::string result;
    std::size_t characters = 0;
    bool pending_space = false;
    for (unsigned char ch : text) {
        if (ch <= 0x20 || ch == 0x7f) {
            pending_space = !result.empty();
            continue;
        }
        const bool starts_character = (ch & 0xc0) != 0x80;
        if (starts_character && characters == max_characters) {
            result += "…";
            break;
        }
        if (pending_space) {
            result += ' ';
            pending_space = false;
        }
        result += static_cast<char>(ch);
        if (starts_character)
            ++characters;
    }
    return result;
}

}
