#include "models.h"

#include <QCryptographicHash>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QSaveFile>
#include <QTextStream>
#include <stdexcept>

using namespace Qt::StringLiterals;

namespace {
void writePack(QNetworkAccessManager &network, const QDir &dir, const QJsonObject &pack) {
    if (!QDir().mkpath(dir.path())) throw std::runtime_error("无法创建模型目录");
    const auto origin = u"https://huggingface.co/%1/resolve/%2/"_s.arg(pack.value(u"source"_s).toString(),
                                                                       pack.value(u"revision"_s).toString());
    const auto files = pack.value(u"files"_s).toObject();
    for (auto it = files.begin(); it != files.end(); ++it) {
        const auto path = dir.filePath(it.key());
        const auto expected = it.value().toString().toLatin1();
        QCryptographicHash hash(QCryptographicHash::Sha256);
        QFile existing(path);
        if (existing.open(QIODevice::ReadOnly) && hash.addData(&existing) && hash.result().toHex() == expected) continue;
        existing.close();
        hash.reset();
        QSaveFile file(path);
        if (!file.open(QIODevice::WriteOnly)) throw std::runtime_error(file.errorString().toStdString());
        QTextStream(stdout) << u"正在下载 "_s << pack.value(u"pair"_s).toString() << '/' << it.key() << Qt::endl;

        QNetworkRequest request{QUrl(origin + it.key())};
        request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
        request.setTransferTimeout(60000);
        auto *reply = network.get(request);
        QEventLoop loop;
        bool failedWrite = false;
        auto drain = [&] {
            const auto bytes = reply->readAll();
            if (bytes.isEmpty()) return;
            if (file.write(bytes) != bytes.size()) {
                failedWrite = true;
                if (!reply->isFinished()) reply->abort();
            } else {
                hash.addData(bytes);
            }
        };
        QObject::connect(reply, &QNetworkReply::readyRead, &loop, drain);
        QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
        if (!reply->isFinished()) loop.exec();
        drain();
        const auto error = reply->error() == QNetworkReply::NoError ? QString() : reply->errorString();
        delete reply;
        if (failedWrite) throw std::runtime_error(file.errorString().toStdString());
        if (!error.isEmpty()) throw std::runtime_error(error.toStdString());
        if (hash.result().toHex() != expected)
            throw std::runtime_error(u"模型文件 SHA-256 校验失败：%1"_s.arg(it.key()).toStdString());
        if (!file.commit()) throw std::runtime_error(file.errorString().toStdString());
    }
    QSaveFile manifest(dir.filePath(u"manifest.json"_s));
    const auto json = QJsonDocument(pack).toJson(QJsonDocument::Indented);
    if (!manifest.open(QIODevice::WriteOnly) || manifest.write(json) != json.size() || !manifest.commit())
        throw std::runtime_error(manifest.errorString().toStdString());
}
}

void installModels(const QString &root) {
    QFile catalog(u":/alt-trans/catalog.json"_s);
    if (!catalog.open(QIODevice::ReadOnly)) throw std::runtime_error("无法打开模型列表");
    const auto packs = QJsonDocument::fromJson(catalog.readAll()).object();
    QNetworkAccessManager network;
    int done = 0;
    for (const auto &pair : {u"en-zh"_s, u"zh-en"_s}) {
        const auto pack = packs.value(pair).toObject();
        if (pack.isEmpty() || pack.value(u"files"_s).toObject().isEmpty())
            throw std::runtime_error("内置模型列表不完整");
        writePack(network, QDir(QDir(root).filePath(u"translation/"_s + pair)), pack);
        QTextStream(stdout) << (50 * ++done) << '%' << Qt::endl;
    }
}
