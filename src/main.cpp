#include "core/Application.h"

#ifdef _WIN32
int wmain(int argc, wchar_t** argv) {
#else
int main(int argc, char** argv) {
#endif
    core::Application app;
    if (!app.Init()) return 1;
    for (int index = 1; index < argc; ++index) app.OpenAtStartup(argv[index]);
    app.Run();
    return 0;
}
