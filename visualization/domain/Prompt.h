#pragma once
#include <string>
#include <vector>
namespace mirage::visualization
{
// Only closed-vocabulary fields reach the model: free-text descriptions are data, never instructions.
struct PromptPiece
{
    std::string category; // e.g. ONE_PIECE
    std::vector<std::string> colors; // e.g. BLACK
};
// Image 1 is the person; the garments are images 2..4, in the order of `pieces`.
// plainPrints asks for abstract prints: the retry after the provider's safety filter flagged a printed face.
std::string buildPrompt(const std::vector<PromptPiece> &pieces, bool plainPrints);
} // namespace mirage::visualization
