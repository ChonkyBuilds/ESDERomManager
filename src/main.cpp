#include "adb/AdbTypes.hpp"
#include "ui/AppStyle.hpp"
#include "ui/MainWindow.hpp"

#include <QApplication>
#include <QCommandLineParser>
#include <QIcon>
#include <QTimer>

int main(int argc, char* argv[])
{
    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("ESDERomManager"));
    QApplication::setOrganizationName(QStringLiteral("ESDERomManager"));
    QApplication::setApplicationDisplayName(QStringLiteral("ESDE ROM Manager"));
    QApplication::setApplicationVersion(QStringLiteral(APP_VERSION));
    QApplication::setWindowIcon(QIcon(QStringLiteral(":/icons/app.png")));
    QApplication::setStyle(new AppStyle);

    qRegisterMetaType<AdbDevice>();

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("Sync an ES-DE ROM library to Android devices over adb."));
    parser.addHelpOption();
    parser.addVersionOption();
    QCommandLineOption deviceOption(QStringLiteral("device"), QStringLiteral("Select the device with this adb serial at startup."),
                                    QStringLiteral("serial"));
    parser.addOption(deviceOption);
    parser.process(app);

    MainWindow window;
    window.setPreferredDevice(parser.value(deviceOption));
    window.show();
    QTimer::singleShot(0, &window, &MainWindow::startup);
    return app.exec();
}
