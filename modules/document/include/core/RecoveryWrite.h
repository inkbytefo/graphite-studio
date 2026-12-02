#pragma once

#include "core/BackgroundTransfer.h"
#include "core/Document.h"
#include "core/StagedFile.h"
#include <future>

namespace core {

// Serialize on a worker, but never make a checkpoint discoverable until the
// owner thread confirms the originating tab still needs it.
class RecoveryWrite {
public:
    enum class Result { Pending, Published, Discarded, Failed };

    RecoveryWrite(const std::filesystem::path& checkpoint, ProjectSaveSnapshot snapshot);
    ~RecoveryWrite();
    void Cancel();
    Result Poll(bool stillNeeded, std::string& error);

private:
    std::shared_ptr<StagedFile> m_Staging;
    std::shared_ptr<BackgroundTransfer> m_Control;
    std::future<std::string> m_Future;
    Result m_Result = Result::Pending;
    bool m_Discard = false;
};

} // namespace core
