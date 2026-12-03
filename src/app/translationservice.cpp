#include "app/translationservice.h"

#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QUrl>
#include <QScopeGuard>
#include <QBuffer>
#include <QSharedPointer>

namespace {
QString completionUrl(const QString &baseUrl) {
    return baseUrl.trimmed().endsWith(QLatin1Char('/'))
        ? baseUrl.trimmed() + QStringLiteral("chat/completions")
        : baseUrl.trimmed() + QStringLiteral("/chat/completions");
}
}

TranslationService::TranslationService(QObject *parent) : QObject(parent) {}

void TranslationService::cancel() {
    if (m_translationReply) {
        auto *reply = m_translationReply.data();
        QObject::disconnect(reply, nullptr, this, nullptr);
        reply->abort();
        reply->deleteLater();
        m_translationReply = nullptr;
    }
    if (m_answerReply) {
        auto *reply = m_answerReply.data();
        QObject::disconnect(reply, nullptr, this, nullptr);
        reply->abort();
        reply->deleteLater();
        m_answerReply = nullptr;
    }
}

void TranslationService::translate(const QString &text,
                                   const QString &baseUrl, const QString &model, const QString &apiKey,
                                   const QString &targetLanguage) {
    if (m_translationReply) {
        auto *oldReply = m_translationReply.data();
        QObject::disconnect(oldReply, nullptr, this, nullptr);
        oldReply->abort();
        oldReply->deleteLater();
        m_translationReply = nullptr;
    }
    QNetworkRequest request(QUrl(completionUrl(baseUrl)));
    request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    const auto effectiveKey = apiKey.isEmpty() ? qEnvironmentVariable("ALTRANS_API_KEY") : apiKey;
    if (!effectiveKey.isEmpty()) request.setRawHeader("Authorization", QByteArray("Bearer ") + effectiveKey.toUtf8());

    QJsonObject body{
        {QStringLiteral("model"), model},
        {QStringLiteral("messages"), QJsonArray{
            QJsonObject{{QStringLiteral("role"), QStringLiteral("system")}, {QStringLiteral("content"), QStringLiteral("Translate faithfully to %1. Return only the translation.").arg(targetLanguage)}},
            QJsonObject{{QStringLiteral("role"), QStringLiteral("user")}, {QStringLiteral("content"), text}}
        }}
    };
    auto *manager = new QNetworkAccessManager(this);
    auto *reply = manager->post(request, QJsonDocument(body).toJson(QJsonDocument::Compact));
    m_translationReply = reply;
    connect(reply, &QNetworkReply::finished, this, [this, reply, manager] {
        const auto guard = qScopeGuard([&] { reply->deleteLater(); manager->deleteLater(); });
        if (m_translationReply == reply) m_translationReply = nullptr;
        if (reply->error() != QNetworkReply::NoError) { emit failed(reply->errorString()); return; }
        QJsonParseError error;
        const auto json = QJsonDocument::fromJson(reply->readAll(), &error);
        const auto content = json.object().value("choices").toArray().at(0).toObject().value("message").toObject().value("content").toString();
        if (error.error != QJsonParseError::NoError || content.isEmpty()) { emit failed(QStringLiteral("服务返回了无法识别的响应")); return; }
        emit finished(content.trimmed());
    });
}

void TranslationService::ask(const QImage &image, const QString &question,
                             const QString &baseUrl, const QString &model,
                             const QString &apiKey) {
    if (m_answerReply) {
        auto *oldReply = m_answerReply.data();
        QObject::disconnect(oldReply, nullptr, this, nullptr);
        oldReply->abort();
        oldReply->deleteLater();
        m_answerReply = nullptr;
    }
    if (image.isNull()) { emit failed(QStringLiteral("没有可发送的选区图片")); return; }
    QBuffer buffer;
    buffer.open(QIODevice::WriteOnly);
    image.save(&buffer, "PNG");
    const auto dataUrl = QStringLiteral("data:image/png;base64,") + QString::fromLatin1(buffer.data().toBase64());

    QNetworkRequest request(QUrl(completionUrl(baseUrl)));
    request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    const auto effectiveKey = apiKey.isEmpty() ? qEnvironmentVariable("ALTRANS_API_KEY") : apiKey;
    if (!effectiveKey.isEmpty()) request.setRawHeader("Authorization", QByteArray("Bearer ") + effectiveKey.toUtf8());
    QJsonArray content{
        QJsonObject{{QStringLiteral("type"), QStringLiteral("text")}, {QStringLiteral("text"), question}},
        QJsonObject{{QStringLiteral("type"), QStringLiteral("image_url")}, {QStringLiteral("image_url"), QJsonObject{{QStringLiteral("url"), dataUrl}, {QStringLiteral("detail"), QStringLiteral("auto")}}}}
    };
    QJsonObject body{{QStringLiteral("model"), model}, {QStringLiteral("stream"), true}, {QStringLiteral("messages"), QJsonArray{
        QJsonObject{{QStringLiteral("role"), QStringLiteral("user")}, {QStringLiteral("content"), content}}
    }}};
    auto *manager = new QNetworkAccessManager(this);
    auto *reply = manager->post(request, QJsonDocument(body).toJson(QJsonDocument::Compact));
    m_answerReply = reply;
    const auto accumulated = QSharedPointer<QString>::create();
    connect(reply, &QNetworkReply::readyRead, this, [this, reply, accumulated] {
        while (reply->canReadLine()) {
            const auto line = QString::fromUtf8(reply->readLine()).trimmed();
            if (!line.startsWith(QStringLiteral("data:"))) continue;
            const auto payload = line.mid(5).trimmed();
            if (payload == QStringLiteral("[DONE]")) continue;
            QJsonParseError parseError;
            const auto json = QJsonDocument::fromJson(payload.toUtf8(), &parseError);
            const auto chunk = json.object().value("choices").toArray().at(0).toObject().value("delta").toObject().value("content").toString();
            if (parseError.error == QJsonParseError::NoError && !chunk.isEmpty()) {
                *accumulated += chunk;
                emit answerChunk(chunk);
            }
        }
    });
    connect(reply, &QNetworkReply::finished, this, [this, reply, manager, accumulated] {
        const auto guard = qScopeGuard([&] { reply->deleteLater(); manager->deleteLater(); });
        if (m_answerReply == reply) m_answerReply = nullptr;
        if (reply->error() != QNetworkReply::NoError) { emit failed(reply->errorString()); return; }
        if (!accumulated->isEmpty()) { emit answerFinished(accumulated->trimmed()); return; }
        QJsonParseError error;
        const auto json = QJsonDocument::fromJson(reply->readAll(), &error);
        const auto content = json.object().value("choices").toArray().at(0).toObject().value("message").toObject().value("content").toString();
        if (error.error != QJsonParseError::NoError || content.isEmpty()) { emit failed(QStringLiteral("服务返回了无法识别的回答")); return; }
        emit answerFinished(content.trimmed());
    });
}
