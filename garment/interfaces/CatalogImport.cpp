#include "CatalogImport.h"
#include "../domain/model/Garment.h"
#include "../infrastructure/GarmentJsonMapper.h"
#include "../infrastructure/SupabaseIdentityProvider.h"
#include "../../shared/infrastructure/SupabaseClient.h"
#include "../../shared/interfaces/HttpSupport.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <memory>
#include <openssl/crypto.h>
#include <openssl/sha.h>
#include <regex>

using namespace drogon;

namespace mirage::garment
{
namespace
{
using http::Callback;
using Completion = std::function<void(ApiResult)>;

std::string config(const char *key, const char *fallback = "")
{
#ifdef _WIN32
    char *value = nullptr;
    std::size_t size = 0;
    if (_dupenv_s(&value, &size, key) != 0)
        return fallback;
    const std::unique_ptr<char, decltype(&std::free)> owned(value, &std::free);
#else
    const auto value = std::getenv(key);
#endif
    return value && *value ? value : fallback;
}
std::string lower(std::string value)
{
    std::transform(value.begin(), value.end(), value.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return value;
}
std::string garmentId(const std::string &user, const std::string &source, const std::string &kind)
{
    const auto input = "mirage.catalog-import/" + lower(user) + "/" + kind + "/" + lower(source);
    unsigned char hash[SHA256_DIGEST_LENGTH];
    SHA256(reinterpret_cast<const unsigned char *>(input.data()), input.size(), hash);
    hash[6] = static_cast<unsigned char>((hash[6] & 0x0f) | 0x80);
    hash[8] = static_cast<unsigned char>((hash[8] & 0x3f) | 0x80);
    static constexpr char digits[] = "0123456789abcdef";
    std::string id;
    for (int i = 0; i < 16; ++i)
    {
        if (i == 4 || i == 6 || i == 8 || i == 10)
            id += '-';
        id += digits[hash[i] >> 4];
        id += digits[hash[i] & 15];
    }
    return id;
}

void rpc(const Json::Value &params, Completion done)
{
    SupabaseClient::request(SupabaseTarget::Wardrobe, Post,
        "/rest/v1/rpc/mirage_import_catalog_garment", params, "", std::move(done));
}

void sendId(const Callback &done, const std::string &id)
{
    Json::Value result;
    result["garment_id"] = id;
    http::reply(done, k200OK, result);
}

void uploadPhoto(const std::string &path, std::string bytes, const char *contentType,
                 std::function<void(bool)> done)
{
    const auto origin = SupabaseClient::baseUrl(SupabaseTarget::Wardrobe);
    const auto key = SupabaseClient::apiKey(SupabaseTarget::Wardrobe);
    if (origin.empty() || key.empty())
        return done(false);
    auto client = HttpClient::newHttpClient(origin, nullptr, false, true);
    auto request = HttpRequest::newHttpRequest();
    request->setMethod(Post);
    request->setPath("/storage/v1/object/garment-images/" + path);
    request->setContentTypeString(contentType);
    request->addHeader("apikey", key);
    request->addHeader("x-upsert", "false");
    request->setBody(std::move(bytes));
    client->sendRequest(request, [client, done = std::move(done)](ReqResult status, const HttpResponsePtr &res) {
        if (status != ReqResult::Ok || !res)
            return done(false);
        const auto code = res->statusCode();
        if (code >= 200 && code < 300)
            return done(true);
        const auto body = res->getJsonObject();
        // Storage can return either its legacy wrapped HTTP 400 or HTTP 409.
        const auto duplicate = body && body->isObject() &&
            ((*body)["error"] == Json::Value("Duplicate") ||
             (*body)["code"] == Json::Value("ResourceAlreadyExists"));
        done((code == 400 || code == 409) && duplicate);
    }, 6.0);
}
void copyPhoto(const std::string &url, const std::string &object, std::function<void(bool)> done)
{
    auto origin = config("CATALOG_IMAGE_ORIGIN", "https://images.unsplash.com");
    const auto storage = config("STORE_CATALOG_STORAGE_URL", "");
    const auto prefix = storage + "/storage/v1/object/public/catalog-images/";
    static const std::regex catalogObject(
        "[a-f0-9]{8}(-[a-f0-9]{4}){3}-[a-f0-9]{12}/[a-f0-9]{64}\\.(jpg|png)");
    if (!storage.empty() && url.rfind(prefix, 0) == 0 &&
        std::regex_match(url.substr(prefix.size()), catalogObject))
        origin = storage;
    static const std::regex host(R"(https://[A-Za-z0-9.-]+(:[0-9]{1,5})?)");
    if (!std::regex_match(origin, host) || url.rfind(origin + "/", 0) != 0 ||
        url.find_first_of("#\\ \r\n\t") != std::string::npos)
        return done(false);
    auto client = HttpClient::newHttpClient(origin, nullptr, false, true);
    auto req = HttpRequest::newHttpRequest();
    req->setPathEncode(false);
    req->setPath(url.substr(origin.size()));
    client->sendRequest(req, [client, object, done = std::move(done)](
        ReqResult status, const HttpResponsePtr &res) {
        if (status != ReqResult::Ok || !res || res->statusCode() != 200)
            return done(false);
        const auto bytes = res->body();
        if (bytes.size() < 8 || bytes.size() > 5 * 1024 * 1024)
            return done(false);
        const bool png = bytes.substr(0, 8) == std::string_view("\x89PNG\r\n\x1a\n", 8);
        const bool jpg = bytes.substr(0, 3) == std::string_view("\xff\xd8\xff", 3);
        if (!png && !jpg)
            return done(false);
        uploadPhoto(object, std::string(bytes), png ? "image/png" : "image/jpeg", std::move(done));
    }, 6.0);
}

void importForUser(const Json::Value &input, const std::string &user, const Callback &done)
{
    const auto &item = input["item"];
    const auto source = input.get("source_id", "").asString();
    const auto itemId = item.get("id", "").asString();
    const auto kind = input.get("kind", "").asString();
    if (!isUuid(source) || !isUuid(itemId) ||
        (kind != "ACQUISITION" && kind != "EXHIBITION"))
        throw std::invalid_argument("Invalid catalog reference.");
    const auto id = garmentId(user, source, kind);
    Json::Value draft;
    draft["name"] = item["name"];
    draft["description"] = item["description"];
    draft["category"] = item["category"];
    draft["colors"] = Json::Value(Json::arrayValue);
    const auto color = item.get("color", "").asString();
    if (!color.empty())
        draft["colors"].append(color);
    draft["styles"] = Json::Value(Json::arrayValue);
    draft["availability"] = "AVAILABLE";
    const auto garment = Garment(id, GarmentJsonMapper::details(draft, true), std::nullopt, 0, "");
    const auto url = item.get("image_url", "").asString();
    Json::Value p;
    p["p_user_id"] = user;
    p["p_catalog_item_id"] = itemId;
    p["p_garment"] = GarmentJsonMapper::toJson(garment);
    p["p_kind"] = kind;
    p["p_has_image"] = !url.empty();
    p["p_lookup_only"] = true;
    rpc(p, [p, id, user = lower(user), url, done](ApiResult result) mutable {
        if (result.status >= 400)
            return http::error(done, k503ServiceUnavailable, "CATALOG_IMPORT_UNAVAILABLE");
        if (result.body.isObject() && result.body["garment_id"].isString() &&
            result.body["garment_id"].asString() == id)
            return sendId(done, id);
        p["p_lookup_only"] = false;
        auto finish = [p, id, done](bool copied) {
            if (!copied)
                return http::error(done, k503ServiceUnavailable, "CATALOG_IMAGE_UNAVAILABLE");
            rpc(p, [id, done](ApiResult status) {
                if (status.status >= 400 || !status.body.isObject() ||
                    !status.body["garment_id"].isString() || status.body["garment_id"].asString() != id)
                    return http::error(done, k503ServiceUnavailable, "CATALOG_IMPORT_UNAVAILABLE");
                sendId(done, id);
            });
        };
        if (url.empty())
            return finish(true);
        copyPhoto(url, user + "/" + id + "/" + id, std::move(finish));
    });
}
}

void registerCatalogImport()
{
    app().registerHandler("/internal/catalog-import", [](const HttpRequestPtr &req, Callback &&done) {
        const auto key = config("STORE_CLOSET_IMPORT_KEY");
        const auto supplied = req->getHeader("x-mirage-catalog-key");
        if (key.size() != 64 || supplied.size() != key.size() ||
            CRYPTO_memcmp(key.data(), supplied.data(), key.size()) != 0)
            return http::error(done, k404NotFound, "NOT_FOUND");
        std::string token;
        Json::Value input;
        if (!http::bearer(req, token, done) || !http::json(req, input, done))
            return;
        const SupabaseIdentityProvider identities;
        identities.currentUser(token, [done, input](IdentityResult identity) {
            if (identity.status != 200)
                return http::error(done, static_cast<HttpStatusCode>(identity.status),
                                   identity.error.c_str());
            try
            {
                importForUser(input, identity.userId, done);
            }
            catch (const std::exception &)
            {
                http::error(done, k400BadRequest, "INVALID_CATALOG_ITEM");
            }
        });
    }, {Post});
}
}
