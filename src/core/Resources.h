#pragma once
#include <span>

namespace resources {
    using Bytes = std::span<const unsigned char>;

    Bytes Logo();
    Bytes FontMedium();
    Bytes FontSemibold();
    Bytes Payload();
}
