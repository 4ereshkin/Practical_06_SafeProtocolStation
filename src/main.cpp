#include "mainwindow.h"
#include <QApplication>
int main(int argc, char **argv) {
    QApplication app(argc, argv);
    MainWindow window; window.show();
    const auto screenshot=qEnvironmentVariable("ONI_SCREENSHOT");
    if(!screenshot.isEmpty()) QTimer::singleShot(3000,&app,[&] {window.grab().save(screenshot); app.quit();});
    return app.exec();
}
