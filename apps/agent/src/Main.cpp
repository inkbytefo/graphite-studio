#include "EditorHost.h"
#include "EditorContract.h"
#include "LiveTransport.h"
#include <iostream>
#include <optional>

#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

namespace {
using agent::Json;
using agent::EditorHost;
using agent::Result;

void Send(const Json& message) {
    std::cout << message.dump(-1, ' ', false, Json::error_handler_t::replace) << '\n' << std::flush;
}

Json RpcError(Json id, int code, const std::string& message) {
    return {{"jsonrpc", "2.0"}, {"id", std::move(id)}, {"error", {{"code", code}, {"message", message}}}};
}

std::string Base64(const core::Bytes& bytes) {
    constexpr char Alphabet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string result;
    result.reserve((bytes.size() + 2) / 3 * 4);
    for (size_t i = 0; i < bytes.size(); i += 3) {
        const unsigned a = bytes[i];
        const unsigned b = i + 1 < bytes.size() ? bytes[i + 1] : 0;
        const unsigned c = i + 2 < bytes.size() ? bytes[i + 2] : 0;
        result.push_back(Alphabet[a >> 2]);
        result.push_back(Alphabet[((a & 3) << 4) | (b >> 4)]);
        result.push_back(i + 1 < bytes.size() ? Alphabet[((b & 15) << 2) | (c >> 6)] : '=');
        result.push_back(i + 2 < bytes.size() ? Alphabet[c & 63] : '=');
    }
    return result;
}

Json ToolOutput(Result result) {
    Json content = Json::array({{{"type", "text"}, {"text", result.data.dump(-1, ' ', false, Json::error_handler_t::replace)}}});
    if (!result.png.empty())
        content.push_back({{"type", "image"}, {"data", Base64(result.png)}, {"mimeType", "image/png"}});
    return {{"content", std::move(content)}, {"structuredContent", std::move(result.data)}, {"isError", false}};
}

std::optional<Json> Mcp(EditorHost* local, const agent::LiveTransport* live, const Json& request, bool& initialized) {
    if (!request.is_object()) return RpcError(nullptr, -32600, "Invalid request");
    const auto id = request.value("id", Json(nullptr));
    if (request.value("jsonrpc", "") != "2.0" || !request.contains("method") || !request["method"].is_string() ||
        (request.contains("id") && !(id.is_string() || id.is_number_integer())))
        return RpcError(nullptr, -32600, "Invalid request");
    const auto method = request["method"].get<std::string>();
    if (!request.contains("id")) return std::nullopt;
    Json result;
    const auto params = request.value("params", Json::object());
    if (!params.is_object()) return RpcError(id, -32602, "Parameters must be an object");
    if (method == "initialize") {
        const auto version = params.value("protocolVersion", "");
        if (version.empty()) return RpcError(id, -32602, "Protocol version is required");
        initialized = true;
        result = {{"protocolVersion", version == "2025-06-18" ? version : "2025-11-25"},
                  {"serverInfo", {{"name", "graphite-studio"}, {"version", "0.1.0"}}},
                  {"capabilities", {{"tools", {{"listChanged", false}}}}}};
    } else if (method == "ping") {
        result = Json::object();
    } else if (!initialized) {
        return RpcError(id, -32002, "Initialize the connection first");
    } else if (method == "tools/list") {
        result = {{"tools", live ? agent::LiveTransport::Tools() : EditorHost::Tools()}};
    } else if (method == "tools/call") {
        if (!params.contains("name") || !params["name"].is_string())
            return RpcError(id, -32602, "Tool name is required");
        try {
            const auto name = params["name"].get<std::string>();
            const auto args = params.value("arguments", Json::object());
            result = ToolOutput(live ? live->Call(name, args) : local->Call(name, args));
        } catch (const std::exception& error) {
            result = {{"content", Json::array({{{"type", "text"}, {"text", error.what()}}})},
                {"structuredContent", agent::DescribeError(error)}, {"isError", true}};
        }
    } else {
        return RpcError(id, -32601, "Unknown method");
    }
    return Json{{"jsonrpc", "2.0"}, {"id", id}, {"result", std::move(result)}};
}

Json Cli(EditorHost* local, const agent::LiveTransport* live, const Json& request) {
    const auto name = request.at("tool").get<std::string>();
    const auto args = request.value("arguments", Json::object());
    const auto result = name == "list_tools"
        ? Result{{{"tools", live ? agent::LiveTransport::Tools() : EditorHost::Tools()}}, {}}
        : (live ? live->Call(name, args) : local->Call(name, args));
    auto data = result.data;
    if (!result.png.empty()) data["image_base64"] = Base64(result.png);
    return {{"ok", true}, {"result", std::move(data)}};
}

int Run(std::string_view mode, const std::filesystem::path& workspace) {
    if (mode != "--jsonl" && mode != "--mcp" && mode != "--jsonl-live" && mode != "--mcp-live") {
        std::cerr << "Usage: graphite-agent (--jsonl|--mcp) WORKSPACE or (--jsonl-live|--mcp-live) SESSION\n";
        return 2;
    }
#ifdef _WIN32
    _setmode(_fileno(stdin), _O_BINARY);
    _setmode(_fileno(stdout), _O_BINARY);
#endif
    const bool mcp = mode == "--mcp" || mode == "--mcp-live";
    bool initialized = false;
    std::unique_ptr<EditorHost> local;
    std::unique_ptr<agent::LiveTransport> live;
    if (mode.ends_with("-live")) live = std::make_unique<agent::LiveTransport>(workspace, false);
    else local = std::make_unique<EditorHost>(workspace);
    std::string line;
    while (std::getline(std::cin, line)) {
        Json request;
        try {
            if (line.size() > 1024 * 1024) throw std::runtime_error("Request exceeds 1 MiB.");
            request = Json::parse(line);
            if (mcp) {
                if (auto response = Mcp(local.get(), live.get(), request, initialized)) Send(*response);
            } else {
                Send(Cli(local.get(), live.get(), request));
            }
        } catch (const Json::parse_error&) {
            if (mcp) Send(RpcError(nullptr, -32700, "Parse error"));
            else Send({{"ok", false}, {"error", "Invalid JSON request."}, {"error_code", "invalid_argument"}});
        } catch (const std::exception& error) {
            if (!mcp) {
                auto failure = agent::DescribeError(error);
                failure["ok"] = false;
                Send(failure);
            }
            else if (!request.is_object() || request.contains("id"))
                Send(RpcError(request.is_object() ? request.value("id", Json(nullptr)) : Json(nullptr), -32602, error.what()));
        }
    }
    return 0;
}
}

#ifdef _WIN32
int wmain(int argc, wchar_t** argv) {
#else
int main(int argc, char** argv) {
#endif
    try {
        if (argc == 3) return Run(core::PathText(std::filesystem::path(argv[1])), argv[2]);
        std::cerr << "Usage: graphite-agent (--jsonl|--mcp) WORKSPACE or (--jsonl-live|--mcp-live) SESSION\n";
        return 2;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
