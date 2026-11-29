// Developer tool: one real Cloudflare call, to check the generator without the app or a session.
//   visualization-smoke out.png person.jpg top:polo.jpg bottom:pantalon.jpg footwear:botas.jpg
//   visualization-smoke --fetch <url> out.bin      (checks the download of a signed Storage URL)
// Needs CF_ACCOUNT_ID and CF_API_TOKEN in the environment. Not part of ctest (it uses the network).
#include "../visualization/infrastructure/CloudflareImageGenerator.h"
#include "../visualization/infrastructure/HttpFetch.h"
#include <drogon/drogon.h>
#include <fstream>
#include <iostream>
#include <sstream>
using namespace mirage::visualization;
namespace
{
std::string read(const std::string &path)
{
    std::ifstream in(path, std::ios::binary);
    std::ostringstream out;
    out << in.rdbuf();
    return out.str();
}
} // namespace
int main(int argc, char *argv[])
{
    if (argc == 4 && std::string(argv[1]) == "--fetch")
    {
        int code = 1;
        drogon::app().registerBeginningAdvice([&] {
            fetch(argv[2], {}, [&](int status, std::string body) {
                std::cout << "fetch status " << status << ", " << body.size() << " bytes\n";
                if (status == 200)
                {
                    std::ofstream(argv[3], std::ios::binary) << body;
                    code = 0;
                }
                drogon::app().quit();
            });
        });
        drogon::app().run();
        return code;
    }
    if (argc < 4)
    {
        std::cerr << "usage: visualization-smoke out.png person.jpg category:garment.jpg [...]\n";
        return 2;
    }
    const std::string output = argv[1], person = read(argv[2]);
    std::vector<std::string> images;
    std::vector<PromptPiece> pieces;
    for (int i = 3; i < argc; ++i)
    {
        const std::string arg = argv[i];
        const auto colon = arg.find(':');
        std::string category = arg.substr(0, colon);
        for (auto &c : category)
            c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        pieces.push_back({category, {}});
        images.push_back(read(arg.substr(colon + 1)));
    }
    int exitCode = 1;
    drogon::app().registerBeginningAdvice([&] {
        static const CloudflareImageGenerator generator;
        generator.generate(person, images, pieces, [&](GeneratedImage result) {
            if (result.ok)
            {
                std::ofstream(output, std::ios::binary) << result.bytes;
                std::cout << "OK: " << result.bytes.size() << " bytes -> " << output << "\n";
                exitCode = 0;
            }
            else
                std::cout << "FAILED: " << result.error << "\n";
            drogon::app().quit();
        });
    });
    drogon::app().run();
    return exitCode;
}
