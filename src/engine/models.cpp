#include "models.h"

#include <QCryptographicHash>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSaveFile>
#include <QTextStream>
#include <QThread>
#include <functional>
#include <stdexcept>

using namespace Qt::StringLiterals;

namespace {

// Qt reports a stalled transfer as OperationCanceledError, which reads exactly like
// a user cancel. The stall window is therefore wide, and every abort retries from the
// bytes already on disk instead of starting the file over.
constexpr int StallTimeoutMs = 120'000;
constexpr int MaxAttempts = 4;
constexpr int ReportIntervalMs = 250;

QString humanSize(qint64 bytes) {
    if (bytes < 0) return u"未知"_s;
    static const auto units = QStringList{u" B"_s, u" KiB"_s, u" MiB"_s, u" GiB"_s};
    double value = double(bytes);
    int unit = 0;
    while (value >= 1024.0 && unit + 1 < units.size()) {
        value /= 1024.0;
        ++unit;
    }
    return u"%1%2"_s.arg(value, 0, 'f', unit == 0 ? 0 : 1).arg(units.at(unit));
}

struct FileSpec {
    QString name;
    QByteArray sha256;
    qint64 bytes{-1};
};

// Only used for the terminal readout; the app formats sizes itself from the JSON
// progress lines that drive its size and progress display.
struct Progress {
    QString pack;
    QString file;
    QString status;                 // skipped | downloading | file | retry | pack
    qint64 received{0};             // bytes on disk for the current file
    qint64 total{-1};               // size of the current file, -1 when unknown
    qint64 bytesDone{0};            // verified bytes across all packs
    qint64 bytesTotal{-1};          // size of all packs, -1 when unknown
    int attempt{1};
    bool resumed{false};
    QString message;

    QJsonObject toJson() const {
        QJsonObject object{
            {u"pack"_s, pack}, {u"file"_s, file}, {u"status"_s, status},
            {u"received"_s, double(received)}, {u"bytesDone"_s, double(bytesDone)},
            {u"attempt"_s, attempt}, {u"resumed"_s, resumed},
        };
        if (total >= 0) object.insert(u"total"_s, double(total));
        if (bytesTotal >= 0) object.insert(u"bytesTotal"_s, double(bytesTotal));
        if (!message.isEmpty()) object.insert(u"message"_s, message);
        return object;
    }

