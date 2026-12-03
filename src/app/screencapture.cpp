#include "app/screencapture.h"

#include <QGuiApplication>
#include <QPixmap>
#include <QScreen>
#ifndef Q_OS_WIN
#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusObjectPath>
#include <QPointer>
#include <QUrl>
#include <QUuid>
#include <QVariantMap>
#include <utility>

namespace {
class PortalScreenshotReceiver final : public QObject {
    Q_OBJECT
public:
    explicit PortalScreenshotReceiver(QObject *parent) : QObject(parent) {}

    std::function<void(QImage)> callback;
    void complete(QImage image) {
        auto finished = std::exchange(callback, {});
        deleteLater();
        if (finished) finished(std::move(image));
    }

public slots:
    void onResponse(uint response, const QVariantMap &results) {
        const auto uri = results.value(QStringLiteral("uri")).toString();
        complete(response == 0 ? QImage(QUrl(uri).toLocalFile()) : QImage{});
    }
};
}

#endif

QImage ScreenCapture::captureScreen(int screenIndex) {
    const auto screens = QGuiApplication::screens();
    if (screens.isEmpty()) return {};
    const int index = qBound(0, screenIndex, static_cast<int>(screens.size()) - 1);
    return screens.at(index)->grabWindow(0).toImage();
}

QImage ScreenCapture::crop(const QImage &image, const QRect &rect) {
    if (image.isNull()) return {};
    return image.copy(rect.intersected(image.rect()));
}

void ScreenCapture::captureViaPortal(QObject *context, std::function<void(QImage)> callback) {
#ifdef Q_OS_WIN
    Q_UNUSED(context);
    callback({});
#else
    QDBusInterface portal(QStringLiteral("org.freedesktop.portal.Desktop"),
                          QStringLiteral("/org/freedesktop/portal/desktop"),
                          QStringLiteral("org.freedesktop.portal.Screenshot"),
                          QDBusConnection::sessionBus());
    if (!portal.isValid()) { callback({}); return; }
    const auto handleToken = QStringLiteral("alttrans_shot_%1").arg(QUuid::createUuid().toString(QUuid::Id128));
    const QVariantMap options{{QStringLiteral("interactive"), false},
                              {QStringLiteral("handle_token"), handleToken}};
    auto bus = QDBusConnection::sessionBus();
    auto sender = bus.baseService().mid(1).replace(QLatin1Char('.'), QLatin1Char('_'));
    const auto requestPath = QStringLiteral("/org/freedesktop/portal/desktop/request/%1/%2").arg(sender, handleToken);
    auto *receiver = new PortalScreenshotReceiver(context);
    receiver->callback = std::move(callback);
    // Subscribe to our own request before sending it, including fast failures.
    if (!bus.connect(QStringLiteral("org.freedesktop.portal.Desktop"), requestPath,
                     QStringLiteral("org.freedesktop.portal.Request"), QStringLiteral("Response"),
                     receiver, SLOT(onResponse(uint,QVariantMap)))) {
        receiver->complete({});
        return;
    }
    QPointer<PortalScreenshotReceiver> receiverGuard(receiver);
    auto *watcher = new QDBusPendingCallWatcher(portal.asyncCall(QStringLiteral("Screenshot"), QString(), options), context);
    QObject::connect(watcher, &QDBusPendingCallWatcher::finished, context, [watcher, receiverGuard, requestPath] {
        QDBusPendingReply<QDBusObjectPath> reply = *watcher;
        watcher->deleteLater();
        if (receiverGuard && (reply.isError() || reply.value().path() != requestPath))
            receiverGuard->complete({});
    });
#endif
}

#ifndef Q_OS_WIN
#include "screencapture.moc"
#endif
