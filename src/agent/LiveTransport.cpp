#include "LiveTransport.h"
#include "EditorContract.h"
#include "core/StagedFile.h"
#include <chrono>
#include <fstream>
#include <random>
#include <stdexcept>
#include <thread>

namespace agent {
namespace fs = std::filesystem;
namespace {
constexpr auto Marker = "session.cbor";
constexpr std::uintmax_t MessageLimit = 8 * 1024 * 1024;

bool HexId(std::string_view id) {
    return id.size() == 32 && id.find_first_not_of("0123456789abcdef") == std::string_view::npos;
}

std::string RandomId() {
    constexpr char digits[] = "0123456789abcdef";
    std::random_device random;
    std::string id(32, '0');
    for (auto& c : id) c = digits[std::uniform_int_distribution<int>(0, 15)(random)];
    return id;
}

Json Read(const fs::path& path) {
    if (fs::symlink_status(path).type() != fs::file_type::regular || fs::file_size(path) > MessageLimit)
        throw std::runtime_error("Invalid live session message.");
    std::ifstream in(path, std::ios::binary);
    if (!in) throw std::runtime_error("Live session message unavailable.");
    return Json::from_cbor(in);
}

void Write(const fs::path& path, const Json& value) {
    core::StagedFile file(path);
    std::ofstream out;
    out.exceptions(std::ios::badbit | std::ios::failbit);
    out.open(file.Temporary(), std::ios::binary);
    const auto bytes = Json::to_cbor(value);
    out.write(reinterpret_cast<const char*>(bytes.data()), bytes.size());
    out.close();
    file.Publish(false);
}

void Remove(const fs::path& path) {
    std::error_code ignored;
    fs::remove(path, ignored);
}

std::string RequestName(const std::string& id) { return "request-" + id + ".cbor"; }
std::string ResponseName(const std::string& id) { return "response-" + id + ".cbor"; }
}

LiveTransport::LiveTransport(const fs::path& path, bool create)
    : m_Path(fs::absolute(path).lexically_normal()), m_Owner(create) {
    if (create) {
        if (!fs::create_directory(m_Path)) throw std::runtime_error("Choose a new directory for the live session.");
        try {
#ifndef _WIN32
            fs::permissions(m_Path, fs::perms::owner_all, fs::perm_options::replace);
#endif
            m_Token = RandomId();
            Write(m_Path / Marker, {{"version", 1}, {"token", m_Token}});
        } catch (...) {
            Remove(m_Path);
            throw;
        }
    } else {
        const auto data = Read(m_Path / Marker);
        m_Token = data.value("token", "");
        if (data.value("version", 0) != 1 || !HexId(m_Token))
            throw std::runtime_error("Unsupported live session.");
    }
}

LiveTransport::~LiveTransport() {
    if (!m_Owner) return;
    Remove(m_Path / Marker);
    Remove(m_Path);
}

void LiveTransport::Poll(const std::function<Result(const std::string&, const Json&)>& dispatch) {
    std::error_code error;
    for (fs::directory_iterator it(m_Path, error), last; !error && it != last; it.increment(error)) {
        const auto filename = core::PathText(it->path().filename());
        if (!filename.starts_with("request-") || !filename.ends_with(".cbor") || filename.size() != 45) continue;
        const auto id = filename.substr(8, 32);
        if (!HexId(id)) continue;
        const auto request = m_Path / RequestName(id);
        Json response;
        try {
            const auto data = Read(request);
            if (data.value("token", "") != m_Token) {
                Remove(request);
                return;
            }
            const auto result = dispatch(data.at("tool").get<std::string>(), data.at("arguments"));
            response = {{"ok", true}, {"data", result.data}, {"png", Json::binary(result.png)}};
            if (result.png.empty()) response.erase("png");
        } catch (const std::exception& failure) {
            response = DescribeError(failure);
            response["ok"] = false;
        }
        Remove(request);
        Write(m_Path / ResponseName(id), response);
        return;
    }
}

Result LiveTransport::Call(const std::string& tool, const Json& args) const {
    using namespace std::chrono_literals;
    if (!fs::is_regular_file(m_Path / Marker)) throw std::runtime_error("The desktop live session is closed.");
    const auto id = RandomId();
    const auto request = m_Path / RequestName(id);
    const auto response = m_Path / ResponseName(id);
    if (!args.is_object()) throw std::runtime_error("Tool arguments must be an object.");
    Write(request, {{"token", m_Token}, {"tool", tool}, {"arguments", args}});
    const auto deadline = std::chrono::steady_clock::now() + 25s;
    try {
        while (std::chrono::steady_clock::now() < deadline && fs::exists(m_Path / Marker)) {
            if (fs::exists(response)) {
                const auto result = Read(response);
                Remove(response);
                if (!result.value("ok", false))
                    throw ProtocolError(result.value("error_code", "execution_error"),
                        result.value("error", "Live editor request failed."), result.value("operation_index", std::size_t{}));
                core::Bytes png;
                if (result.contains("png")) png = result.at("png").get_binary();
                return {result.at("data"), std::move(png)};
            }
            std::this_thread::sleep_for(40ms);
        }
        throw std::runtime_error("No reply from the live editor. Inspect proposal status before retrying.");
    } catch (...) {
        Remove(request);
        throw;
    }
}

Json LiveTransport::Tools() {
    auto result = Json::array();
    for (auto tool : EditorHost::Tools()) {
        auto& name = tool["name"];
        if (name == "edit_document") {
            name = "propose_edit";
            tool["description"] = "Prepare a reversible edit for the person using the desktop. Returns a proposal ID. Only the desktop Approve button applies the proposal.";
        } else if (!IsInspectionTool(name.get_ref<const std::string&>())) {
            continue;
        }
        result.push_back(std::move(tool));
    }
    result.push_back({{"name", "proposal_status"}, {"description", "Look up the desktop decision for an edit proposal."},
        {"inputSchema", {{"type", "object"}, {"properties", {{"proposal_id", {{"type", "integer"}, {"minimum", 1}}}}},
            {"required", {"proposal_id"}}, {"additionalProperties", false}}}});
    return result;
}

} // namespace agent
