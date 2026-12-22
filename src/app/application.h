#pragma once

#include <QApplication>

namespace Rootnote {

class Application final : public QApplication {
public:
    Application(int &argc, char **argv);

    int run();
};

} // namespace Rootnote
