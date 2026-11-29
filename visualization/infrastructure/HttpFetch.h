#pragma once
#include <functional>
#include <string>
#include <utility>
#include <vector>
namespace mirage::visualization
{
using Headers = std::vector<std::pair<std::string, std::string>>;
// status 0 means the file could not be fetched (bad URL, no connection or too large).
using FetchCompletion = std::function<void(int status, std::string body)>;
// GET of binary content (a signed Storage URL or an object of the IAM project).
// Only https URLs, or http to the local machine, are followed.
void fetch(const std::string &url, const Headers &headers, FetchCompletion done);
} // namespace mirage::visualization
