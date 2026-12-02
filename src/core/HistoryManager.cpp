#include "core/HistoryManager.h"
#include <algorithm>
#include <unordered_set>

namespace core {

void HistoryManager::Commit(const LayerStack& stack, std::string name) {
    auto state = stack.Capture();
    if (m_Current >= 0 && m_Entries[m_Current].stack.layers == state.layers) return;
    m_Entries.erase(m_Entries.begin() + m_Current + 1, m_Entries.end());
    m_Entries.push_back({m_NextRevision++, std::move(name), std::move(state)});
    Trim();
    m_Current = static_cast<int>(m_Entries.size()) - 1;
}

bool HistoryManager::Jump(int index, LayerStack& stack) {
    if (index < 0 || index >= static_cast<int>(m_Entries.size()) || index == m_Current) return false;
    stack.Restore(m_Entries[index].stack);
    m_Current = index;
    return true;
}

std::uint64_t HistoryManager::CurrentRevision() const {
    return m_Current >= 0 ? m_Entries[m_Current].revision : 0;
}

void HistoryManager::Trim() {
    std::unordered_set<const void*> seenSurfaces;
    std::unordered_set<const void*> seenTiles;
    std::size_t total = 0;
    std::size_t keep = 0;
    for (auto it = m_Entries.rbegin(); it != m_Entries.rend() && keep < StateLimit; ++it) {
        const auto previous = total;
        for (const auto& layer : it->stack.layers) {
            for (const auto& raster : {layer.image, layer.mask}) {
                if (!raster || !seenSurfaces.insert(raster.get()).second) continue;
                for (const auto& tile : *raster)
                    if (seenTiles.insert(tile.get()).second) total += tile->size();
            }
        }
        if (total > ByteLimit && keep > 0) {
            total = previous;
            break;
        }
        ++keep;
    }
    m_RetainedBytes = total;
    m_Entries.erase(m_Entries.begin(), m_Entries.end() - keep);
}

} // namespace core
