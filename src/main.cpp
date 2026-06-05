#include "app/MainWindow.h"

#include <QApplication>
#include <QFile>
#include <QFont>
#include <QSurfaceFormat>

int main(int argc, char** argv)
{
    // Modern GL context for the zero-copy VideoView (and the blur shader, slice 5).
    // vsync (swap interval 1) keeps the tracked feed jitter-free.
    QSurfaceFormat fmt;
    fmt.setRenderableType(QSurfaceFormat::OpenGL);
    fmt.setProfile(QSurfaceFormat::CoreProfile);
    fmt.setVersion(3, 3);
    fmt.setSwapInterval(1);
    QSurfaceFormat::setDefaultFormat(fmt);

    QApplication app(argc, argv);

    // Identifiers used by QSettings for persistence (wired up across later slices).
    QApplication::setOrganizationName(QStringLiteral("HPB"));
    QApplication::setOrganizationDomain(QStringLiteral("hpb.local"));
    QApplication::setApplicationName(QStringLiteral("HPB"));
    QApplication::setApplicationVersion(QStringLiteral(HPB_VERSION));

    // Base UI font.
    QFont base(QStringLiteral("Segoe UI"));
    base.setPixelSize(13);
    app.setFont(base);

    // Dark theme stylesheet (compiled into the binary via app.qrc).
    QFile qss(QStringLiteral(":/theme/dark.qss"));
    if (qss.open(QIODevice::ReadOnly | QIODevice::Text))
        app.setStyleSheet(QString::fromUtf8(qss.readAll()));

    MainWindow window;
    window.resize(1180, 760);
    window.show();

    // Diagnostics: HPB_METRICS=<csv> logs per-frame telemetry (off by default).
    const QString metricsPath = qEnvironmentVariable("HPB_METRICS");
    if (!metricsPath.isEmpty())
        window.enableMetrics(metricsPath);

    // "Open with" / command-line: HPB.exe <video-file> auto-plays it.
    const QStringList args = app.arguments();
    if (args.size() > 1) {
        const QString path = args.at(1);
        if (QFile::exists(path))
            window.playFile(path);
    }

    return app.exec();
}
