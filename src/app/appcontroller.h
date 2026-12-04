#pragma once

#include "app/configstore.h"
#include "app/hotkeyservice.h"
#include "app/localtextworker.h"
#include "app/translationservice.h"

#include <QImage>
#include <QJsonArray>
#include <QObject>
#include <QRect>
#include <QRectF>
#include <QStringList>
#include <QTimer>

class QProcess;

class AppController final : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool overlayOpen READ overlayOpen NOTIFY overlayOpenChanged)
    Q_PROPERTY(bool sessionResumable READ sessionResumable NOTIFY sessionResumableChanged)
    Q_PROPERTY(bool clipboardMode READ clipboardMode NOTIFY clipboardModeChanged)
    Q_PROPERTY(bool selectionReady READ selectionReady NOTIFY selectionChanged)
    Q_PROPERTY(bool processing READ processing NOTIFY processingChanged)
    Q_PROPERTY(QRectF selection READ selection NOTIFY selectionChanged)
    Q_PROPERTY(QString imageSource READ imageSource NOTIFY imageChanged)
    Q_PROPERTY(QString selectionImageSource READ selectionImageSource NOTIFY selectionChanged)
    Q_PROPERTY(QString statusText READ statusText NOTIFY statusChanged)
    Q_PROPERTY(QString extractedText READ extractedText NOTIFY resultChanged)
    Q_PROPERTY(QString translatedText READ translatedText NOTIFY resultChanged)
    Q_PROPERTY(QString answer READ answer NOTIFY resultChanged)
    Q_PROPERTY(QVariantList positionedTranslations READ positionedTranslations NOTIFY resultChanged)
    Q_PROPERTY(QString sessionTarget READ sessionTarget NOTIFY resultChanged)
    Q_PROPERTY(bool allText READ allText NOTIFY resultChanged)
    Q_PROPERTY(bool scopeAvailable READ scopeAvailable NOTIFY resultChanged)
    Q_PROPERTY(bool sessionTargetAvailable READ sessionTargetAvailable NOTIFY resultChanged)
    Q_PROPERTY(QString currentAction READ currentAction NOTIFY actionChanged)
    Q_PROPERTY(bool modelInstalled READ modelInstalled NOTIFY modelChanged)
    Q_PROPERTY(int modelProgress READ modelProgress NOTIFY modelChanged)
    Q_PROPERTY(QString modelDetail READ modelDetail NOTIFY modelChanged)
    Q_PROPERTY(bool modelPartial READ modelPartial NOTIFY modelChanged)
    Q_PROPERTY(QString modelPartialText READ modelPartialText NOTIFY modelChanged)
    Q_PROPERTY(bool modelBusy READ modelBusy NOTIFY modelChanged)
    Q_PROPERTY(QStringList screens READ screens NOTIFY screensChanged)
    Q_PROPERTY(ConfigStore* config READ config CONSTANT)

public:
    explicit AppController(QObject *parent = nullptr);

    bool overlayOpen() const { return m_overlayOpen; }
    bool sessionResumable() const { return m_sessionResumable; }
    bool clipboardMode() const { return m_clipboardMode; }
    bool selectionReady() const { return m_selectionReady; }
    bool processing() const { return m_processing; }
    QRectF selection() const { return m_selection; }
    QString imageSource() const { return m_imageSource; }
    QString selectionImageSource() const { return m_selectionImageSource; }
    QImage currentImage() const { return m_screenImage; }
    QImage currentSelectionImage() const { return m_selectionImage; }
    QString statusText() const { return m_status; }
    QString extractedText() const { return m_extracted; }
    QString translatedText() const { return m_translated; }
    QString answer() const { return m_answer; }
    QVariantList positionedTranslations() const { return m_positionedTranslations; }
    QString sessionTarget() const { return m_sessionTarget.isEmpty() ? m_config.targetLanguage() : m_sessionTarget; }
    bool allText() const { return m_allText; }
    bool scopeAvailable() const;
    bool sessionTargetAvailable() const;
    QString currentAction() const { return m_currentAction; }
    bool modelInstalled() const { return m_modelInstalled; }
    int modelProgress() const { return m_modelProgress; }
    QString modelDetail() const { return m_modelDetail; }
    bool modelPartial() const { return m_modelPartialBytes > 0; }
    QString modelPartialText() const;
    bool modelBusy() const { return m_modelProcess != nullptr; }
    QStringList screens() const { return m_screens; }
    ConfigStore *config() { return &m_config; }

    Q_INVOKABLE void showOverlay();
    Q_INVOKABLE void showMainWindow();
    Q_INVOKABLE void resumeOverlay();
    Q_INVOKABLE void cancelSession();
    Q_INVOKABLE void reselect();
    Q_INVOKABLE void openClipboardTranslation();
    Q_INVOKABLE void readClipboard();
    Q_INVOKABLE void translateText(const QString &text);
    Q_INVOKABLE void changeSessionTarget(const QString &target);
    Q_INVOKABLE void changeTextScope(bool allText);
    Q_INVOKABLE void finishSelection(qreal x, qreal y, qreal width, qreal height);
    Q_INVOKABLE void runAction(const QString &action);
    Q_INVOKABLE void copyOriginal();
    Q_INVOKABLE void copyExtracted();
    Q_INVOKABLE void copyTranslated();
    Q_INVOKABLE void copyImage();
    Q_INVOKABLE void saveOriginal();
    Q_INVOKABLE void openSnapshotWindow();
    Q_INVOKABLE void copySnapshot();
    Q_INVOKABLE void saveSnapshot();
    Q_INVOKABLE void submitQuestion(const QString &question);
    Q_INVOKABLE void installOfflineModel();
    Q_INVOKABLE void openConfigFolder();
    Q_INVOKABLE void openSystemShortcutsSettings();

    // Screen the current overlay reads: the configured one, or the screen the main
    // window sits on when the setting is left on "follow the window" (-1).
    int activeScreen() const { return m_activeScreen; }
    Q_INVOKABLE void cancelOfflineModelDownload();
    Q_INVOKABLE void removeOfflineModel();
    Q_INVOKABLE void testApiConnection();

