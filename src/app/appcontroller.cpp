#include "app/appcontroller.h"
#include "app/screencapture.h"

#include <QBuffer>
#include <QClipboard>
#include <QColor>
#include <QCoreApplication>
#include <QCursor>
#include <QDesktopServices>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QRegularExpression>
#include <QScreen>
#include <QStandardPaths>
#include <QTimer>
#include <QUrl>
#include <QWindow>
#include <algorithm>
#include <array>
#include <utility>

namespace {
QString formatBytes(qint64 bytes) {
    if (bytes < 0) return QStringLiteral("未知");
    static const QStringList units{QStringLiteral(" B"), QStringLiteral(" KiB"), QStringLiteral(" MiB"),
                                  QStringLiteral(" GiB")};
    double value = double(bytes);
    int unit = 0;
    while (value >= 1024.0 && unit + 1 < units.size()) {
        value /= 1024.0;
        ++unit;
    }
    return QStringLiteral("%1%2").arg(value, 0, 'f', unit == 0 ? 0 : 1).arg(units.at(unit));
}

QVariantList placedTranslations(const QJsonArray &blocks, const QImage &image) {
    QVariantList result;
    if (image.isNull()) return result;
    for (const auto &entry : blocks) {
        const auto block = entry.toObject();
        const auto translation = block.value(QStringLiteral("translation")).toString();
        if (translation.isEmpty() || translation == block.value(QStringLiteral("text")).toString()) continue;
        const int x = block.value(QStringLiteral("x")).toInt();
        const int y = block.value(QStringLiteral("y")).toInt();
        const int line = qMax(1, block.value(QStringLiteral("line_height")).toInt());
        const int pad = qMax(2, line / 5);
        const auto rect = QRect(x, y, block.value(QStringLiteral("width")).toInt(),
                               block.value(QStringLiteral("height")).toInt())
                            .adjusted(-pad, -pad, pad, pad).intersected(image.rect());
        if (rect.isEmpty()) continue;
        std::array<QColor, 4> colors{image.pixelColor(rect.topLeft()), image.pixelColor(rect.topRight()),
                                     image.pixelColor(rect.bottomLeft()), image.pixelColor(rect.bottomRight())};
        std::sort(colors.begin(), colors.end(), [](const QColor &a, const QColor &b) { return a.lightness() < b.lightness(); });
        const auto color = colors[2];
        result.append(QVariantMap{
            {QStringLiteral("text"), translation}, {QStringLiteral("background"), color.name()},
            {QStringLiteral("foreground"), qGray(color.rgb()) >= 145 ? QStringLiteral("#101820") : QStringLiteral("#ffffff")},
            {QStringLiteral("rect"), QRectF(qreal(rect.x()) / image.width(), qreal(rect.y()) / image.height(),
                                            qreal(rect.width()) / image.width(), qreal(rect.height()) / image.height())},
            {QStringLiteral("lineHeight"), qreal(line) / image.height()}
        });
    }
    return result;
}
}

AppController::AppController(QObject *parent)
    : QObject(parent), m_config(this), m_hotkey(this), m_translation(this) {
    m_currentAction = m_config.defaultAction();
    for (const auto *screen : QGuiApplication::screens()) {
        m_screens << (screen->name().isEmpty() ? QStringLiteral("显示器 %1").arg(m_screens.size() + 1) : screen->name());
    }
    if (m_screens.isEmpty()) m_screens << QStringLiteral("当前显示器");
    m_modelInstalled = offlineModelsPresent();
    m_modelPartialBytes = partialDownloadBytes();
    if (m_config.offlineModelInstalled() != m_modelInstalled) m_config.setOfflineModelInstalled(m_modelInstalled);
    m_registeredShortcut = m_config.shortcut();
    m_localText.setIdleMinutes(m_config.modelIdleMinutes());
    connect(&m_hotkey, &HotkeyService::activated, this, [this] { emit captureRequested(); });
    connect(&m_hotkey, &HotkeyService::clipboardActivated, this, &AppController::openClipboardTranslation);
    connect(&m_hotkey, &HotkeyService::error, this, [this](const QString &message) { setStatus(message); });
    connect(&m_translation, &TranslationService::finished, this, &AppController::onTranslationFinished);
    connect(&m_translation, &TranslationService::failed, this, &AppController::onTranslationFailed);
    connect(&m_translation, &TranslationService::answerFinished, this, &AppController::onAnswerFinished);
    connect(&m_translation, &TranslationService::answerChunk, this, [this](const QString &chunk) {
        m_answer += chunk;
        emit resultChanged();
    });
    connect(&m_config, &ConfigStore::changed, this, [this] {
        m_localText.setIdleMinutes(m_config.modelIdleMinutes());
        if (m_registeredShortcut == m_config.shortcut()) return;
        m_registeredShortcut = m_config.shortcut();
        m_hotkey.registerShortcut(m_registeredShortcut);
    });
    m_hotkey.registerShortcut(m_config.shortcut());
}

