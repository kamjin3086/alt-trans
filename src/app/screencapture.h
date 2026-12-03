#pragma once

#include <QImage>
#include <QRect>
#include <functional>

class QObject;

class ScreenCapture final {
public:
    static QImage captureScreen(int screenIndex = 0);
    static QImage crop(const QImage &image, const QRect &rect);
    static void captureViaPortal(QObject *context, std::function<void(QImage)> callback);
};