signals:
    // The hotkey asks the interface to get out of the way first: the screenshot is taken
    // before the overlay appears, so a visible settings window would end up in it.
    void captureRequested();
    void overlayOpenChanged();
    void sessionResumableChanged();
    void mainWindowRequested();
    void overlayScreenRequested(int index);
    void clipboardModeChanged();
    void clipboardReadRequested();
    void selectionChanged();
    void processingChanged();
    void imagesPublished(const QImage &screen, const QImage &selection);
    void snapshotPublished(const QImage &image);
    void imageChanged();
    void statusChanged();
    void resultChanged();
    void actionChanged();
    void modelChanged();
    void screensChanged();
    void toast(const QString &message);
    void requestSnapshotWindow(const QString &imageSource);

private slots:
    void onTranslationFinished(const QString &text);
    void onTranslationFailed(const QString &message);
    void onAnswerFinished(const QString &answer);

private:
    void setStatus(const QString &text);
    void setOverlayOpen(bool value);
    void setSessionResumable(bool value);
    void openOverlayWithImage(QImage image);
    void resetSelection();
    QString picturesPath(const QString &suffix) const;
    QString offlineModelPath() const;
    void processSelectionText(bool translate, const QString &source = {}, bool reuseBlocks = false);
    void retranslateSession();
    void cancelSelectionText();
    QString enginePath() const;
    bool offlineModelsPresent() const;
    qint64 partialDownloadBytes() const;
    void updateModelDetail();

    ConfigStore m_config;
    HotkeyService m_hotkey;
    TranslationService m_translation;
    QImage m_screenImage;
    QImage m_selectionImage;
    QImage m_snapshotImage;
    QRect m_captureRect;
    QRectF m_selection;
    bool m_overlayOpen{false};
    bool m_sessionResumable{false};
    bool m_clipboardMode{false};
    bool m_clipboardReadPending{false};
    bool m_selectionReady{false};
    bool m_processing{false};
    QString m_imageSource;
    QString m_selectionImageSource;
    QString m_status{QStringLiteral("就绪")};
    QString m_extracted;
    QString m_translated;
    QString m_answer;
    QVariantList m_positionedTranslations;
    QJsonArray m_ocrBlocks;
    QString m_sessionTarget;
    bool m_allText{false};
    bool m_manualText{false};
    QString m_currentAction{QStringLiteral("translate")};
    bool m_modelInstalled{false};
    int m_modelProgress{0};
    qint64 m_modelBytesDone{0};
    qint64 m_modelBytesTotal{0};
    qint64 m_modelPartialBytes{0};
    QString m_modelDetail;
    QString m_modelStage;
    QByteArray m_modelOutput;
    quint64 m_imageVersion{0};
    bool m_capturePending{false};
    QString m_registeredShortcut;
    QProcess *m_modelProcess{nullptr};
    LocalTextWorker m_localText;
    QStringList m_screens;
    int m_activeScreen{0};

    int resolveCaptureScreen() const;
};