int AppController::resolveCaptureScreen() const {
    const auto screens = QGuiApplication::screens();
    if (screens.isEmpty()) return 0;
    const int configured = m_config.screenIndex();
    if (configured >= 0) return qBound(0, configured, static_cast<int>(screens.size()) - 1);
    // "Follow the window": moving the settings window to another monitor changes what
    // the hotkey reads, which is the least surprising rule once there is more than one
    // screen. A background start has no visible window, so fall back to the screen the
    // pointer is on: that is where the user was last looking.
    const auto windows = QGuiApplication::topLevelWindows();
    for (const auto *window : windows) {
        if (!window->isVisible() || !window->screen()) continue;
        const int index = screens.indexOf(const_cast<QScreen *>(window->screen()));
        if (index >= 0) return index;
    }
    if (const auto *pointer = QGuiApplication::screenAt(QCursor::pos())) {
        const int index = screens.indexOf(const_cast<QScreen *>(pointer));
        if (index >= 0) return index;
    }
    return qMax(0, screens.indexOf(QGuiApplication::primaryScreen()));
}

void AppController::setStatus(const QString &text) {
    if (m_status == text) return;
    m_status = text;
    emit statusChanged();
}

void AppController::setOverlayOpen(bool value) {
    if (m_overlayOpen == value) return;
    m_overlayOpen = value;
    emit overlayOpenChanged();
}

void AppController::setSessionResumable(bool value) {
    if (m_sessionResumable == value) return;
    m_sessionResumable = value;
    emit sessionResumableChanged();
}

void AppController::showOverlay() {
    if (m_overlayOpen) { cancelSession(); return; }
    if (m_clipboardMode) cancelSession();
    setSessionResumable(false);
    if (m_capturePending) return;

    // Resolve once per session: the selection maths below has to scale against the
    // same screen that was captured.
    m_activeScreen = resolveCaptureScreen();
    auto image = ScreenCapture::captureScreen(m_activeScreen);
    if (!image.isNull()) {
        openOverlayWithImage(std::move(image));
        return;
    }

    // Keep the overlay out of the compositor's screenshot until it is ready.
    m_capturePending = true;
    setStatus(QStringLiteral("正在采集屏幕画面…"));
    ScreenCapture::captureViaPortal(this, [this](QImage captured) {
        m_capturePending = false;
        if (captured.isNull()) {
            const auto message = QStringLiteral("无法读取屏幕画面，请检查屏幕采集权限");
            setStatus(message);
            qWarning().noquote() << message;
            return;
        }
        openOverlayWithImage(std::move(captured));
    });
}

void AppController::openOverlayWithImage(QImage image) {
    m_screenImage = std::move(image);
    m_imageSource = QStringLiteral("image://alttrans/current?v=%1").arg(++m_imageVersion);
    resetSelection();
    emit imageChanged();
#ifdef Q_OS_WIN
    emit overlayScreenRequested(m_activeScreen);
#endif
    setOverlayOpen(true);
}

