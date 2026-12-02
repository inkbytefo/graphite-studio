#pragma once

#include <functional>
#include <stdexcept>

namespace core {

// Returning false cancels before publication. Once publication starts, it is atomic
// and cannot be interrupted by the caller. Progress is monotonic when provided.
struct TransferProgress {
    int percent;
    bool publishing = false;
};
using TransferCallback = std::function<bool(TransferProgress)>;

inline void CheckTransfer(const TransferCallback& callback, int percent, bool publishing = false) {
    if (callback && !callback({percent, publishing})) throw std::runtime_error("Operation cancelled.");
}

} // namespace core
