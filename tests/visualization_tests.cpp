#include "../third_party/stb/stb_image_write.h" // implementation lives in ImageTools.cpp
#include "../visualization/application/VisualizationJobs.h"
#include "../visualization/domain/ImageTools.h"
#include "../visualization/domain/Prompt.h"
#include <iostream>
#include <stdexcept>
#include <vector>
using namespace mirage::visualization;
void require(bool condition)
{
    if (!condition)
        throw std::runtime_error("Test failed");
}
namespace
{
std::vector<unsigned char> gradient(int width, int height)
{
    std::vector<unsigned char> rgb(static_cast<size_t>(width) * height * 3);
    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x)
        {
            auto *p = &rgb[(static_cast<size_t>(y) * width + x) * 3];
            p[0] = static_cast<unsigned char>(x * 255 / width);
            p[1] = static_cast<unsigned char>(y * 255 / height);
            p[2] = 128;
        }
    return rgb;
}
void append(void *context, void *data, int size)
{
    static_cast<std::string *>(context)->append(static_cast<const char *>(data), size);
}
std::string png(int width, int height)
{
    std::string out;
    const auto rgb = gradient(width, height);
    require(stbi_write_png_to_func(append, &out, width, height, 3, rgb.data(), width * 3));
    return out;
}
std::string jpeg(int width, int height)
{
    std::string out;
    const auto rgb = gradient(width, height);
    require(stbi_write_jpg_to_func(append, &out, width, height, 3, rgb.data(), 90));
    return out;
}
} // namespace
int main()
{
    // probe reads the real format and size; anything else is not an image.
    const auto big = probe(png(300, 400));
    require(big && big->width == 300 && big->height == 400);
    const auto photo = probe(jpeg(640, 480));
    require(photo && photo->width == 640 && photo->height == 480);
    require(!probe("not an image"));
    require(!probe(""));
    require(!probe(png(300, 400).substr(0, 20))); // truncated header

    // smallPng keeps the aspect ratio, never enlarges, and returns a PNG.
    const auto shrunk = smallPng(jpeg(640, 480), 160);
    require(shrunk && shrunk->compare(1, 3, "PNG") == 0);
    const auto shrunkInfo = probe(*shrunk);
    require(shrunkInfo && shrunkInfo->width == 160 && shrunkInfo->height == 120);
    const auto kept = probe(*smallPng(png(300, 400), 480));
    require(kept && kept->width == 300 && kept->height == 400);
    const auto tall = probe(*smallPng(png(428, 612), 480));
    require(tall && tall->height == 480 && tall->width >= 335 && tall->width <= 337);
    require(!smallPng("garbage", 480));
    require(!smallPng(png(10, 10), 0));

    // The prompt names each garment by closed-vocabulary fields only.
    const auto prompt = buildPrompt({{"TOP", {"BLACK"}}, {"ONE_PIECE", {"RED", "WHITE"}}, {"FOOTWEAR", {}}}, false);
    require(prompt.find("image 2 is a black top garment") != std::string::npos);
    require(prompt.find("image 3 is a red/white one piece garment") != std::string::npos);
    require(prompt.find("image 4 is a unspecified colour footwear garment") != std::string::npos);
    require(prompt.find("abstract pattern") == std::string::npos);
    require(buildPrompt({{"TOP", {"BLACK"}}}, true).find("abstract pattern") != std::string::npos);

    // Jobs: the owner sees them, others do not; states move forward; the oldest is dropped.
    VisualizationJobs jobs;
    const auto first = jobs.submit("job-1", "alice", {"g1"}, std::nullopt);
    require(first.status == JobStatus::Pending);
    require(jobs.owned("job-1", "alice") && !jobs.owned("job-1", "bob") && !jobs.owned("nope", "alice"));
    jobs.processing("job-1");
    require(jobs.owned("job-1", "alice")->status == JobStatus::Processing);
    jobs.ready("job-1", "PNGDATA");
    require(jobs.owned("job-1", "alice")->status == JobStatus::Ready && jobs.owned("job-1", "alice")->image == "PNGDATA");
    jobs.submit("job-2", "alice", {"g1", "g2"}, std::string("rec-1"));
    jobs.failed("job-2", "CONTENT_FLAGGED");
    const auto failed = jobs.owned("job-2", "alice");
    require(failed->status == JobStatus::Failed && failed->error == "CONTENT_FLAGGED" && failed->recommendationId == "rec-1");
    for (size_t i = 0; i < VisualizationJobs::kMaxJobs; ++i)
        jobs.submit("extra-" + std::to_string(i), "alice", {"g1"}, std::nullopt);
    require(!jobs.owned("job-1", "alice")); // dropped: only the newest kMaxJobs stay
    require(jobs.owned("extra-" + std::to_string(VisualizationJobs::kMaxJobs - 1), "alice").has_value());

    std::cout << "visualization tests passed\n";
}