void AppController::resetSelection() {
    cancelSelectionText();
    m_translation.cancel();
    m_processing = false;
    m_selectionReady = false;
    m_selection = {};
    m_captureRect = {};
    m_selectionImage = {};
    m_selectionImageSource.clear();
    m_extracted.clear();
    m_translated.clear();
    m_answer.clear();
    m_positionedTranslations.clear();
    m_ocrBlocks = {};
    m_sessionTarget = m_config.targetLanguage();
    m_allText = false;
    m_manualText = false;
    m_currentAction = m_config.defaultAction();
    // Publish pixels before QML observes any changed image URL.
    emit imagesPublished(m_screenImage, m_selectionImage);
    emit processingChanged();
    emit selectionChanged();
    emit resultChanged();
    emit actionChanged();
    const auto actionLabel = m_currentAction == QStringLiteral("translate") ? QStringLiteral("翻译")
        : m_currentAction == QStringLiteral("extract") ? QStringLiteral("提取文字")
        : QStringLiteral("截图");
    setStatus(QStringLiteral("拖动框选，松手后%1").arg(actionLabel));
}

// Leave the overlay for the settings window without throwing the session away:
// the capture, OCR blocks and translation all stay in the controller so the
// result can be resumed from the main window.
void AppController::showMainWindow() {
    if (!m_overlayOpen || m_clipboardMode) return;
    setSessionResumable(true);
    // QML pins the window visible first, then the overlay closes. A background
    // launch would otherwise drop straight back to Hidden.
    emit mainWindowRequested();
    setOverlayOpen(false);
}

void AppController::resumeOverlay() {
    if (!m_sessionResumable || m_overlayOpen || m_clipboardMode) return;
    setSessionResumable(false);
    setOverlayOpen(true);
}

void AppController::cancelSession() {
    setOverlayOpen(false);
    setSessionResumable(false);
    m_clipboardReadPending = false;
    if (m_clipboardMode) {
        m_clipboardMode = false;
        emit clipboardModeChanged();
    }
    resetSelection();
    setStatus(QStringLiteral("已取消"));
}

void AppController::openClipboardTranslation() {
    if (m_capturePending) return;
    setOverlayOpen(false);
    setSessionResumable(false);
    resetSelection();
    m_currentAction = QStringLiteral("translate");
    emit actionChanged();
    setStatus(QStringLiteral("等待读取剪贴板…"));
    m_clipboardReadPending = true;
    if (!m_clipboardMode) {
        m_clipboardMode = true;
        emit clipboardModeChanged();
    }
    emit clipboardReadRequested();
}

void AppController::readClipboard() {
    if (!m_clipboardMode || !std::exchange(m_clipboardReadPending, false)) return;
    const auto text = QGuiApplication::clipboard()->text();
    if (text.trimmed().isEmpty()) {
        setStatus(QStringLiteral("剪贴板没有文字。请先复制文字，或在原文区手动粘贴。"));
        return;
    }
    translateText(text);
}

void AppController::translateText(const QString &text) {
    if ((!m_selectionReady && !m_clipboardMode) || m_processing || text.trimmed().isEmpty()) return;
    m_clipboardReadPending = false;
    m_currentAction = QStringLiteral("translate");
    m_manualText = true;
    m_extracted = text;
    m_translated.clear();
    m_positionedTranslations.clear();
    emit actionChanged();
    emit resultChanged();
    processSelectionText(true, text);
}

bool AppController::scopeAvailable() const {
    return m_currentAction == QStringLiteral("translate") && m_selectionReady && !m_manualText
        && m_config.provider() != QStringLiteral("openai") && !m_ocrBlocks.isEmpty();
}

bool AppController::sessionTargetAvailable() const {
    return m_currentAction == QStringLiteral("translate") && (scopeAvailable() || m_manualText);
}

void AppController::changeSessionTarget(const QString &target) {
    if (m_processing || !sessionTargetAvailable() || sessionTarget() == target) return;
    if (target != QStringLiteral("zh-Hans") && target != QStringLiteral("en")) return;
    m_sessionTarget = target;
    retranslateSession();
}

