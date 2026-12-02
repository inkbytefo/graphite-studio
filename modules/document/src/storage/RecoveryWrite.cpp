#include "core/RecoveryWrite.h"
#include <chrono>

namespace core {

RecoveryWrite::RecoveryWrite(const std::filesystem::path& checkpoint, ProjectSaveSnapshot snapshot)
    : m_Staging(std::make_shared<StagedFile>(checkpoint)), m_Control(std::make_shared<BackgroundTransfer>()) {
    m_Future = std::async(std::launch::async, [snapshot = std::move(snapshot),
        staging = m_Staging, control = m_Control] {
        std::string error;
        if (!Document::WriteSnapshot(snapshot, staging->Temporary(), error, false,
                [control](TransferProgress event) { return control->Checkpoint(event); }) && error.empty())
            return std::string("Could not write recovery data.");
        return error;
    });
}

RecoveryWrite::~RecoveryWrite() {
    Cancel();
    // The worker holds only immutable data and its own staging lifetime.
}

void RecoveryWrite::Cancel() {
    if (m_Result != Result::Pending) return;
    m_Discard = true;
    m_Control->Cancel();
}

RecoveryWrite::Result RecoveryWrite::Poll(bool stillNeeded, std::string& error) {
    if (m_Result != Result::Pending) return m_Result;
    if (!stillNeeded) Cancel();
    try {
        if (m_Future.wait_for(std::chrono::milliseconds(0)) != std::future_status::ready) return m_Result;
        error = m_Future.get();
        if (m_Discard) {
            error.clear();
            m_Result = Result::Discarded;
        } else if (!error.empty()) m_Result = Result::Failed;
        else {
            m_Staging->Publish(true);
            m_Result = Result::Published;
        }
    } catch (const std::exception& failure) {
        m_Result = Result::Failed;
        error = failure.what();
    }
    m_Staging.reset();
    return m_Result;
}

} // namespace core
