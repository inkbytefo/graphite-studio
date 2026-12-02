#include "core/Application.h"

#ifdef _WIN32
int wmain(int argc, wchar_t** argv) {
#else
int main(int argc, char** argv) {
#endif
    core::Application app;
    if (!app.Init()) return 1;
    bool enabled = false;
    for (int index = 1; index < argc; ++index) {
        const std::filesystem::path argument(argv[index]);
        if (argument == "--agent-session") {
            if (enabled || index + 1 >= argc || !app.EnableAgent(argv[++index])) return 2;
            enabled = true;
        } else {
            app.OpenAtStartup(argument);
        }
    }
    app.Run();
    return 0;
}
