#pragma once
#include <optional>
#include <string>
namespace mirage::visualization
{
struct ImageInfo
{
    int width, height;
};
// Reads only the header. JPEG and PNG only.
// shortcut: WebP photos are rejected (stb cannot decode them); add libwebp if users need it.
std::optional<ImageInfo> probe(const std::string &bytes);
// Decodes, shrinks to fit maxSide x maxSide (never enlarges) and re-encodes as PNG.
// nullopt when the bytes are not a decodable JPEG/PNG.
std::optional<std::string> smallPng(const std::string &bytes, int maxSide);
} // namespace mirage::visualization
