#pragma once
#include "Graphics.h"
#include "OutputJobs.h"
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
    EditorHost(core::Document& document, render2d::Compositor& compositor, std::uint64_t id, std::uint64_t revision);
    Result Call(const std::string& tool, const Json& arguments);
    static Json Tools();

private:
    core::Document& Document() const;
    render2d::Compositor& Compositor();
    core::Document& RequireRevision(const Json& args) const;
    Json Describe() const;
    bool Edit(core::Document& doc, const Json& edit);
    bool EditPaint(core::Document& doc, const Json& edit, core::Layer& layer, const std::string& operation);
    std::filesystem::path Resolve(const Json& args, bool input) const;
    Result Preview(const Json& args);
    Result DescribeOutputJob(OutputJobs::Job& job);
    void Replace(std::unique_ptr<core::Document> document);

    Graphics m_Graphics;
    std::filesystem::path m_Workspace;
    std::unique_ptr<core::Document> m_Document;
    core::Document* m_LiveDocument = nullptr;
    render2d::Compositor* m_LiveCompositor = nullptr;
    std::uint64_t m_Id = 0;
    std::uint64_t m_Revision = 0;
    OutputJobs m_OutputJobs;
};

}
