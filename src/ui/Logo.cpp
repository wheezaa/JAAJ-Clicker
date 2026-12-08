#include "ui/Logo.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "core/Resources.h"

#ifdef _MSC_VER
#pragma warning(push, 0)
#endif
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#include "stb_image.h"
#ifdef _MSC_VER
#pragma warning(pop)
#endif

namespace {
    constexpr int kChannels = 4;

    size_t Index(int x, int y, int width) {
        return (static_cast<size_t>(y) * static_cast<size_t>(width) + static_cast<size_t>(x)) * kChannels;
    }

    double Overlap(double start, double end, int cell) {
        return std::min(end, cell + 1.0) - std::max(start, static_cast<double>(cell));
    }

    std::vector<float> Premultiply(const logo::Image& image) {
        std::vector<float> out(image.rgba.size());
        for (size_t i = 0; i < image.rgba.size(); i += kChannels) {
            const float alpha = static_cast<float>(image.rgba[i + 3]) / 255.0f;
            for (size_t c = 0; c < 3; ++c) out[i + c] = static_cast<float>(image.rgba[i + c]) * alpha;
            out[i + 3] = static_cast<float>(image.rgba[i + 3]);
        }
        return out;
    }

    std::vector<float> ShrinkWidth(const std::vector<float>& src, int srcWidth, int height, int dstWidth) {
        std::vector<float> dst(static_cast<size_t>(dstWidth) * static_cast<size_t>(height) * kChannels, 0.0f);
        const double       ratio = static_cast<double>(srcWidth) / dstWidth;
        for (int x = 0; x < dstWidth; ++x) {
            const double start = x * ratio;
            const double end   = start + ratio;
            for (int sx = static_cast<int>(start); sx < srcWidth && sx < end; ++sx) {
                const auto weight = static_cast<float>(Overlap(start, end, sx) / ratio);
                for (int y = 0; y < height; ++y)
                    for (size_t c = 0; c < kChannels; ++c)
                        dst[Index(x, y, dstWidth) + c] += src[Index(sx, y, srcWidth) + c] * weight;
            }
        }
        return dst;
    }

    std::vector<float> ShrinkHeight(const std::vector<float>& src, int width, int srcHeight, int dstHeight) {
        std::vector<float> dst(static_cast<size_t>(width) * static_cast<size_t>(dstHeight) * kChannels, 0.0f);
        const double       ratio = static_cast<double>(srcHeight) / dstHeight;
        for (int y = 0; y < dstHeight; ++y) {
            const double start = y * ratio;
            const double end   = start + ratio;
            for (int sy = static_cast<int>(start); sy < srcHeight && sy < end; ++sy) {
                const auto weight = static_cast<float>(Overlap(start, end, sy) / ratio);
                for (int x = 0; x < width; ++x)
                    for (size_t c = 0; c < kChannels; ++c)
                        dst[Index(x, y, width) + c] += src[Index(x, sy, width) + c] * weight;
            }
        }
        return dst;
    }

    unsigned char ToByte(float value) { return static_cast<unsigned char>(std::clamp(std::lround(value), 0L, 255L)); }
}

namespace logo {
    std::optional<Image> Decode() {
        const resources::Bytes data = resources::Logo();
        if (data.empty()) return std::nullopt;
        int      width    = 0;
        int      height   = 0;
        int      channels = 0;
        stbi_uc* pixels =
            stbi_load_from_memory(data.data(), static_cast<int>(data.size()), &width, &height, &channels, kChannels);
        if (!pixels) return std::nullopt;
        Image image;
        image.width  = width;
        image.height = height;
        image.rgba.assign(pixels, pixels + static_cast<size_t>(width) * static_cast<size_t>(height) * kChannels);
        stbi_image_free(pixels);
        return image;
    }

    Image Downscale(const Image& image, int height) {
        if (height <= 0 || height >= image.height) return image;
        const int width =
            std::max(1, static_cast<int>(std::lround(static_cast<double>(image.width) * height / image.height)));

        const std::vector<float> narrow = ShrinkWidth(Premultiply(image), image.width, image.height, width);
        const std::vector<float> small  = ShrinkHeight(narrow, width, image.height, height);

        Image out;
        out.width  = width;
        out.height = height;
        out.rgba.resize(small.size());
        for (size_t i = 0; i < small.size(); i += kChannels) {
            const float alpha = small[i + 3];
            for (size_t c = 0; c < 3; ++c) out.rgba[i + c] = alpha > 0.0f ? ToByte(small[i + c] * 255.0f / alpha) : 0;
            out.rgba[i + 3] = ToByte(alpha);
        }
        return out;
    }

    Image Square(const Image& image) {
        const int side = std::max(image.width, image.height);
        Image     out;
        out.width  = side;
        out.height = side;
        out.rgba.assign(static_cast<size_t>(side) * static_cast<size_t>(side) * kChannels, 0);
        const int left = (side - image.width) / 2;
        const int top  = (side - image.height) / 2;
        for (int y = 0; y < image.height; ++y)
            std::memcpy(&out.rgba[Index(left, top + y, side)], &image.rgba[Index(0, y, image.width)],
                        static_cast<size_t>(image.width) * kChannels);
        return out;
    }
}
