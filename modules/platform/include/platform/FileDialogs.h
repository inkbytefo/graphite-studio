#pragma once
#include <string>

namespace platform {

enum class DialogMode { Open, Project, Export, Svg };
std::wstring UTF8ToWString(const std::string& text);
std::string ChooseFile(DialogMode mode, const std::string& suggested = {});

} // namespace platform
