#include "MainWindow.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QFont>
#include <QStyleFactory>

#include <cstdio>

int main(int argc, char* argv[])
{
    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("qdeb"));
    app.setApplicationDisplayName(QStringLiteral("QDeb"));
    app.setOrganizationName(QStringLiteral("qdeb"));
    // Defined by CMake from the version in debian/changelog.
    app.setApplicationVersion(QStringLiteral(QDEB_VERSION));

    // Use the regular weight of the system UI font. Some Qt6 font configurations
    // (e.g. a desktop font entry carrying a heavy weight or a "Bold" style name)
    // made every widget render bold; only specific labels should be bold.
    QFont uiFont = app.font();
    if (uiFont.weight() > QFont::Medium || !uiFont.styleName().isEmpty()) {
        std::fprintf(stderr, "qdeb: normalizing UI font '%s' to regular weight\n",
                     qPrintable(uiFont.toString()));
        uiFont.setStyleName(QString());
        uiFont.setWeight(QFont::Normal);
        app.setFont(uiFont);
    }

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
