#include "MainWindow.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QStyleFactory>

int main(int argc, char* argv[])
{
    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("qdeb"));
    app.setApplicationDisplayName(QStringLiteral("QDeb"));
    app.setApplicationVersion(QStringLiteral("1.0"));

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("Inspect and manage Debian package files"));
    parser.addHelpOption();
    parser.addVersionOption();
    parser.addPositionalArgument(QStringLiteral("package"),
                                 QStringLiteral("Path to a .deb package to load immediately at startup."));
    parser.process(app);

    if (QStyleFactory::keys().contains(QStringLiteral("Fusion"))) {
        app.setStyle(QStringLiteral("Fusion"));
    }

    const QStringList positionalArgs = parser.positionalArguments();
    const QString startupPackagePath = positionalArgs.isEmpty() ? QString() : positionalArgs.constFirst();

    MainWindow window(startupPackagePath);
    window.show();

    return app.exec();
}
