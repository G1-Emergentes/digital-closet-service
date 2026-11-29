#include "Prompt.h"
#include <algorithm>
#include <cctype>
namespace mirage::visualization
{
namespace
{
std::string lower(std::string text, bool underscoreToSpace)
{
    for (auto &c : text)
        c = (underscoreToSpace && c == '_') ? ' ' : static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return text;
}
} // namespace
std::string buildPrompt(const std::vector<PromptPiece> &pieces, bool plainPrints)
{
    std::string lines;
    for (size_t i = 0; i < pieces.size(); ++i)
    {
        std::string colours;
        for (const auto &color : pieces[i].colors)
            colours += (colours.empty() ? "" : "/") + lower(color, false);
        if (colours.empty())
            colours = "unspecified colour";
        lines += (i ? "; " : "") + std::string("image ") + std::to_string(i + 2) + " is a " + colours +
                 " " + lower(pieces[i].category, true) + " garment";
    }
    std::string prompt =
        "The person from image 1 is now wearing the garments shown in the other images (" + lines +
        "). Keep the exact face, identity, hairstyle, skin tone, body proportions and pose of image 1, "
        "and the same plain background. Change only the clothing items shown in the other images and "
        "keep every other item from image 1 as it is. Reproduce each garment's colors, design and "
        "texture faithfully, with realistic fabric folds and lighting, full body in frame.";
    if (plainPrints)
        prompt += " Render any printed graphic, photo, text or logo on the garments as a simple "
                  "abstract pattern: never draw faces or readable text.";
    return prompt;
}
} // namespace mirage::visualization
