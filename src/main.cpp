#include "app/appcontroller.h"

#include <QGuiApplication>
#ifdef Q_OS_WIN
#include <QScreen>
#include <QWindow>
#endif
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickImageProvider>
#include <QMutex>
#include <QUrl>
#include <QTimer>
#include <QTextStream>
#include <QStringList>

class SelectionImageProvider final : public QQuickImageProvider {
public:
    SelectionImageProvider() : QQuickImageProvider(QQuickImageProvider::Image) {}
    void publish(const QImage &screen, const QImage &selection) {
        const QMutexLocker lock(&m_mutex);
        m_screen = screen;
        m_selection = selection;
    }

    void publishSnapshot(const QImage &snapshot) {
        const QMutexLocker lock(&m_mutex);
        m_snapshot = snapshot;
    }

    QImage requestImage(const QString &id, QSize *size, const QSize &) override {
        const QMutexLocker lock(&m_mutex);
        const auto &image = id.startsWith(QStringLiteral("snapshot")) ? m_snapshot
            : id.startsWith(QStringLiteral("selection")) ? m_selection : m_screen;
        if (size) *size = image.size();
        return image;
    }

private:
    QMutex m_mutex;
    QImage m_screen;
    QImage m_selection;
    QImage m_snapshot;
};

int main(int argc, char *argv[]) {
    const QStringList arguments = [&] {
        QStringList values;
        for (int i = 1; i < argc; ++i) values << QString::fromLocal8Bit(argv[i]);
        return values;
    }();
    if (arguments.contains(QStringLiteral("--version"))) {
        QTextStream(stdout) << QStringLiteral("Alt-Trans %1\n").arg(QStringLiteral(ALTRANS_VERSION));
        return 0;
    }
    if (arguments.contains(QStringLiteral("--help")) || arguments.contains(QStringLiteral("-h"))) {
        QTextStream(stdout) << "Alt-Trans screen assistant\n"
                            << "  --background  start without showing settings\n"
                            << "  --demo        open the selection overlay\n"
                            << "  --version     print version\n";
        return 0;
    }
    // Set the desktop identity before Qt creates the Wayland/D-Bus
    // connection.  GNOME 50's GlobalShortcuts portal uses that identity to
    // authorize non-sandboxed applications.
    QCoreApplication::setApplicationName(QStringLiteral("Alt-Trans"));
    QCoreApplication::setOrganizationDomain(QStringLiteral("io.github.alttrans"));
    QGuiApplication::setDesktopFileName(QStringLiteral("io.github.alttrans"));
    qputenv("QT_WAYLAND_APP_ID", QByteArrayLiteral("io.github.alttrans"));
    QGuiApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("Alt-Trans"));
    app.setApplicationVersion(QStringLiteral(ALTRANS_VERSION));
    app.setOrganizationDomain(QStringLiteral("io.github.alttrans"));
    app.setDesktopFileName(QStringLiteral("io.github.alttrans"));

    AppController controller;
    auto *provider = new SelectionImageProvider;
    QQmlApplicationEngine engine;
    engine.addImageProvider(QStringLiteral("alttrans"), provider);
    const bool demo = arguments.contains(QStringLiteral("--demo"));
    const bool background = arguments.contains(QStringLiteral("--background")) && !demo;
    if (background) app.setQuitOnLastWindowClosed(false);
    engine.rootContext()->setContextProperty(QStringLiteral("controller"), &controller);
    engine.rootContext()->setContextProperty(QStringLiteral("launchInBackground"), background);
    QObject::connect(&controller, &AppController::imagesPublished, &engine,
                     [provider](const QImage &screen, const QImage &selection) {
        provider->publish(screen, selection);
    });
    QObject::connect(&controller, &AppController::snapshotPublished, &engine,
                     [provider](const QImage &image) { provider->publishSnapshot(image); });
    engine.load(QUrl(QStringLiteral("qrc:/qt/qml/AltTrans/Main.qml")));
    if (engine.rootObjects().isEmpty()) return 1;
#ifdef Q_OS_WIN
    if (auto *window = qobject_cast<QWindow *>(engine.rootObjects().constFirst())) {
        QObject::connect(&controller, &AppController::overlayScreenRequested, window, [window](int index) {
            const auto screens = QGuiApplication::screens();
            if (screens.isEmpty()) return;
            auto *screen = screens.at(qBound(0, index, static_cast<int>(screens.size()) - 1));
            // showFullScreen uses the window's screen, so naming the screen is enough.
            // Moving the window to its corner as well is what left it stuck there.
            window->setScreen(screen);
        });
    }
#endif
    if (demo) {
        QTimer::singleShot(400, &controller, &AppController::showOverlay);
    }
    return app.exec();
}
