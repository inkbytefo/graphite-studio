#pragma once
#include "Graphics.h"
#include <nlohmann/json.hpp>

namespace agent {

using Json = nlohmann::json;

struct Result {
    Json data;
    core::Bytes png;
};

class EditorHost {
public:
    explicit EditorHost(std::filesystem::path workspace);
    Result Call(const std::string& tool, const Json& arguments);
    static Json Tools();

private:
    core::Document& Document() const;
    core::Document& RequireRevision(const Json& args) const;
    Json Describe() const;
    bool Edit(core::Document& doc, const Json& edit);
    std::filesystem::path Resolve(const Json& args, bool input) const;
    Result Preview(const Json& args);
    void Replace(std::unique_ptr<core::Document> document);

    Graphics m_Graphics;
    std::filesystem::path m_Workspace;
    std::unique_ptr<core::Document> m_Document;
    std::uint64_t m_Id = 0;
    std::uint64_t m_Revision = 0;
};

std::string Base64(const core::Bytes& bytes);
}
