#pragma once

#include "core/TransferControl.h"
#include <atomic>

namespace core {

enum class TransferPhase { Working, Cancelling, Publishing };

// The cancel and publication transitions compete on one atomic value. Once
// publication wins, cancellation cannot undo the atomic file replacement.
struct BackgroundTransfer {
    std::atomic<TransferPhase> phase{TransferPhase::Working};
    std::atomic<int> percent{0};

    bool Checkpoint(TransferProgress event) {
        if (event.publishing) {
            auto expected = TransferPhase::Working;
            if (!phase.compare_exchange_strong(expected, TransferPhase::Publishing)) return false;
        } else if (phase.load() != TransferPhase::Working) return false;
        percent.store(event.percent);
        return true;
    }

    bool Cancel() {
        auto expected = TransferPhase::Working;
        return phase.compare_exchange_strong(expected, TransferPhase::Cancelling);
    }
};

} // namespace core
