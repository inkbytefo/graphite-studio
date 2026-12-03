#pragma once

#include "core/Document.h"
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <vector>

namespace gui {

struct ViewState;

// Owns documents and their per-tab view/recovery metadata. The Workspace still
// chooses the active tab and binds its document to the canvas.
class WorkspaceTabs {
public:
    struct Tab {
        std::uint64_t id;
        std::unique_ptr<core::Document> document;
        std::unique_ptr<ViewState> view;
        std::filesystem::path checkpoint;
        std::uint64_t savedCheckpoint = 0;
        double recoveryDue = 0;
    };

    WorkspaceTabs();
    ~WorkspaceTabs();
    WorkspaceTabs(const WorkspaceTabs&) = delete;
    WorkspaceTabs& operator=(const WorkspaceTabs&) = delete;

    static constexpr std::size_t MaxTabs = 8;

    bool empty() const { return m_Tabs.empty(); }
    std::size_t size() const { return m_Tabs.size(); }
    auto begin() { return m_Tabs.begin(); }
    auto end() { return m_Tabs.end(); }
    auto begin() const { return m_Tabs.begin(); }
    auto end() const { return m_Tabs.end(); }
    bool HasRoom() const { return size() < MaxTabs; }

    Tab* Find(std::uint64_t id);
    const Tab* Find(std::uint64_t id) const;
    std::uint64_t Add(std::unique_ptr<core::Document> document, double recoveryDue);
    // Prefer the next tab, then the previous tab, or zero when the closing tab
    // is the last one. Required before erasing/unbinding the current document.
    std::uint64_t CloseNeighbor(std::uint64_t id) const;
    void Erase(std::uint64_t id);

private:
    std::vector<Tab> m_Tabs;
    std::uint64_t m_NextId = 1;
};

} // namespace gui
