#pragma once
#include <drogon/HttpController.h>
namespace mirage::visualization
{
// Puts 1-3 of the caller's garments on the caller's own photo. The request is accepted at once
// (202) and the picture is generated in the background; the client polls the job.
class VisualizationController : public drogon::HttpController<VisualizationController>
{
  public:
    METHOD_LIST_BEGIN
    ADD_METHOD_TO(VisualizationController::create, "/api/v1/outfit-visualizations", drogon::Post);
    ADD_METHOD_TO(VisualizationController::status, "/api/v1/outfit-visualizations/{1}", drogon::Get);
    ADD_METHOD_TO(VisualizationController::image, "/api/v1/outfit-visualizations/{1}/image", drogon::Get);
    METHOD_LIST_END
    using Callback = std::function<void(const drogon::HttpResponsePtr &)>;
    void create(const drogon::HttpRequestPtr &, Callback &&);
    void status(const drogon::HttpRequestPtr &, Callback &&, std::string id);
    void image(const drogon::HttpRequestPtr &, Callback &&, std::string id);
};
} // namespace mirage::visualization