void AppController::changeTextScope(bool allText) {
    if (m_processing || !scopeAvailable() || m_allText == allText) return;
    m_allText = allText;
    retranslateSession();
}

void AppController::retranslateSession() {
    m_translated.clear();
    m_positionedTranslations.clear();
    emit resultChanged();
    if (m_manualText) processSelectionText(true, m_extracted);
    else processSelectionText(true, {}, true);
}

void AppController::reselect() {
    if (!m_overlayOpen || m_clipboardMode) return;
    resetSelection();
}

void AppController::finishSelection(qreal x, qreal y, qreal width, qreal height) {
    if (!m_overlayOpen || m_clipboardMode || width < 8 || height < 8) return;
    if (m_screenImage.isNull()) {
        setStatus(QStringLiteral("屏幕画面尚未就绪，请稍候再框选"));
        return;
    }
    m_selection = QRectF(x, y, width, height).normalized();
    const auto screens = QGuiApplication::screens();
    const auto screen = screens.value(qBound(0, m_activeScreen, qMax(0, static_cast<int>(screens.size()) - 1)),
                                      QGuiApplication::primaryScreen());
    const auto logicalSize = screen ? screen->geometry().size() : m_screenImage.size();
    const double sx = logicalSize.width() > 0 ? static_cast<double>(m_screenImage.width()) / logicalSize.width() : 1.0;
    const double sy = logicalSize.height() > 0 ? static_cast<double>(m_screenImage.height()) / logicalSize.height() : 1.0;
    m_captureRect = QRect(qRound(x * sx), qRound(y * sy), qRound(width * sx), qRound(height * sy));
    m_selectionImage = ScreenCapture::crop(m_screenImage, m_captureRect);
    m_selectionImageSource = QStringLiteral("image://alttrans/selection?v=%1").arg(++m_imageVersion);
    m_selectionReady = true;
    emit imagesPublished(m_screenImage, m_selectionImage);
    emit selectionChanged();
    runAction(m_currentAction);
}

void AppController::runAction(const QString &action) {
    if (!m_selectionReady) return;
    cancelSelectionText();
    m_translation.cancel();
    m_processing = false;
    emit processingChanged();
    m_answer.clear();
    if (action == QStringLiteral("translate") || action == QStringLiteral("extract")) {
        m_manualText = false;
        m_ocrBlocks = {};
        m_extracted.clear();
        m_translated.clear();
        m_positionedTranslations.clear();
    }
    emit resultChanged();
    m_currentAction = action;
    emit actionChanged();
    if (action == QStringLiteral("screenshot")) { setStatus(QStringLiteral("截图已就绪")); return; }
    if (action == QStringLiteral("ask")) {
        setStatus(m_config.provider() == QStringLiteral("openai") && m_config.apiVision()
                      ? QStringLiteral("截图将发送给配置的视觉服务")
                      : QStringLiteral("问屏幕需要在设置中启用兼容 API 和视觉能力"));
        return;
    }
    processSelectionText(action == QStringLiteral("translate"));
}

void AppController::cancelSelectionText() {
    m_localText.cancel();
}

