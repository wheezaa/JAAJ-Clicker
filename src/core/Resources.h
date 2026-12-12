#pragma once
#include <span>

namespace resources {
    using Bytes = std::span<const unsigned char>;

    Bytes FontRegular();
    Bytes FontMedium();
    Bytes FontPixel();
    Bytes Payload();
}
