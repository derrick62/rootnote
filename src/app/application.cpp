#include "app/application.h"

#include "ui/main_window.h"

namespace Rootnote {

Application::Application(int &argc, char **argv)
    : QApplication(argc, argv)
{
    setApplicationName(QStringLiteral("Rootnote"));
    setApplicationDisplayName(QStringLiteral("Rootnote Player"));
    setOrganizationName(QStringLiteral("Rootnote"));
    setApplicationVersion(QStringLiteral("0.1.0"));
}

int Application::run()
{
    MainWindow window;
    QStringList paths;
    for (int index = 1; index < arguments().size(); ++index) paths.push_back(arguments().at(index));
    window.openPaths(paths);
    window.show();
    return exec();
}

} // namespace Rootnote
