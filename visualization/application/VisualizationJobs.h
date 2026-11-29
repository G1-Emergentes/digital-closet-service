#pragma once
#include <deque>
#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <vector>
namespace mirage::visualization
{
enum class JobStatus
{
    Pending,
    Processing,
    Ready,
    Failed
};
struct Job
{
    std::string id, owner;
    JobStatus status = JobStatus::Pending;
    std::vector<std::string> garmentIds;
    std::optional<std::string> recommendationId;
    std::string error; // short code, empty unless Failed
    std::string image; // generated picture, only when Ready
};
// shortcut: jobs live in memory and the oldest of kMaxJobs is dropped; they are lost on restart.
// Persist them if a look must survive a restart. Thread-safe: callbacks run on several loops.
class VisualizationJobs
{
  public:
    static constexpr size_t kMaxJobs = 50;
    Job submit(const std::string &id, const std::string &owner, std::vector<std::string> garmentIds,
               std::optional<std::string> recommendationId);
    void processing(const std::string &id);
    void ready(const std::string &id, std::string image);
    void failed(const std::string &id, const std::string &code);
    // Someone else's job looks like a missing one.
    std::optional<Job> owned(const std::string &id, const std::string &owner) const;

  private:
    mutable std::mutex mutex_;
    std::map<std::string, Job> jobs_;
    std::deque<std::string> order_;
};
} // namespace mirage::visualization
