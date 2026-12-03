#include "gui/WorkspaceTabs.h"
#include "gui/CanvasView.h"
#include <algorithm>
#include <iterator>
#include <utility>

namespace gui {

WorkspaceTabs::WorkspaceTabs() = default;
WorkspaceTabs::~WorkspaceTabs() = default;

WorkspaceTabs::Tab* WorkspaceTabs::Find(std::uint64_t id) {
    return const_cast<Tab*>(std::as_const(*this).Find(id));
}

const WorkspaceTabs::Tab* WorkspaceTabs::Find(std::uint64_t id) const {
    const auto tab = std::ranges::find(m_Tabs, id, &Tab::id);
    return tab == m_Tabs.end() ? nullptr : &*tab;
}

std::uint64_t WorkspaceTabs::Add(std::unique_ptr<core::Document> document, double recoveryDue) {
    const auto id = m_NextId++;
    m_Tabs.push_back({id, std::move(document), std::make_unique<ViewState>(), {}, 0, recoveryDue});
    return id;
}

std::uint64_t WorkspaceTabs::CloseNeighbor(std::uint64_t id) const {
    const auto tab = std::ranges::find(m_Tabs, id, &Tab::id);
    if (tab == m_Tabs.end()) return 0;
    const auto next = std::next(tab);
    if (next != m_Tabs.end()) return next->id;
    return tab == m_Tabs.begin() ? 0 : std::prev(tab)->id;
}

void WorkspaceTabs::Erase(std::uint64_t id) {
    const auto tab = std::ranges::find(m_Tabs, id, &Tab::id);
    if (tab != m_Tabs.end()) m_Tabs.erase(tab);
}

} // namespace gui