void AppController::processSelectionText(bool translate, const QString &source, bool reuseBlocks) {
    const auto engine = enginePath();
    if (engine.isEmpty()) { setStatus(QStringLiteral("找不到本地翻译引擎，请重新安装应用")); return; }
    const bool textOnly = !source.isEmpty();
    QByteArray input;
    if (textOnly) {
        input = source.toUtf8();
    } else if (reuseBlocks) {
        input = QJsonDocument(m_ocrBlocks).toJson(QJsonDocument::Compact);
    } else {
        QBuffer png(&input);
        if (!png.open(QIODevice::WriteOnly) || !m_selectionImage.save(&png, "PNG")) {
            setStatus(QStringLiteral("选区没有可识别的图像"));
            return;
        }
    }
    const bool remote = translate && !textOnly && m_config.provider() == QStringLiteral("openai");
    const auto target = sessionTarget();
    const QStringList args{QStringLiteral("--models"), offlineModelPath(), QStringLiteral("--worker")};
    QJsonObject request{
        {QStringLiteral("kind"), textOnly ? QStringLiteral("text") : reuseBlocks ? QStringLiteral("blocks") : QStringLiteral("png")},
        {QStringLiteral("all_text"), m_allText},
        {QStringLiteral("data"), QString::fromLatin1(input.toBase64())}
    };
    if (translate && !remote) request.insert(QStringLiteral("target"), target);

    m_processing = true;
    emit processingChanged();
    setStatus(textOnly || reuseBlocks ? QStringLiteral("正在离线翻译…")
                       : translate && !remote ? QStringLiteral("正在本地识别并翻译…") : QStringLiteral("正在本地识别文字…"));
    m_localText.submit(engine, args, request,
                       [this, translate, remote, target, textOnly](const QJsonObject &result) {
        const auto error = result.value(QStringLiteral("error")).toString();
        if (!textOnly && result.contains(QStringLiteral("text"))) m_extracted = result.value(QStringLiteral("text")).toString();
        if (result.contains(QStringLiteral("raw_blocks")))
            m_ocrBlocks = result.value(QStringLiteral("raw_blocks")).toArray();
        if (!textOnly && translate && !remote && error.isEmpty())
            m_positionedTranslations = placedTranslations(result.value(QStringLiteral("blocks")).toArray(), m_selectionImage);
        emit resultChanged();
        if (!error.isEmpty() || m_extracted.isEmpty()) {
            onTranslationFailed(error.isEmpty() ? QStringLiteral("本地识别或翻译程序未返回文字") : error);
        } else if (remote) {
            setStatus(QStringLiteral("正在翻译…"));
            m_translation.translate(m_extracted, m_config.apiBaseUrl(), m_config.apiModel(), m_config.apiKey(), target);
        } else if (translate) {
            const auto translated = result.value(QStringLiteral("translation")).toString();
            if (translated.isEmpty()) onTranslationFailed(QStringLiteral("离线模型没有返回译文"));
            else onTranslationFinished(translated);
        } else {
            m_processing = false;
            emit processingChanged();
            setStatus(QStringLiteral("已提取文字"));
        }
    });

}

void AppController::onTranslationFinished(const QString &text) {
    m_translated = text;
    m_processing = false;
    emit processingChanged();
    emit resultChanged();
    setStatus(QStringLiteral("翻译完成"));
}

void AppController::onTranslationFailed(const QString &message) {
    m_processing = false;
    emit processingChanged();
    setStatus(QStringLiteral("翻译失败：%1").arg(message));
}

QString AppController::picturesPath(const QString &suffix) const {
    const auto dir = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation) + QStringLiteral("/Alt-Trans");
    QDir().mkpath(dir);
    return dir + QStringLiteral("/alt-trans-%1%2").arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-hhmmss")), suffix);
}

QString AppController::offlineModelPath() const {
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/models");
}

void AppController::copyOriginal() {
    if (m_extracted.isEmpty()) return;
    QGuiApplication::clipboard()->setText(m_extracted);
    emit toast(QStringLiteral("原文已复制"));
}
void AppController::copyExtracted() { copyOriginal(); }
void AppController::copyTranslated() {
    if (m_translated.isEmpty()) return;
    QGuiApplication::clipboard()->setText(m_translated);
    emit toast(QStringLiteral("译文已复制"));
}
void AppController::copyImage() {
    if (m_selectionImage.isNull()) return;
    QGuiApplication::clipboard()->setImage(m_selectionImage);
    emit toast(QStringLiteral("截图已复制"));
}
void AppController::saveOriginal() {
    if (m_selectionImage.isNull()) return;
    const auto path = picturesPath(QStringLiteral("-original.png"));
    setStatus(m_selectionImage.save(path) ? QStringLiteral("原图已保存")
                                          : QStringLiteral("原图保存失败，请检查磁盘空间"));
}
void AppController::openSnapshotWindow() {
    if (m_selectionImage.isNull()) return;
    m_snapshotImage = m_selectionImage;
    emit snapshotPublished(m_snapshotImage);
    emit requestSnapshotWindow(QStringLiteral("image://alttrans/snapshot?v=%1").arg(++m_imageVersion));
}