    QString toText() const {
        const auto id = u"%1/%2"_s.arg(pack, file);
        if (status == u"skipped"_s) return u"已存在 %1（%2）"_s.arg(id, humanSize(total));
        if (status == u"file"_s) return u"已完成 %1"_s.arg(id);
        if (status == u"retry"_s) return u"下载中断，1 秒后从已下载部分继续（第 %1/%2 次）：%3"_s.arg(attempt).arg(MaxAttempts).arg(message);
        if (status == u"pack"_s) return message;
        auto line = u"%1  %2 / %3（总计 %4%）"_s.arg(id, humanSize(received),
                                                     total >= 0 ? humanSize(total) : u"未知"_s,
                                                     bytesTotal > 0 ? QString::number(bytesDone * 100 / bytesTotal) : u"?"_s);
        if (resumed) line += u"（续传）"_s;
        return line;
    }
};

qint64 sizeOnDisk(const QString &path) { return QFileInfo(path).size(); }


QByteArray sha256OfFile(const QString &path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return {};
    QCryptographicHash hash(QCryptographicHash::Sha256);
    return hash.addData(&file) ? hash.result().toHex() : QByteArray();
}

FileSpec specFor(const QString &name, const QJsonValue &value) {
    if (value.isString()) return {name, value.toString().toLatin1(), -1};
    const auto object = value.toObject();
    return {name, object.value(u"sha256"_s).toString().toLatin1(),
            qint64(object.value(u"bytes"_s).toDouble(-1))};
}

// Fetch one file into "<path>.part". The partial file survives an abort, a stall or a
// cancelled download, and the next attempt asks the server for the missing tail. Only a
// byte-exact, SHA-256 verified file is promoted to its final name, so a half download can
// never be mistaken for an installed model.
void downloadFile(QNetworkAccessManager &network, const QString &origin, const FileSpec &spec, const QString &path,
                  const QString &pack, qint64 bytesDone, qint64 bytesTotal,
                  const std::function<void(const Progress &)> &report) {
    const auto part = path + u".part"_s;
    QString lastError;
    for (int attempt = 1; attempt <= MaxAttempts; ++attempt) {
        auto prefix = sizeOnDisk(part);
        // A range-blind attempt can leave more bytes than the file ever has.
        if (spec.bytes > 0 && prefix > spec.bytes) {
            QFile::remove(part);
            prefix = 0;
        }
        if (spec.bytes > 0 && prefix == spec.bytes && sha256OfFile(part) == spec.sha256) {
            QFile::remove(path);
            if (QFile::rename(part, path)) {
                report({pack, spec.name, u"file"_s, prefix, prefix, bytesDone + prefix, bytesTotal, attempt, true, {}});
                return;
            }
            prefix = 0;
        }

        QNetworkRequest request{QUrl(origin + spec.name)};
        request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
        request.setTransferTimeout(StallTimeoutMs);
        if (prefix > 0)
            request.setRawHeader(QByteArrayLiteral("Range"),
                                 QByteArrayLiteral("bytes=") + QByteArray::number(prefix) + '-');

        auto *reply = network.get(request);
        const bool resumed = prefix > 0;
        QFile out(part);
        if (!out.open(resumed ? QIODevice::Append : QIODevice::WriteOnly)) {
            delete reply;
            throw std::runtime_error(u"无法写入 %1：%2"_s.arg(path, out.errorString()).toStdString());
        }

        qint64 written = 0;
        qint64 announced = spec.bytes;
        bool writeFailed = false;
        QElapsedTimer sinceReport;
        sinceReport.start();
        auto publish = [&](bool force) {
            if (!force && sinceReport.isValid() && sinceReport.elapsed() < ReportIntervalMs) return;
            sinceReport.restart();
            const auto received = prefix + written;
            report({pack, spec.name, u"downloading"_s, received, announced,
                    bytesDone + received, bytesTotal, attempt, resumed, {}});
        };
        auto drain = [&] {
            auto bytes = reply->readAll();
            if (bytes.isEmpty()) return;
            const qint64 room = spec.bytes > 0 ? spec.bytes - prefix - written : -1;
            if (room >= 0 && bytes.size() > room) {
                // The server ignored Range and keeps sending from the start.
                bytes = bytes.left(int(room));
                if (!reply->isFinished()) reply->abort();
            }
            if (!bytes.isEmpty() && out.write(bytes) != bytes.size()) {
                writeFailed = true;
                if (!reply->isFinished()) reply->abort();
                return;
            }
            written += bytes.size();
        };
        QEventLoop body;
        QObject::connect(reply, &QNetworkReply::readyRead, &body, drain);
        QObject::connect(reply, &QNetworkReply::downloadProgress, &body, [&](qint64 got, qint64 whole) {
            Q_UNUSED(got)
            if (announced < 0 && whole > 0) announced = prefix + whole;
            drain();
            publish(false);
        });
        QObject::connect(reply, &QNetworkReply::finished, &body, &QEventLoop::quit);
        drain();
        if (!reply->isFinished()) body.exec();
        drain();
        out.flush();
        out.close();

        const QString error = reply->error() == QNetworkReply::NoError ? QString() : reply->errorString();
        const auto status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        delete reply;
        if (writeFailed) throw std::runtime_error(u"写入 %1 失败"_s.arg(path).toStdString());

        const qint64 onDisk = sizeOnDisk(part);
        publish(true);
        if (!error.isEmpty()) {
            // Keep the partial file: the next attempt, maybe after an app restart, starts here.
            lastError = error;
        } else if (resumed && status != 206) {
            lastError = u"服务器没有按断点续传返回（HTTP %1）"_s.arg(status);
            QFile::remove(part);   // what arrived is the whole file, not the missing tail
        } else if (spec.bytes > 0 && onDisk != spec.bytes) {
            lastError = u"文件不完整（已收到 %1，应为 %2）"_s.arg(humanSize(onDisk), humanSize(spec.bytes));
            if (onDisk > spec.bytes) QFile::remove(part);
        } else if (sha256OfFile(part) != spec.sha256) {
            lastError = u"SHA-256 校验失败"_s;
            QFile::remove(part);   // corrupt, so it is worth nothing to a retry
        } else {
            QFile::remove(path);
            if (!QFile::rename(part, path))
                throw std::runtime_error(u"无法保存 %1"_s.arg(path).toStdString());
            report({pack, spec.name, u"file"_s, onDisk, onDisk, bytesDone + onDisk, bytesTotal, attempt, resumed, {}});
            return;
        }

        if (attempt < MaxAttempts) {
            report({pack, spec.name, u"retry"_s, onDisk, spec.bytes, bytesDone, bytesTotal, attempt, resumed, lastError});
            QThread::msleep(1000);
        }
    }
    throw std::runtime_error(u"%1 下载未完成：%2（已保留 %3，下次会从这部分继续）"_s
                                 .arg(spec.name, lastError, humanSize(sizeOnDisk(part)))
                                 .toStdString());
}

void writePack(QNetworkAccessManager &network, const QDir &dir, const QJsonObject &pack, qint64 bytesTotal,
               qint64 &doneBytes, const std::function<void(const Progress &)> &report) {
    if (!QDir().mkpath(dir.path())) throw std::runtime_error("无法创建模型目录");
    const auto pair = pack.value(u"pair"_s).toString();
    const auto origin = u"https://huggingface.co/%1/resolve/%2/"_s.arg(pack.value(u"source"_s).toString(),
                                                                       pack.value(u"revision"_s).toString());
    const auto files = pack.value(u"files"_s).toObject();
    for (auto it = files.begin(); it != files.end(); ++it) {
        const auto spec = specFor(it.key(), it.value());
        const auto path = dir.filePath(spec.name);
        if (QFileInfo::exists(path) && sha256OfFile(path) == spec.sha256) {
            const auto size = spec.bytes > 0 ? spec.bytes : sizeOnDisk(path);
            QFile::remove(path + u".part"_s);   // an older attempt left a tail nobody needs now
            doneBytes += size;
            report({pair, spec.name, u"skipped"_s, size, size, doneBytes, bytesTotal, 1, false, {}});
            continue;
        }
        downloadFile(network, origin, spec, path, pair, doneBytes, bytesTotal, report);
        doneBytes += spec.bytes > 0 ? spec.bytes : sizeOnDisk(path);
    }

    QSaveFile manifest(dir.filePath(u"manifest.json"_s));
    const auto json = QJsonDocument(pack).toJson(QJsonDocument::Indented);
    if (!manifest.open(QIODevice::WriteOnly) || manifest.write(json) != json.size() || !manifest.commit())
        throw std::runtime_error(manifest.errorString().toStdString());
}

}   // namespace

