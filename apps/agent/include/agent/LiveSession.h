#pragma once
#include "render2d/Compositor.h"
#include <array>

namespace agent {

class LiveSession {
public:
    struct ReviewImage {
        std::uint64_t texture = 0;
        int width = 0, height = 0;
    };
    struct Review {
        std::string label;
        ReviewImage before, after;
        bool stale = false;
        std::size_t operations = 0;
    };

    explicit LiveSession(const std::filesystem::path& path);
    ~LiveSession();
    LiveSession(const LiveSession&) = delete;
    LiveSession& operator=(const LiveSession&) = delete;
    void Tick(core::Document* document, std::uint64_t tab, render2d::Compositor& compositor,
              bool stable, bool canApprove);
    const Review* Pending() const;
    void Decide(bool apply);
    std::string TakeStatus();

private:
    struct State;
    std::unique_ptr<State> m_State;
};

} // namespace agent
