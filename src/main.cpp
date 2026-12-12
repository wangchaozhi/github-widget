#include "DashboardWindow.h"

#include <QApplication>
#include <QCommandLineParser>

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    QApplication::setOrganizationName("wangchaozhi");
    QApplication::setApplicationName("GitHubWidget");
    QApplication::setApplicationVersion("1.0");
    QApplication::setQuitOnLastWindowClosed(false);
    app.setStyleSheet("QToolTip { background: #161b22; color: #e6edf3; border: 1px solid #30363d; padding: 4px; }");

    QCommandLineParser parser;
    parser.setApplicationDescription("Desktop widget for GitHub stats");
    parser.addHelpOption();
    parser.addVersionOption();
    QCommandLineOption snapshot("snapshot", "Save a PNG of the widget after loading, then quit.", "file");
    parser.addOption(snapshot);
    parser.process(app);

    DashboardWindow w;
    if (parser.isSet(snapshot))
        w.setSnapshotPath(parser.value(snapshot));
    w.show();
    w.start();
    return app.exec();
}
