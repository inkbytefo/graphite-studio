#pragma once
#include "EditorHost.h"
#include <functional>
#include <string_view>

namespace agent {

class LiveTransport {
public:
    explicit LiveTransport(const std::filesystem::path& path, bool create);
    ~LiveTransport();
    LiveTransport(const LiveTransport&) = delete;
    LiveTransport& operator=(const LiveTransport&) = delete;
    void Poll(const std::function<Result(const std::string&, const Json&)>& dispatch);
    Result Call(const std::string& tool, const Json& args) const;
    static Json Tools();

private:
    std::filesystem::path m_Path;
    std::string m_Token;
    bool m_Owner;
};

} // namespace agent
