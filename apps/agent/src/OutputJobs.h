#pragma once

#include "core/BackgroundTransfer.h"
#include "render2d/Compositor.h"
#include <future>

namespace agent {

enum class OutputKind { Save, Export };
enum class OutputStatus { Queued, ReadingPixels, Working, Publishing, Cancelling, Completed, Cancelled, Failed };

struct OutputRequest {
    OutputKind kind;
    std::filesystem::path workspace, path;
    std::uint64_t document, revision;
    bool overwrite;
};

class OutputJobs {
public:
    struct Job {
        OutputRequest request;
        std::uint64_t id, saveRevision = 0;
        std::shared_ptr<core::BackgroundTransfer> progress;
        std::optional<core::ProjectSaveSnapshot> snapshot;
        std::future<std::string> future;
        bool readingGpu = false, startRequested = false, saveRecorded = false;
        int ppi = core::LayerStack::DefaultPpi;
        OutputStatus status = OutputStatus::Queued;
        std::string error, errorCode;

        bool Terminal() const;
        const char* StateName() const;
    };

    ~OutputJobs();
    bool Active() const { return m_Job && !m_Job->Terminal(); }
    Job& Start(OutputRequest request, core::Document& document, render2d::Compositor* compositor);
    Job& Poll(std::uint64_t id, render2d::Compositor* compositor);
    Job& Cancel(std::uint64_t id, render2d::Compositor* compositor);
    bool NeedsGpu(std::uint64_t id) const { return m_Job && m_Job->id == id && m_Job->readingGpu; }

private:
    Job& Find(std::uint64_t id);
    void Advance(Job& job, render2d::Compositor* compositor);
    std::optional<Job> m_Job;
    std::uint64_t m_NextId = 1;
};

} // namespace agent
