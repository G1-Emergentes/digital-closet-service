#include "VisualizationController.h"
#include "../../garment/infrastructure/SupabaseGarmentRepository.h"
#include "../../garment/infrastructure/SupabaseIdentityProvider.h"
#include "../../garment/infrastructure/SupabaseImageSigner.h"
#include "../../shared/infrastructure/SupabaseClient.h"
#include "../../shared/interfaces/HttpSupport.h"
#include "../application/VisualizationJobs.h"
#include "../domain/ImageTools.h"
#include "../infrastructure/CloudflareImageGenerator.h"
#include "../infrastructure/HttpFetch.h"
#include <algorithm>
#include <regex>
#include <set>
using namespace drogon;
namespace mirage::visualization
{
namespace
{
using Callback = http::Callback;
constexpr size_t kMaxPhotoBytes = 8 * 1024 * 1024; // same limit as the avatar photo
constexpr size_t kMaxGarments = 3; // Cloudflare takes 4 reference images: the person plus three garments
constexpr int kMaxSide = 480; // every input image must end up smaller than 512x512
constexpr int kLinkSeconds = 300;
constexpr const char *kPhotoRule =
    "person_photo debe ser una imagen JPEG o PNG en base64 (máx. 8 MiB, mínimo 256 px).";

const garment::SupabaseGarmentRepository repository;
const garment::SupabaseImageSigner signer;
const garment::SupabaseIdentityProvider identities;
const CloudflareImageGenerator generator;
VisualizationJobs jobs;

const char *messageOf(const std::string &code)
{
    if (code == "GARMENT_UNAVAILABLE")
        return "Una prenda no está disponible.";
    if (code == "GARMENT_WITHOUT_IMAGE")
        return "Una prenda no tiene imagen utilizable (JPEG o PNG).";
    if (code == "PERSON_PHOTO_NOT_FOUND")
        return "El usuario no tiene foto de avatar utilizable.";
    if (code == "VISUALIZATION_NOT_FOUND")
        return "Visualización inexistente.";
    if (code == "VISUALIZATION_NOT_READY")
        return "La imagen aún no está lista.";
    return nullptr; // the shared defaults cover the rest
}
// The reason of a rejected request goes to the server log; it never includes the token or the photo.
void reject(const Callback &callback, int status, const char *code, const char *message = nullptr)
{
    if (!message)
        message = messageOf(code);
    if (status < 500)
        LOG_WARN << "visualization rejected " << status << " " << code << (message ? std::string(": ") + message : "");
    http::error(callback, static_cast<HttpStatusCode>(status), code, message);
}
const char *statusName(JobStatus status)
{
    switch (status)
    {
    case JobStatus::Pending:
        return "PENDING";
    case JobStatus::Processing:
        return "PROCESSING";
    case JobStatus::Ready:
        return "READY";
    }
    return "FAILED";
}
Json::Value toJson(const Job &job)
{
    Json::Value json;
    json["id"] = job.id;
    json["status"] = statusName(job.status);
    json["garment_ids"] = Json::Value(Json::arrayValue);
    for (const auto &id : job.garmentIds)
        json["garment_ids"].append(id);
    json["recommendation_id"] = job.recommendationId ? Json::Value(*job.recommendationId) : Json::Value();
    json["error"] = job.error.empty() ? Json::Value() : Json::Value(job.error);
    return json;
}

// The owner is never read from the request: IAM tells us who the token belongs to.
void authorize(const HttpRequestPtr &req, const Callback &callback, std::function<void(garment::GarmentAccess)> done)
{
    std::string token;
    if (!http::bearer(req, token, callback))
        return;
    identities.currentUser(token, [callback, token, done = std::move(done)](garment::IdentityResult who) {
        if (who.status != 200)
        {
            reject(callback, who.status, who.error.c_str());
            return;
        }
        done(garment::GarmentAccess{token, who.userId});
    });
}

struct Parsed
{
    std::vector<std::string> ids;
    std::optional<std::string> recommendation;
    std::optional<std::string> person; // reduced PNG of the photo sent with the request
};
// Throws std::invalid_argument with the reason. A photo sent by the client is a trust boundary:
// size, real image content and format are checked here.
Parsed parse(const Json::Value &body)
{
    const auto &ids = body["garment_ids"];
    if (!ids.isArray() || ids.empty() || ids.size() > kMaxGarments)
        throw std::invalid_argument("garment_ids debe tener entre 1 y 3 UUID.");
    Parsed parsed;
    std::set<std::string> seen;
    for (const auto &id : ids)
    {
        if (!id.isString() || !garment::isUuid(id.asString()))
            throw std::invalid_argument("Se esperaba un UUID.");
        if (!seen.insert(id.asString()).second)
            throw std::invalid_argument("garment_ids no admite repetidos.");
        parsed.ids.push_back(id.asString());
    }
    const auto &recommendation = body["recommendation_id"];
    if (!recommendation.isNull())
    {
        if (!recommendation.isString() || !garment::isUuid(recommendation.asString()))
            throw std::invalid_argument("Se esperaba un UUID.");
        parsed.recommendation = recommendation.asString();
    }
    const auto &photo = body["person_photo"];
    if (!photo.isNull())
    {
        auto text = photo.isString() ? photo.asString() : std::string();
        if (text.empty() || text.size() > kMaxPhotoBytes * 4 / 3 + 64)
            throw std::invalid_argument(kPhotoRule);
        if (const auto comma = text.rfind(','); comma != std::string::npos)
            text = text.substr(comma + 1); // tolerate a data: URL prefix
        if (text.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/=\r\n") !=
            std::string::npos)
            throw std::invalid_argument(kPhotoRule);
        const auto bytes = utils::base64Decode(text);
        const auto info = probe(bytes);
        if (!info || (std::min)(info->width, info->height) < 256 ||
            static_cast<long long>(info->width) * info->height > 20'000'000)
            throw std::invalid_argument(kPhotoRule);
        auto reduced = smallPng(bytes, kMaxSide); // also proves the whole file decodes
        if (!reduced)
            throw std::invalid_argument(kPhotoRule);
        parsed.person = std::move(*reduced);
    }
    return parsed;
}

// Everything the job needs, collected step by step while the request is still open.
struct Flow
{
    Callback callback;
    garment::GarmentAccess access;
    Parsed parsed;
    std::vector<garment::Garment> garments;
    std::vector<std::string> images; // garment photos, same order as `garments`
    std::string person; // reduced PNG
};

void submit(const std::shared_ptr<Flow> &flow)
{
    const auto id = utils::getUuid();
    const auto job = jobs.submit(id, flow->access.userId, flow->parsed.ids, flow->parsed.recommendation);
    http::reply(flow->callback, k202Accepted, toJson(job));
    jobs.processing(id);
    std::vector<PromptPiece> pieces;
    for (const auto &garment : flow->garments)
        pieces.push_back({garment::toString(garment.details().category), garment.details().colors});
    generator.generate(flow->person, flow->images, pieces, [id](GeneratedImage result) {
        if (result.ok)
            jobs.ready(id, std::move(result.bytes));
        else
        {
            LOG_WARN << "visualization job " << id << " failed: " << result.error;
            jobs.failed(id, result.error);
        }
    });
}

void loadPerson(const std::shared_ptr<Flow> &flow)
{
    // A photo sent with the request wins; otherwise the saved avatar photo from IAM.
    if (flow->parsed.person)
    {
        flow->person = *flow->parsed.person;
        submit(flow);
        return;
    }
    SupabaseClient::request(
        SupabaseTarget::Identity, drogon::Get, "/rest/v1/avatar_profiles?select=photo_path",
        Json::Value(Json::objectValue), flow->access.bearer, [flow](ApiResult row) {
            if (row.status != 200)
            {
                reject(flow->callback, 503, "SERVICE_UNAVAILABLE");
                return;
            }
            // The row is visible only to its owner (RLS in IAM).
            static const std::regex objectPath("^[A-Za-z0-9/_.-]{1,200}$");
            const auto path = row.body.isArray() && !row.body.empty() ? row.body[0].get("photo_path", "").asString()
                                                                       : std::string();
            if (path.empty() || path.find("..") != std::string::npos || !std::regex_match(path, objectPath))
            {
                reject(flow->callback, 404, "PERSON_PHOTO_NOT_FOUND");
                return;
            }
            fetch(SupabaseClient::baseUrl(SupabaseTarget::Identity) + "/storage/v1/object/mirage-avatar-photos/" + path,
                  {{"apikey", SupabaseClient::apiKey(SupabaseTarget::Identity)},
                   {"Authorization", flow->access.bearer}},
                  [flow](int status, std::string bytes) {
                      if (status == 404)
                      {
                          reject(flow->callback, 404, "PERSON_PHOTO_NOT_FOUND");
                          return;
                      }
                      if (status != 200)
                      {
                          reject(flow->callback, 503, "SERVICE_UNAVAILABLE");
                          return;
                      }
                      auto reduced = smallPng(bytes, kMaxSide);
                      if (!reduced)
                      {
                          reject(flow->callback, 422, "PERSON_PHOTO_NOT_FOUND");
                          return;
                      }
                      flow->person = std::move(*reduced);
                      submit(flow);
                  });
        });
}

// Garment photos through the contract itself: the image reference, then a short-lived signed URL.
void loadImages(const std::shared_ptr<Flow> &flow, size_t index)
{
    if (index == flow->garments.size())
    {
        loadPerson(flow);
        return;
    }
    const auto id = flow->garments[index].id();
    repository.imageReference(flow->access, id, [flow, index](garment::ImageReference reference) {
        if (reference.status == 404)
        {
            reject(flow->callback, 422, "GARMENT_WITHOUT_IMAGE");
            return;
        }
        if (reference.status != 200)
        {
            reject(flow->callback, 503, "SERVICE_UNAVAILABLE");
            return;
        }
        signer.sign(flow->access, reference.path, kLinkSeconds, [flow, index](garment::SignResult signed_) {
            if (signed_.status != 200)
            {
                reject(flow->callback, 503, "SERVICE_UNAVAILABLE");
                return;
            }
            fetch(signed_.url, {}, [flow, index](int status, std::string bytes) {
                if (status != 200)
                {
                    reject(flow->callback, 503, "SERVICE_UNAVAILABLE");
                    return;
                }
                if (!probe(bytes))
                {
                    reject(flow->callback, 422, "GARMENT_WITHOUT_IMAGE");
                    return;
                }
                flow->images.push_back(std::move(bytes));
                loadImages(flow, index + 1);
            });
        });
    });
}

void loadGarments(const std::shared_ptr<Flow> &flow)
{
    repository.resolve(flow->access, flow->parsed.ids, [flow](garment::ResolveResult resolved) {
        if (resolved.status != 200)
        {
            reject(flow->callback, resolved.status == 401 ? 401 : 503, resolved.status == 401 ? "UNAUTHENTICATED" : "SERVICE_UNAVAILABLE");
            return;
        }
        for (auto &entry : resolved.results)
        {
            if (entry.status == garment::ResolveStatus::NotFound)
            {
                reject(flow->callback, 404, "GARMENT_NOT_FOUND");
                return;
            }
            if (entry.status == garment::ResolveStatus::Unavailable || !entry.garment)
            {
                reject(flow->callback, 409, "GARMENT_UNAVAILABLE");
                return;
            }
            flow->garments.push_back(std::move(*entry.garment));
        }
        loadImages(flow, 0);
    });
}
} // namespace

void VisualizationController::create(const HttpRequestPtr &req, Callback &&callback)
{
    std::string token;
    if (!http::bearer(req, token, callback))
        return;
    // Not http::json: a photo is far bigger than its 16 KB limit (the body limit is set in main).
    const auto body = req->getJsonObject();
    if (!body || !body->isObject())
    {
        reject(callback, 400, "INVALID_ARGUMENT", "El cuerpo debe ser un objeto JSON.");
        return;
    }
    Parsed parsed;
    try
    {
        parsed = parse(*body);
    }
    catch (const std::invalid_argument &e)
    {
        reject(callback, 400, "INVALID_ARGUMENT", e.what());
        return;
    }
    authorize(req, callback, [callback, parsed = std::move(parsed)](garment::GarmentAccess access) mutable {
        auto flow = std::make_shared<Flow>(Flow{callback, std::move(access), std::move(parsed), {}, {}, {}});
        loadGarments(flow);
    });
}

void VisualizationController::status(const HttpRequestPtr &req, Callback &&callback, std::string id)
{
    authorize(req, callback, [callback, id](garment::GarmentAccess access) {
        const auto job = garment::isUuid(id) ? jobs.owned(id, access.userId) : std::nullopt;
        if (!job)
            reject(callback, 404, "VISUALIZATION_NOT_FOUND");
        else
            http::reply(callback, k200OK, toJson(*job));
    });
}

void VisualizationController::image(const HttpRequestPtr &req, Callback &&callback, std::string id)
{
    authorize(req, callback, [callback, id](garment::GarmentAccess access) {
        const auto job = garment::isUuid(id) ? jobs.owned(id, access.userId) : std::nullopt;
        if (!job)
        {
            reject(callback, 404, "VISUALIZATION_NOT_FOUND");
            return;
        }
        if (job->status != JobStatus::Ready)
        {
            reject(callback, 409, "VISUALIZATION_NOT_READY");
            return;
        }
        auto response = HttpResponse::newHttpResponse();
        response->setBody(job->image);
        response->setContentTypeString(job->image.compare(0, 3, "\xFF\xD8\xFF") == 0 ? "image/jpeg" : "image/png");
        response->addHeader("Cache-Control", "no-store");
        callback(response);
    });
}
} // namespace mirage::visualization
