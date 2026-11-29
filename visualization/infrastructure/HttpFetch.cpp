#include "HttpFetch.h"
#include <drogon/HttpClient.h>
#include <regex>
using namespace drogon;
namespace mirage::visualization
{
namespace
{
constexpr size_t kMaxBytes = 12 * 1024 * 1024;
} // namespace
void fetch(const std::string &url, const Headers &headers, FetchCompletion done)
{
    static const std::regex pattern(
        R"(^(https://[A-Za-z0-9.-]+(?::[0-9]+)?|http://(?:127\.0\.0\.1|localhost):[0-9]+)(/[^?#]*)?(?:\?([^#]*))?$)");
    std::smatch parts;
    if (!std::regex_match(url, parts, pattern))
    {
        done(0, {});
        return;
    }
    auto client = HttpClient::newHttpClient(parts[1].str());
    auto req = HttpRequest::newHttpRequest();
    req->setMethod(Get);
    req->setPath(parts[2].length() ? parts[2].str() : "/");
    if (parts[3].length())
    {
        const std::string query = parts[3].str();
        size_t start = 0;
        while (start <= query.size())
        {
            const auto end = query.find('&', start);
            const auto pair = query.substr(start, end == std::string::npos ? end : end - start);
            const auto equals = pair.find('=');
            if (!pair.empty())
                req->setParameter(utils::urlDecode(pair.substr(0, equals)),
                                  equals == std::string::npos ? "" : utils::urlDecode(pair.substr(equals + 1)));
            if (end == std::string::npos)
                break;
            start = end + 1;
        }
    }
    for (const auto &[name, value] : headers)
        req->addHeader(name, value);
    client->sendRequest(
        req,
        [client, done = std::move(done)](ReqResult result, const HttpResponsePtr &res) {
            if (result != ReqResult::Ok || !res || res->body().size() > kMaxBytes)
            {
                done(0, {});
                return;
            }
            done(static_cast<int>(res->statusCode()), std::string(res->body()));
        },
        60.0);
}
} // namespace mirage::visualization