void installModels(const QString &root, ModelProgressMode progressMode) {
    QFile catalog(u":/alt-trans/catalog.json"_s);
    if (!catalog.open(QIODevice::ReadOnly)) throw std::runtime_error("无法打开模型列表");
    const auto packs = QJsonDocument::fromJson(catalog.readAll()).object();

    QList<QJsonObject> order;
    qint64 bytesTotal = 0;
    bool sizesKnown = true;
    for (const auto &pair : {u"en-zh"_s, u"zh-en"_s}) {
        const auto pack = packs.value(pair).toObject();
        if (pack.isEmpty() || pack.value(u"files"_s).toObject().isEmpty())
            throw std::runtime_error("内置模型列表不完整");
        const auto size = qint64(pack.value(u"bytes"_s).toDouble(-1));
        if (size < 0) sizesKnown = false; else bytesTotal += size;
        order.append(pack);
    }
    if (!sizesKnown) bytesTotal = -1;

    auto report = [&](const Progress &progress) {
        if (progressMode == ModelProgressMode::Json) {
            QJsonObject payload;
            payload.insert(u"download"_s, progress.toJson());
            QTextStream(stdout) << QString::fromUtf8(QJsonDocument(payload).toJson(QJsonDocument::Compact)) << Qt::endl;
        } else {
            QTextStream(stdout) << progress.toText() << Qt::endl;
        }
    };

    QNetworkAccessManager network;
    qint64 doneBytes = 0;
    int packsDone = 0;
    for (const auto &pack : order) {
        const auto pair = pack.value(u"pair"_s).toString();
        writePack(network, QDir(QDir(root).filePath(u"translation/"_s + pair)), pack, bytesTotal, doneBytes, report);
        // Keep the old percent line: command-line users and the previous build both read it.
        report({pair, {}, u"pack"_s, doneBytes, -1, doneBytes, bytesTotal, 1, false,
                u"%1%"_s.arg(packsDone == 0 ? 50 : 100)});
        ++packsDone;
    }
}