void AppController::copySnapshot() {
    if (m_snapshotImage.isNull()) return;
    QGuiApplication::clipboard()->setImage(m_snapshotImage);
    emit toast(QStringLiteral("截图已复制"));
}

void AppController::saveSnapshot() {
    if (m_snapshotImage.isNull()) return;
    emit toast(m_snapshotImage.save(picturesPath(QStringLiteral("-original.png")))
                   ? QStringLiteral("原图已保存") : QStringLiteral("原图保存失败，请检查磁盘空间"));
}

void AppController::submitQuestion(const QString &question) {
    if (!m_selectionReady || m_processing || question.trimmed().isEmpty()) return;
    if (m_config.provider() != QStringLiteral("openai") || !m_config.apiVision()) {
        setStatus(QStringLiteral("问屏幕需要在设置中启用兼容 API 和视觉能力"));
        return;
    }
    m_processing = true;
    m_answer.clear();
    emit processingChanged();
    setStatus(QStringLiteral("正在询问屏幕…"));
    emit resultChanged();
    m_translation.ask(m_selectionImage, question, m_config.apiBaseUrl(), m_config.apiModel(), m_config.apiKey());
}

void AppController::onAnswerFinished(const QString &answer) {
    m_answer = answer;
    m_processing = false;
    emit processingChanged();
    emit resultChanged();
    setStatus(QStringLiteral("回答完成"));
}

QString AppController::enginePath() const {
    const QDir appDir(QCoreApplication::applicationDirPath());
#ifdef Q_OS_WIN
    const auto name = QStringLiteral("alt-trans-engine.exe");
#else
    const auto name = QStringLiteral("alt-trans-engine");
#endif
    for (const auto &candidate : {appDir.filePath(name),
                                  appDir.filePath(QStringLiteral("../libexec/alt-trans/") + name),
                                  QDir(QStringLiteral(ALTRANS_ENGINE_INSTALL_DIR)).filePath(name)}) {
        const QFileInfo file(candidate);
        if (file.isFile() && file.isExecutable()) return file.absoluteFilePath();
    }
    return {};
}

bool AppController::offlineModelsPresent() const {
    const QDir root(offlineModelPath());
    for (const auto &pair : {QStringLiteral("en-zh"), QStringLiteral("zh-en")}) {
        const QDir model(root.filePath(QStringLiteral("translation/") + pair));
        for (const auto &name : {QStringLiteral("config.json"), QStringLiteral("model.bin"),
                                 QStringLiteral("shared_vocabulary.json"), QStringLiteral("source.spm"),
                                 QStringLiteral("target.spm"), QStringLiteral("manifest.json")}) {
            if (!QFileInfo(model.filePath(name)).isFile()) return false;
        }
    }
    return true;
}

qint64 AppController::partialDownloadBytes() const {
    qint64 total = 0;
    const QDir translation(QDir(offlineModelPath()).filePath(QStringLiteral("translation")));
    for (const auto &pair : translation.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        const QDir dir(translation.filePath(pair));
        for (const auto &part : dir.entryList({QStringLiteral("*.part")}, QDir::Files)) {
            const auto base = part.left(part.size() - sizeof(".part") + 1);
            // A tail for a file that is already complete is stale, not resumable.
            if (QFileInfo::exists(dir.filePath(base))) continue;
            total += QFileInfo(dir.filePath(part)).size();
        }
    }
    return total;
}

QString AppController::modelPartialText() const {
    return m_modelPartialBytes > 0 ? formatBytes(m_modelPartialBytes) : QString();
}

// One line that says how far the download got, sized the way the user reads it.
void AppController::updateModelDetail() {
    if (m_modelBytesTotal <= 0) {
        m_modelDetail = m_modelStage;
        return;
    }
    m_modelDetail = QStringLiteral("%1 / %2（%3%）")
                        .arg(formatBytes(m_modelBytesDone), formatBytes(m_modelBytesTotal))
                        .arg(m_modelProgress);
    if (!m_modelStage.isEmpty()) m_modelDetail += QStringLiteral(" · ") + m_modelStage;
}

