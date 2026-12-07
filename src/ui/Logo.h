#pragma once
#include <optional>
#include <vector>

namespace logo {
    struct Image {
        std::vector<unsigned char> rgba;
        int                        width  = 0;
        int                        height = 0;
    };

    std::optional<Image> Decode();
    Image                Downscale(const Image& image, int height);
    Image                Square(const Image& image);
}
