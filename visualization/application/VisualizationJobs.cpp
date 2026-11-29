#include "VisualizationJobs.h"
namespace mirage::visualization
{
Job VisualizationJobs::submit(const std::string &id, const std::string &owner,
                              std::vector<std::string> garmentIds,
                              std::optional<std::string> recommendationId)
{
    Job job;
    job.id = id;
    job.owner = owner;
    job.garmentIds = std::move(garmentIds);
    job.recommendationId = std::move(recommendationId);
    std::lock_guard<std::mutex> lock(mutex_);
    jobs_[id] = job;
    order_.push_back(id);
    while (order_.size() > kMaxJobs)
    {
        jobs_.erase(order_.front());
        order_.pop_front();
    }
    return job; // the 202 reply always shows the initial state, not a racing update
}
void VisualizationJobs::processing(const std::string &id)
{
    std::lock_guard<std::mutex> lock(mutex_);
    if (auto it = jobs_.find(id); it != jobs_.end())
        it->second.status = JobStatus::Processing;
}
void VisualizationJobs::ready(const std::string &id, std::string image)
{
    std::lock_guard<std::mutex> lock(mutex_);
    if (auto it = jobs_.find(id); it != jobs_.end())
    {
        it->second.image = std::move(image);
        it->second.status = JobStatus::Ready;
    }
}
void VisualizationJobs::failed(const std::string &id, const std::string &code)
{
    std::lock_guard<std::mutex> lock(mutex_);
    if (auto it = jobs_.find(id); it != jobs_.end())
    {
        it->second.error = code;
        it->second.status = JobStatus::Failed;
    }
}
std::optional<Job> VisualizationJobs::owned(const std::string &id, const std::string &owner) const
{
    std::lock_guard<std::mutex> lock(mutex_);
    const auto it = jobs_.find(id);
    if (it == jobs_.end() || it->second.owner != owner)
        return std::nullopt;
    return it->second;
}
} // namespace mirage::visualization