void AppController::openConfigFolder() {
    const auto folder = QFileInfo(m_config.configPath()).absoluteDir();
    QDesktopServices::openUrl(QUrl::fromLocalFile(folder.absolutePath()));
}

void AppController::openSystemShortcutsSettings() {
    // Once GNOME has stored a trigger for one of our shortcut ids only its own panel
    // can change it, so hand the user over there. Windows binds hotkeys itself.
#ifdef Q_OS_WIN
    return;
#else
    if (!QProcess::startDetached(QStringLiteral("gnome-control-center"), {QStringLiteral("keyboard")}))
        setStatus(QStringLiteral("未能打开系统键盘设置"));
#endif
}

void AppController::installOfflineModel() {
    if (m_modelInstalled || m_modelProcess) return;
    const auto engine = enginePath();
    if (engine.isEmpty()) {
        setStatus(QStringLiteral("找不到模型下载器，请重新安装应用"));
        return;
    }

    auto parseProgress = [this](const QByteArray &line) {
        const auto document = QJsonDocument::fromJson(line);
        if (!document.isObject()) return;
        const auto object = document.object().value(QStringLiteral("download")).toObject();
        if (object.isEmpty()) return;
        const auto status = object.value(QStringLiteral("status")).toString();
        if (status != QStringLiteral("downloading") && status != QStringLiteral("file")) return;
        m_modelBytesDone = qint64(object.value(QStringLiteral("bytesDone")).toDouble());
        const auto total = qint64(object.value(QStringLiteral("bytesTotal")).toDouble(-1));
        if (total > 0) m_modelBytesTotal = total;
        m_modelStage = QStringLiteral("%1/%2%3")
                           .arg(object.value(QStringLiteral("pack")).toString(),
                                object.value(QStringLiteral("file")).toString(),
                                object.value(QStringLiteral("resumed")).toBool() ? QStringLiteral("（续传）")
                                                                                : QString());
        const int percent = m_modelBytesTotal > 0 ? int(m_modelBytesDone * 100 / m_modelBytesTotal) : m_modelProgress;
        if (percent != m_modelProgress || status == QStringLiteral("file"))
            m_modelProgress = qBound(0, percent, status == QStringLiteral("file") ? 100 : 99);
        updateModelDetail();
        emit modelChanged();
    };
    auto drainOutput = [this, parseProgress] {
        if (!m_modelProcess) return;
        m_modelOutput += m_modelProcess->readAll();
        const auto lines = m_modelOutput.split('\n');
        m_modelOutput.clear();
        for (const auto &raw : lines) {
            const auto line = raw.trimmed();
            if (line.isEmpty()) continue;
            if (line.startsWith('{')) {
                parseProgress(line);
                continue;
            }
            // Fallback for an engine built before --progress json existed.
            static const QRegularExpression percent(QStringLiteral("^(\\d{1,3})%$"));
            if (const auto match = percent.match(line); match.hasMatch()) {
                m_modelProgress = qBound(0, match.captured(1).toInt(), 99);
                updateModelDetail();
                emit modelChanged();
                continue;
            }
            m_modelProcess->setProperty("downloadOutput", QString::fromUtf8(line).right(240));
        }
    };

    QDir().mkpath(offlineModelPath());
    m_modelOutput.clear();
    m_modelStage.clear();
    m_modelPartialBytes = partialDownloadBytes();
    m_modelBytesDone = m_modelPartialBytes;
    if (m_modelBytesTotal > 0 && m_modelPartialBytes > 0) m_modelProgress = int(m_modelPartialBytes * 100 / m_modelBytesTotal);
    else m_modelProgress = 0;
    updateModelDetail();
    setStatus(m_modelPartialBytes > 0 ? QStringLiteral("正在从已下载的部分继续…")
                                      : QStringLiteral("正在下载并校验中英离线模型…"));
    m_modelProcess = new QProcess(this);
    m_modelProcess->setProcessChannelMode(QProcess::MergedChannels);
    connect(m_modelProcess, &QProcess::readyRead, this, drainOutput);
    connect(m_modelProcess, qOverload<int, QProcess::ExitStatus>(&QProcess::finished), this,
            [this, drainOutput, parseProgress](int exitCode, QProcess::ExitStatus exitStatus) {
        const auto output = m_modelProcess->property("downloadOutput").toString();
        drainOutput();
        const bool ok = exitStatus == QProcess::NormalExit && exitCode == 0 && offlineModelsPresent();
        auto *process = m_modelProcess;
        m_modelProcess = nullptr;
        if (process) process->deleteLater();
        m_modelPartialBytes = partialDownloadBytes();
        m_modelStage.clear();
        if (ok) {
            m_modelProgress = 100;
            m_modelBytesDone = m_modelBytesTotal;
            m_modelPartialBytes = 0;
            m_modelDetail.clear();
            m_modelInstalled = true;
            m_config.setOfflineModelInstalled(true);
            setStatus(QStringLiteral("中英离线模型已就绪（%1）").arg(formatBytes(m_modelBytesTotal)));
        } else {
            // Leave the bar where it stopped: the next attempt picks up from the partial file.
            updateModelDetail();
            const auto hint = m_modelPartialBytes > 0
                ? QStringLiteral("，已保留 %1，点“继续下载”接着下").arg(formatBytes(m_modelPartialBytes))
                : QString();
            setStatus(QStringLiteral("下载失败：%1%2")
                          .arg(output.isEmpty() ? QStringLiteral("网络中断或文件不完整") : output, hint));
        }
        emit modelChanged();
    });
    connect(m_modelProcess, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error != QProcess::FailedToStart) return;
        std::exchange(m_modelProcess, nullptr)->deleteLater();
        setStatus(QStringLiteral("无法启动模型下载器，请重新安装应用"));
        emit modelChanged();
    });
    m_modelProcess->start(engine, {QStringLiteral("--download"), QStringLiteral("--models"), offlineModelPath(),
                                   QStringLiteral("--progress"), QStringLiteral("json")});
    emit modelChanged();
}

