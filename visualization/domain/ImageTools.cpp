#include "ImageTools.h"
#include <algorithm>
#include <climits>
#include <cmath>
#include <memory>
#include <vector>
#define STBI_ONLY_JPEG
#define STBI_ONLY_PNG
#define STB_IMAGE_IMPLEMENTATION
#include "../../third_party/stb/stb_image.h"
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "../../third_party/stb/stb_image_write.h"
#define STB_IMAGE_RESIZE_IMPLEMENTATION
#include "../../third_party/stb/stb_image_resize2.h"
namespace mirage::visualization
{
std::optional<ImageInfo> probe(const std::string &bytes)
{
    int width = 0, height = 0, channels = 0;
    if (bytes.empty() || bytes.size() > INT_MAX ||
        !stbi_info_from_memory(reinterpret_cast<const stbi_uc *>(bytes.data()),
                               static_cast<int>(bytes.size()), &width, &height, &channels) ||
        width < 1 || height < 1)
        return std::nullopt;
    return ImageInfo{width, height};
}
std::optional<std::string> smallPng(const std::string &bytes, int maxSide)
{
    int width = 0, height = 0, channels = 0;
    if (bytes.empty() || bytes.size() > INT_MAX || maxSide < 1)
        return std::nullopt;
    std::unique_ptr<stbi_uc, decltype(&stbi_image_free)> pixels(
        stbi_load_from_memory(reinterpret_cast<const stbi_uc *>(bytes.data()),
                              static_cast<int>(bytes.size()), &width, &height, &channels, 3),
        stbi_image_free);
    if (!pixels || width < 1 || height < 1)
        return std::nullopt;
    const double scale = std::min(1.0, static_cast<double>(maxSide) / std::max(width, height));
    const int newWidth = std::max(1, static_cast<int>(std::lround(width * scale)));
    const int newHeight = std::max(1, static_cast<int>(std::lround(height * scale)));
    std::vector<unsigned char> scaled;
    const unsigned char *rgb = pixels.get();
    if (newWidth != width || newHeight != height)
    {
        scaled.resize(static_cast<size_t>(newWidth) * newHeight * 3);
        if (!stbir_resize_uint8_srgb(pixels.get(), width, height, 0, scaled.data(), newWidth,
                                     newHeight, 0, STBIR_RGB))
            return std::nullopt;
        rgb = scaled.data();
    }
    std::string png;
    const auto append = [](void *context, void *data, int size) {
        static_cast<std::string *>(context)->append(static_cast<const char *>(data), size);
    };
    if (!stbi_write_png_to_func(append, &png, newWidth, newHeight, 3, rgb, newWidth * 3))
        return std::nullopt;
    return png;
}
} // namespace mirage::visualization
