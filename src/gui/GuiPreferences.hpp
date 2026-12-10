#pragma once

#include <QPalette>
#include <QString>

class QApplication;
class QWidget;

namespace DevCleanGui {

QString themeName();
int workerCount();
void setThemeName(const QString& value);
void setWorkerCount(int value);
void restoreWindow(QWidget* window);
void saveWindow(QWidget* window);
void applyTheme(QApplication* application);

}
