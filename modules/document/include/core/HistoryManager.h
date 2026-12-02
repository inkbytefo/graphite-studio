#pragma once

#include "core/LayerStack.h"
#include <cstdint>

namespace core {

class HistoryManager {
public:
    static constexpr std::size_t ByteLimit = 256ULL * 1024 * 1024;
    static constexpr std::size_t StateLimit = 50;

    struct Entry {
        std::uint64_t revision;
        std::string name;
        LayerStackSnapshot stack;
    };

    void Suspend() { m_Suspended = true; }
    void Resume() { m_Suspended = false; }
    bool Suspended() const { return m_Suspended; }
    void Commit(const LayerStack& stack, std::string name);
    bool Jump(int index, LayerStack& stack);
    bool Undo(LayerStack& stack) { return Jump(m_Current - 1, stack); }
    bool Redo(LayerStack& stack) { return Jump(m_Current + 1, stack); }
    bool CanUndo() const { return m_Current > 0; }
    bool CanRedo() const { return m_Current + 1 < static_cast<int>(m_Entries.size()); }
    int CurrentIndex() const { return m_Current; }
    std::uint64_t CurrentRevision() const;
    const std::vector<Entry>& Entries() const { return m_Entries; }
    std::size_t RetainedBytes() const { return m_RetainedBytes; }

private:
    static std::size_t Trim(std::vector<Entry>& entries);
    std::vector<Entry> m_Entries;
    std::uint64_t m_NextRevision = 1;
    int m_Current = -1;
    std::size_t m_RetainedBytes = 0;
    bool m_Suspended = false;
};

} // namespace core
