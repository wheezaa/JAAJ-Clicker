#include "core/Resources.h"

#include <cstddef>

namespace embedded {
    extern const unsigned char kFontRegular[];
    extern const std::size_t   kFontRegularSize;
    extern const unsigned char kFontMedium[];
    extern const std::size_t   kFontMediumSize;
    extern const unsigned char kFontPixel[];
    extern const std::size_t   kFontPixelSize;
    extern const unsigned char kPayload[];
    extern const std::size_t   kPayloadSize;
}

namespace resources {
    Bytes FontRegular() { return {embedded::kFontRegular, embedded::kFontRegularSize}; }
    Bytes FontMedium() { return {embedded::kFontMedium, embedded::kFontMediumSize}; }
    Bytes FontPixel() { return {embedded::kFontPixel, embedded::kFontPixelSize}; }
    Bytes Payload() { return {embedded::kPayload, embedded::kPayloadSize}; }
}
