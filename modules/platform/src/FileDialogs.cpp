#include "platform/FileDialogs.h"

#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#include <commdlg.h>
#include <algorithm>
#include <array>
#include <filesystem>
#endif

namespace platform {

std::wstring UTF8ToWString(const std::string& text) {
#ifdef _WIN32
    const int count = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), static_cast<int>(text.size()), nullptr, 0);
    if (count <= 0) return {};
    std::wstring result(count, L'\0');
    MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), static_cast<int>(text.size()), result.data(), count);
    return result;
#else
    return std::wstring(text.begin(), text.end());
#endif
}

std::string ChooseFile(DialogMode mode, const std::string& suggested) {
#ifdef _WIN32
    std::array<wchar_t, 32768> filename{};
    auto initial = UTF8ToWString(suggested);
    std::copy_n(initial.begin(), std::min(initial.size(), filename.size() - 1), filename.begin());
    OPENFILENAMEW dialog{};
    dialog.lStructSize = sizeof(dialog);
    dialog.hwndOwner = GetActiveWindow();
    dialog.lpstrFile = filename.data();
    dialog.nMaxFile = static_cast<DWORD>(filename.size());
    dialog.nFilterIndex = 1;
    dialog.Flags = OFN_NOCHANGEDIR | OFN_PATHMUSTEXIST;
    if (mode == DialogMode::Open) {
        dialog.Flags |= OFN_FILEMUSTEXIST;
        dialog.lpstrFilter = L"Graphite projects and images\0*.gsp;*.svg;*.png;*.jpg;*.jpeg;*.bmp;*.tga;*.psd;*.gif;*.hdr;*.pic;*.pnm\0All files\0*.*\0";
        if (!GetOpenFileNameW(&dialog)) return {};
    } else {
        // Workspace explicitly confirms replacement before starting the async write.
        dialog.lpstrDefExt = mode == DialogMode::Project ? L"gsp" : mode == DialogMode::Svg ? L"svg" : L"png";
        dialog.lpstrFilter = mode == DialogMode::Project ? L"Graphite project\0*.gsp\0" : mode == DialogMode::Svg ? L"SVG vector artwork\0*.svg\0" :
            L"PNG image\0*.png\0JPEG image\0*.jpg;*.jpeg\0BMP image\0*.bmp\0TGA image\0*.tga\0";
        if (!GetSaveFileNameW(&dialog)) return {};
    }
    const auto path = std::filesystem::path(filename.data()).u8string();
    return {path.begin(), path.end()};
#else
    (void)mode;
    (void)suggested;
    return {};
#endif
}

} // namespace platform
