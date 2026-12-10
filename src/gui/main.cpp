#include "gui/DashboardWindow.hpp"

#include <QApplication>

int main(int argc, char* argv[])
{
    QApplication application(argc, argv);
    DashboardWindow window;
    window.show();
    return application.exec();
}