void AppController::cancelOfflineModelDownload() {
    if (!m_modelProcess) return;
    auto *process = m_modelProcess;
    m_modelProcess = nullptr;
    disconnect(process, nullptr, this, nullptr);
    process->terminate();
    if (!process->waitForFinished(1000)) process->kill();
    process->deleteLater();
    // The partial files stay on disk, so cancelling only drops the in-flight request.
    m_modelPartialBytes = partialDownloadBytes();
    m_modelStage.clear();
    updateModelDetail();
    emit modelChanged();
    setStatus(m_modelPartialBytes > 0
                  ? QStringLiteral("下载已暂停；已保留 %1，点“继续下载”接着下").arg(formatBytes(m_modelPartialBytes))
                  : QStringLiteral("已取消模型下载"));
}

void AppController::removeOfflineModel() {
    cancelOfflineModelDownload();
    m_localText.releaseModel();
    QDir(offlineModelPath()).removeRecursively();
    m_modelInstalled = false;
    m_config.setOfflineModelInstalled(false);
    m_modelProgress = 0;
    m_modelBytesDone = 0;
    m_modelBytesTotal = 0;
    m_modelPartialBytes = 0;
    m_modelDetail.clear();
    m_modelStage.clear();
    emit modelChanged();
    setStatus(QStringLiteral("离线模型已移除"));
}

void AppController::testApiConnection() {
    if (m_config.provider() != QStringLiteral("openai")) {
        setStatus(QStringLiteral("当前使用离线翻译，无需测试 API"));
        return;
    }
    setStatus(QStringLiteral("正在测试兼容 API…"));
    m_translation.translate(QStringLiteral("hello"), m_config.apiBaseUrl(), m_config.apiModel(), m_config.apiKey(), m_config.targetLanguage());
}
