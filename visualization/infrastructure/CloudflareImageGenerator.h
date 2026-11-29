#pragma once
#include "../domain/Prompt.h"
#include <functional>
#include <string>
#include <vector>
namespace mirage::visualization
{
// error is a short code: PROVIDER_NOT_CONFIGURED, PROVIDER_FAILED, CONTENT_FLAGGED or INTERNAL_ERROR.
// The provider's own message goes to the server log, never to clients.
struct GeneratedImage
{
    bool ok;
    std::string bytes, error;
};
using GenerateCompletion = std::function<void(GeneratedImage)>;
// Cloudflare Workers AI, FLUX.2 klein: the person plus up to three garments as reference images.
// Needs CF_ACCOUNT_ID and CF_API_TOKEN in the environment (read on every call).
class CloudflareImageGenerator
{
  public:
    void generate(const std::string &person, const std::vector<std::string> &garmentImages,
                  const std::vector<PromptPiece> &pieces, GenerateCompletion done) const;
};
} // namespace mirage::visualization
