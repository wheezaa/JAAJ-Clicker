#pragma once
#include <string>
#include <string_view>

namespace sha256 {
    std::string Hex(std::string_view bytes);
}
