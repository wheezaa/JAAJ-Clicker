#include "core/Resources.h"

#include <cstddef>

namespace embedded {
    extern const unsigned char kLogo[];
    extern const std::size_t   kLogoSize;
    extern const unsigned char kFontMedium[];
    extern const std::size_t   kFontMediumSize;
    extern const unsigned char kFontSemibold[];
    extern const std::size_t   kFontSemiboldSize;
    extern const unsigned char kPayload[];
    extern const std::size_t   kPayloadSize;
}

namespace resources {
    Bytes Logo()         { return {embedded::kLogo, embedded::kLogoSize}; }
    Bytes FontMedium()   { return {embedded::kFontMedium, embedded::kFontMediumSize}; }
    Bytes FontSemibold() { return {embedded::kFontSemibold, embedded::kFontSemiboldSize}; }
    Bytes Payload()      { return {embedded::kPayload, embedded::kPayloadSize}; }
}
