#include "gui/DashboardWindow.hpp"

#include <QApplication>
#include <QListWidget>
#include <QStackedWidget>
#include <QTableWidget>
#include <cassert>
#include <chrono>
#include <cstdlib>
#include <filesystem>

namespace fs = std::filesystem;

void setTestHome(const fs::path& home)
{
#ifdef _WIN32
    _putenv_s("APPDATA", (home / "AppData" / "Roaming").string().c_str());
    _putenv_s("USERPROFILE", home.string().c_str());
#else
    setenv("HOME", home.string().c_str(), 1);
#endif
}

int main(int argc, char* argv[])
{
    const auto testHome = fs::temp_directory_path() /
        ("devclean-gui-smoke-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directories(testHome);
    setTestHome(testHome);
    QApplication application(argc, argv);
    {
        DashboardWindow window;
        assert(window.windowTitle() == "DevClean Dashboard");
        assert(window.centralWidget() != nullptr);
        const auto* sidebar = window.findChild<QListWidget*>("sidebar");
        if (sidebar == nullptr || sidebar->count() != 10) return 1;
        const auto* pages = window.findChild<QStackedWidget*>();
        if (pages == nullptr || pages->count() != sidebar->count()) return 1;
        if (window.findChildren<QTableWidget*>().size() < 3) return 1;
    }
    fs::remove_all(testHome);
    return 0;
}
