#include "CloudflareImageGenerator.h"
#include "../domain/ImageTools.h"
#include <cstdlib>
#include <drogon/HttpClient.h>
#include <memory>
#include <regex>
using namespace drogon;
namespace mirage::visualization
{
namespace
{
constexpr char kModel[] = "@cf/black-forest-labs/flux-2-klein-4b";
constexpr int kMaxSide = 480; // Cloudflare requires every input image to be smaller than 512x512
constexpr int kFlagged = 3030; // Cloudflare error code: "Your output has been flagged"

std::string environment(const char *name)
{
#ifdef _WIN32
    char *value = nullptr;
    size_t size = 0;
    if (_dupenv_s(&value, &size, name) != 0)
        return {};
    const std::string result = value ? value : "";
    std::free(value);
    return result;
#else
    const auto value = std::getenv(name);
    return value ? value : "";
#endif
}
struct State
{
    std::string token, account;
    std::vector<std::string> images; // person first, then the garments, already reduced PNGs
    std::vector<PromptPiece> pieces;
    GenerateCompletion done;
};
void field(std::string &body, const std::string &boundary, const char *name, const std::string &value)
{
    body += "--" + boundary + "\r\nContent-Disposition: form-data; name=\"" + name + "\"\r\n\r\n" + value + "\r\n";
}
std::string multipart(const std::string &boundary, const State &state, bool plainPrints)
{
    std::string body;
    field(body, boundary, "prompt", buildPrompt(state.pieces, plainPrints));
    field(body, boundary, "width", "512");
    field(body, boundary, "height", "768");
    for (size_t i = 0; i < state.images.size(); ++i)
    {
        body += "--" + boundary + "\r\nContent-Disposition: form-data; name=\"input_image_" + std::to_string(i) +
                "\"; filename=\"" + std::to_string(i) + ".png\"\r\nContent-Type: image/png\r\n\r\n" +
                state.images[i] + "\r\n";
    }
    body += "--" + boundary + "--\r\n";
    return body;
}
// The generated image is the longest string in the response; avoids guessing field names.
std::string longestString(const Json::Value &node)
{
    if (node.isString())
        return node.asString();
    std::string best;
    if (node.isObject() || node.isArray())
        for (const auto &child : node)
        {
            auto candidate = longestString(child);
            if (candidate.size() > best.size())
                best = std::move(candidate);
        }
    return best;
}
bool flagged(const HttpResponsePtr &res)
{
    const auto json = res->getJsonObject();
    if (!json || !(*json)["errors"].isArray())
        return false;
    for (const auto &error : (*json)["errors"])
        if (error.get("code", 0).asInt() == kFlagged)
            return true;
    return false;
}
void attempt(const std::shared_ptr<State> &state, bool plainPrints)
{
    auto client = HttpClient::newHttpClient("https://api.cloudflare.com");
    auto req = HttpRequest::newHttpRequest();
    req->setMethod(Post);
    req->setPath("/client/v4/accounts/" + state->account + "/ai/run/" + kModel);
    req->addHeader("Authorization", "Bearer " + state->token);
    const auto boundary = "----mirage" + utils::getUuid();
    req->setContentTypeString("multipart/form-data; boundary=" + boundary);
    req->setBody(multipart(boundary, *state, plainPrints));
    client->sendRequest(
        req,
        [client, state, plainPrints](ReqResult result, const HttpResponsePtr &res) {
            if (result != ReqResult::Ok || !res)
            {
                LOG_WARN << "cloudflare unreachable";
                state->done({false, {}, "PROVIDER_FAILED"});
                return;
            }
            if (res->statusCode() == k200OK)
            {
                const auto json = res->getJsonObject();
                auto text = json ? longestString(*json) : std::string();
                const auto comma = text.rfind(',');
                if (comma != std::string::npos)
                    text = text.substr(comma + 1); // tolerate a data: URL prefix
                auto bytes = utils::base64Decode(text);
                if (!probe(bytes))
                {
                    LOG_WARN << "cloudflare answered 200 without a usable image";
                    state->done({false, {}, "PROVIDER_FAILED"});
                    return;
                }
                state->done({true, std::move(bytes), {}});
                return;
            }
            // The reason stays in the server log; clients only see a short code.
            LOG_WARN << "cloudflare answered " << static_cast<int>(res->statusCode()) << ": "
                     << std::string(res->body().substr(0, 300));
            if (!flagged(res))
            {
                state->done({false, {}, "PROVIDER_FAILED"});
                return;
            }
            // Flagged by the safety filter (often a printed face on a band tee): retry once asking
            // for abstract prints; if that is flagged too, tell the user.
            if (plainPrints)
                state->done({false, {}, "CONTENT_FLAGGED"});
            else
                attempt(state, true);
        },
        300.0);
}
} // namespace
void CloudflareImageGenerator::generate(const std::string &person, const std::vector<std::string> &garmentImages,
                                        const std::vector<PromptPiece> &pieces, GenerateCompletion done) const
{
    static const std::regex accountId("^[A-Fa-f0-9]{32}$");
    auto state = std::make_shared<State>();
    state->token = environment("CF_API_TOKEN");
    state->account = environment("CF_ACCOUNT_ID");
    state->pieces = pieces;
    state->done = std::move(done);
    if (state->token.empty() || state->account.empty() || !std::regex_match(state->account, accountId) ||
        state->token.find_first_of(" \t\r\n\"'") != std::string::npos)
    {
        state->done({false, {}, "PROVIDER_NOT_CONFIGURED"});
        return;
    }
    // Encode once; the multipart body is rebuilt for a retry.
    std::vector<const std::string *> all{&person};
    for (const auto &image : garmentImages)
        all.push_back(&image);
    for (const auto *image : all)
    {
        auto reduced = smallPng(*image, kMaxSide);
        if (!reduced)
        {
            state->done({false, {}, "INTERNAL_ERROR"});
            return;
        }
        state->images.push_back(std::move(*reduced));
    }
    attempt(state, false);
}
} // namespace mirage::visualization
