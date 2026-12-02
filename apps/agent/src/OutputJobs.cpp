#include "OutputJobs.h"
#include "EditorContract.h"
#include <algorithm>
#include <chrono>

namespace agent {
namespace fs = std::filesystem;
namespace {

void ValidateTarget(const OutputRequest& request) {
    const auto actual = fs::weakly_canonical(request.path);
    const auto scoped = actual.lexically_relative(request.workspace);
    if (actual != request.path || scoped.empty() || scoped == "." || *scoped.begin() == ".." ||
        !fs::is_directory(actual.parent_path()) || (fs::exists(actual) && !fs::is_regular_file(actual)))
        throw std::runtime_error("Output path changed or is outside the workspace.");
}

core::TransferCallback SafeProgress(OutputRequest request, std::shared_ptr<core::BackgroundTransfer> state, int floor) {
    return [request = std::move(request), state = std::move(state), floor](core::TransferProgress event) {
        if (event.publishing || event.percent == 0) ValidateTarget(request);
        event.percent = std::max(event.percent, floor);
        return state->Checkpoint(event);
    };
}

void Fail(OutputJobs::Job& job, std::string error, std::string code) {
    job.error = std::move(error);
    job.errorCode = std::move(code);
    job.status = OutputStatus::Failed;
}
} // namespace

bool OutputJobs::Job::Terminal() const {
    return status == OutputStatus::Completed || status == OutputStatus::Cancelled || status == OutputStatus::Failed;
}

const char* OutputJobs::Job::StateName() const {
    using enum OutputStatus;
    switch (status) {
    case Queued: return "queued";
    case ReadingPixels: return "reading_pixels";
    case Working: return "working";
    case Publishing: return "publishing";
    case Cancelling: return "cancelling";
    case Completed: return "completed";
    case Cancelled: return "cancelled";
    case Failed: return "failed";
    }
    return "failed";
}

OutputJobs::~OutputJobs() {
    // Workers own only captured data. Prevent uncommitted publication on EOF.
    if (Active()) m_Job->progress->Cancel();
}

OutputJobs::Job& OutputJobs::Find(std::uint64_t id) {
    if (!m_Job || m_Job->id != id) throw ProtocolError("output_job_not_found", "No retained output job has that ID.");
    return *m_Job;
}

OutputJobs::Job& OutputJobs::Start(OutputRequest request, core::Document& document, render2d::Compositor* compositor) {
    if (Active()) throw ProtocolError("editor_busy", "An output job is already active. Poll or cancel it first.");
    Job output{std::move(request), m_NextId, 0, std::make_shared<core::BackgroundTransfer>()};
    if (output.request.kind == OutputKind::Save) {
        output.snapshot = document.CaptureSaveSnapshot();
        output.saveRevision = output.snapshot->revision;
    } else {
        const auto bounds = document.layers.CanvasBounds();
        if (!compositor || !compositor->BeginAsyncPreview(document.layers, std::max(bounds.w, bounds.h)))
            throw ProtocolError("render_error", !compositor || compositor->Error().empty() ? "Could not read export pixels."
                : std::string(compositor->Error()));
        output.readingGpu = true;
        output.ppi = document.layers.ResolutionPpi();
    }
    ++m_NextId;
    return m_Job.emplace(std::move(output));
}

OutputJobs::Job& OutputJobs::Poll(std::uint64_t id, render2d::Compositor* compositor) {
    auto& job = Find(id);
    job.startRequested = true;
    Advance(job, compositor);
    return job;
}

OutputJobs::Job& OutputJobs::Cancel(std::uint64_t id, render2d::Compositor* compositor) {
    auto& job = Find(id);
    if (!job.Terminal()) job.progress->Cancel();
    Advance(job, compositor);
    return job;
}

void OutputJobs::Advance(Job& job, render2d::Compositor* compositor) {
    if (job.Terminal()) return;
    using enum core::TransferPhase;
    try {
        const auto phase = job.progress->phase.load();
        if (job.readingGpu) {
            if (phase == Cancelling) compositor->CancelAsyncPreview();
            else if (!job.startRequested) return;
            auto preview = compositor->PollAsyncPreview();
            if (compositor->AsyncPreviewPending()) {
                if (phase != Cancelling) job.progress->percent.store(10);
                job.status = phase == Cancelling ? OutputStatus::Cancelling : OutputStatus::ReadingPixels;
                return;
            }
            job.readingGpu = false;
            if (phase == Cancelling) {
                job.status = OutputStatus::Cancelled;
                return;
            }
            if (!preview) {
                Fail(job, compositor->Error().empty() ? "Could not read export pixels." : std::string(compositor->Error()), "render_error");
                return;
            }
            ValidateTarget(job.request);
            job.future = std::async(std::launch::async, [pixels = std::move(*preview), ppi = job.ppi,
                request = job.request, progress = job.progress]() mutable {
                std::string error;
                ValidateTarget(request);
                const auto callback = SafeProgress(request, progress, 10);
                if (!render2d::WriteCompositeFile(std::move(pixels), ppi, request.path, error, request.overwrite, callback)
                    && error.empty()) error = "Could not export image.";
                return error;
            });
        } else if (job.snapshot) {
            if (phase == Cancelling) {
                job.snapshot.reset();
                job.status = OutputStatus::Cancelled;
                return;
            }
            if (!job.startRequested) return;
            ValidateTarget(job.request);
            auto snapshot = std::move(*job.snapshot);
            job.snapshot.reset();
            job.future = std::async(std::launch::async, [snapshot = std::move(snapshot),
                request = job.request, progress = job.progress] {
                std::string error;
                const auto callback = SafeProgress(request, progress, 0);
                if (!core::Document::WriteSnapshot(snapshot, request.path, error, request.overwrite, callback)
                    && error.empty()) error = "Could not save project.";
                return error;
            });
        }
        if (job.future.wait_for(std::chrono::milliseconds(0)) == std::future_status::ready) {
            auto error = job.future.get();
            if (error.empty()) {
                job.progress->percent.store(100);
                job.status = OutputStatus::Completed;
            } else if (job.progress->phase.load() == Cancelling) job.status = OutputStatus::Cancelled;
            else Fail(job, std::move(error), "io_error");
            return;
        }
        switch (job.progress->phase.load()) {
        case Working: job.status = OutputStatus::Working; break;
        case Publishing: job.status = OutputStatus::Publishing; break;
        case Cancelling: job.status = OutputStatus::Cancelling; break;
        }
    } catch (const std::exception& error) {
        Fail(job, error.what(), "io_error");
    }
}

} // namespace agent
