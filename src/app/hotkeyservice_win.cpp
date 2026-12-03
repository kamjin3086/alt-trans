#include "app/hotkeyservice.h"

#include <QCoreApplication>
#include <qt_windows.h>

namespace {
constexpr int captureId = 1;
constexpr int clipboardId = 2;
// Fixed companion shortcut for "translate the clipboard"; Q is the capture key,
// W the text key, both reachable with the left hand alone.
constexpr UINT clipboardModifiers = MOD_WIN | MOD_SHIFT | MOD_NOREPEAT;
constexpr UINT clipboardKey = L'W';

bool parseShortcut(const QString &shortcut, UINT &modifiers, UINT &key) {
    const auto tokens = shortcut.toUpper().split(u'+');
    modifiers = MOD_NOREPEAT;
    key = 0;
    for (const auto &token : tokens) {
        const auto part = token.trimmed();
        if (part == QStringLiteral("CTRL") || part == QStringLiteral("CONTROL")) modifiers |= MOD_CONTROL;
        else if (part == QStringLiteral("ALT")) modifiers |= MOD_ALT;
        else if (part == QStringLiteral("SHIFT")) modifiers |= MOD_SHIFT;
        else if (part == QStringLiteral("WIN") || part == QStringLiteral("META")
                 || part == QStringLiteral("SUPER")) modifiers |= MOD_WIN;
        else if (key) return false;
        else if (part.size() == 1 && ((part.front() >= u'A' && part.front() <= u'Z') ||
                                     (part.front() >= u'0' && part.front() <= u'9'))) key = part.front().unicode();
        else if (part.startsWith(u'F')) {
            bool ok = false;
            const int function = part.mid(1).toInt(&ok);
            if (!ok || function < 1 || function > 24 || function == 12) return false;
            key = VK_F1 + function - 1;
        } else return false;
    }
    return key && modifiers != MOD_NOREPEAT;
}
}

HotkeyService::HotkeyService(QObject *parent) : QObject(parent) {
    QCoreApplication::instance()->installNativeEventFilter(this);
}

HotkeyService::~HotkeyService() {
    QCoreApplication::instance()->removeNativeEventFilter(this);
    if (m_available) UnregisterHotKey(nullptr, captureId);
    if (m_clipboardRegistered) UnregisterHotKey(nullptr, clipboardId);
}

bool HotkeyService::registerShortcut(const QString &accelerator) {
    UINT modifiers = 0, key = 0;
    const bool valid = parseShortcut(accelerator, modifiers, key);
    if (m_available) UnregisterHotKey(nullptr, captureId);
    m_available = valid && RegisterHotKey(nullptr, captureId, modifiers, key);
    if (!m_clipboardRegistered)
        m_clipboardRegistered = RegisterHotKey(nullptr, clipboardId, clipboardModifiers, clipboardKey);
    emit availabilityChanged();
    if (!m_available) {
        emit error(valid ? QStringLiteral("框选快捷键已被占用，请修改快捷键或点击「开始框选」")
                         : QStringLiteral("无效的框选快捷键，请使用 Super+Shift+Q 等组合键"));
    } else if (!m_clipboardRegistered) {
        emit error(QStringLiteral("Super+Shift+W 已被占用，仍可点击「翻译剪贴板」"));
    }
    return m_available;
}

bool HotkeyService::nativeEventFilter(const QByteArray &, void *message, qintptr *result) {
    const auto *event = static_cast<const MSG *>(message);
    if (!event || event->message != WM_HOTKEY || event->hwnd) return false;
    if (event->wParam == captureId) emit activated();
    else if (event->wParam == clipboardId) emit clipboardActivated();
    else return false;
    if (result) *result = 0;
    return true;
}
