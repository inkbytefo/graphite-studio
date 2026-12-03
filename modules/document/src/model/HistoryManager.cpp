#include "core/HistoryManager.h"
#include <algorithm>
#include <unordered_set>

namespace core {

void HistoryManager::Commit(const LayerStack& stack, std::string name) {
    if (m_Suspended) return;
    auto state = stack.Capture();
    if (m_Current >= 0 && m_Entries[m_Current].stack.layers == state.layers &&
        m_Entries[m_Current].stack.resolutionPpi == state.resolutionPpi &&
        m_Entries[m_Current].stack.crop == state.crop) return;
    std::vector<Entry> entries(m_Entries.begin(), m_Entries.begin() + m_Current + 1);
    entries.push_back({m_NextRevision, std::move(name), std::move(state)});
    const auto retainedBytes = Trim(entries);
    m_Entries.swap(entries);
    m_RetainedBytes = retainedBytes;
    ++m_NextRevision;
    m_Current = static_cast<int>(m_Entries.size()) - 1;
}

bool HistoryManager::Jump(int index, LayerStack& stack) {
    if (m_Suspended || index < 0 || index >= static_cast<int>(m_Entries.size()) || index == m_Current) return false;
    stack.Restore(m_Entries[index].stack);
    m_Current = index;
    return true;
}

std::uint64_t HistoryManager::CurrentRevision() const {
    return m_Current >= 0 ? m_Entries[m_Current].revision : 0;
}

std::size_t HistoryManager::Trim(std::vector<Entry>& entries) {
    std::unordered_set<const void*> seenSurfaces;
    std::unordered_set<const void*> seenTiles;
    std::unordered_set<const void*> seenVectors;
    std::size_t total = 0;
    std::size_t keep = 0;
    for (auto it = entries.rbegin(); it != entries.rend() && keep < StateLimit; ++it) {
        const auto previous = total;
        for (const auto& layer : it->stack.layers) {
            if (layer.props.vectors && seenVectors.insert(layer.props.vectors.get()).second)
                total += VectorBytes(*layer.props.vectors);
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
    entries.erase(entries.begin(), entries.end() - keep);
    return total;
}

} // namespace core
