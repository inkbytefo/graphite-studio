#include "gfx/Preferences.h"
#include "core/StagedFile.h"
#include <fstream>

namespace gfx {
Backend ReadPreference(const std::filesystem::path& file) {
    std::ifstream in(file);
    std::string key;
    if (!std::getline(in, key) || key.size() > 32) return Backend::Auto;
    return ParseBackend(key).value_or(Backend::Auto);
}

bool StorePreference(const std::filesystem::path& file, Backend value, std::string& error) {
    try {
        core::StagedFile stage(file);
        std::ofstream out(stage.Temporary());
        out << BackendKey(value) << '\n';
        out.close();
        if (!out) throw std::runtime_error("Could not write graphics settings.");
        stage.Publish(true);
        error.clear();
        return true;
    } catch (const std::exception& exception) {
        error = exception.what();
        return false;
    }
}
}
