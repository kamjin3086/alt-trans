#pragma once

#include <QObject>
#include <QImage>
#include <QNetworkReply>
#include <QPointer>
#include <QString>

class TranslationService final : public QObject {
    Q_OBJECT
public:
    explicit TranslationService(QObject *parent = nullptr);
    Q_INVOKABLE void translate(const QString &text,
                               const QString &baseUrl, const QString &model, const QString &apiKey,
                               const QString &targetLanguage);
    Q_INVOKABLE void ask(const QImage &image, const QString &question,
                         const QString &baseUrl, const QString &model,
                         const QString &apiKey);
    Q_INVOKABLE void cancel();

signals:
    void finished(const QString &translation);
    void failed(const QString &message);
    void answerFinished(const QString &answer);
    void answerChunk(const QString &chunk);

private:
    QPointer<QNetworkReply> m_translationReply;
    QPointer<QNetworkReply> m_answerReply;
};
