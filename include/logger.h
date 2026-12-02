#include <cstdlib>
#include <filesystem>
#include <string>

namespace fs = std::filesystem;

fs::path get_save_dir(const char* company_name, const char* game_name) {
    fs::path base;

#ifdef _WIN32
    if (const char* appdata = std::getenv("APPDATA"); appdata && *appdata) {
        base = fs::path(appdata);
    } else if (const char* userprofile = std::getenv("USERPROFILE"); userprofile && *userprofile) {
        base = fs::path(userprofile) / "AppData" / "Roaming";
    } else {
        base = fs::current_path();
    }
#else
    if (const char* home = std::getenv("HOME"); home && *home) {
        base = fs::path(home) / ".local" / "share";
    } else if (const char* xdg_data = std::getenv("XDG_DATA_HOME"); xdg_data && *xdg_data) {
        base = fs::path(xdg_data);
    } else {
        base = fs::current_path();
    }
#endif

    fs::path dir = base / company_name / game_name;
    std::error_code ec;
    fs::create_directories(dir, ec);
    return dir;
}