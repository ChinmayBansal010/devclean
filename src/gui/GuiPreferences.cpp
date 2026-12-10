#include "gui/GuiPreferences.hpp"

#include <QApplication>
#include <QSettings>
#include <QWidget>

namespace DevCleanGui {

namespace {
QSettings settings() { return QSettings("DevClean", "DevClean"); }
}

QString themeName() { return settings().value("theme", "System").toString(); }
int workerCount() { return settings().value("workers", 4).toInt(); }
void setThemeName(const QString& value) { QSettings values = settings(); values.setValue("theme", value); }
void setWorkerCount(int value) { QSettings values = settings(); values.setValue("workers", value); }
void restoreWindow(QWidget* window) { QSettings values = settings(); if (values.contains("geometry")) window->restoreGeometry(values.value("geometry").toByteArray()); }
void saveWindow(QWidget* window) { QSettings values = settings(); values.setValue("geometry", window->saveGeometry()); }

void applyTheme(QApplication* application)
{
    const auto theme = themeName().toLower();
    if (theme == "dark") {
        QPalette palette;
        palette.setColor(QPalette::Window, QColor("#202124")); palette.setColor(QPalette::Base, QColor("#292a2d"));
        palette.setColor(QPalette::Text, QColor("#f1f3f4")); palette.setColor(QPalette::WindowText, QColor("#f1f3f4"));
        palette.setColor(QPalette::Button, QColor("#303134")); palette.setColor(QPalette::ButtonText, QColor("#f1f3f4"));
        application->setPalette(palette);
    } else {
        application->setPalette(QPalette());
    }
}

}
