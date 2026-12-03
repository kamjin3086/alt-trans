#include "inference.h"
#include "models.h"
#include "ocr.h"

#include <QCommandLineParser>
#include <QCoreApplication>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTextStream>
#include <cstdio>
#include <stdexcept>

using namespace Qt::StringLiterals;

namespace {
void process(QJsonObject &result, OfflineInference &engine, const QJsonObject &request) {
    const auto kind = request.value(u"kind"_s).toString();
    const auto target = request.value(u"target"_s).toString();
    const auto data = QByteArray::fromBase64Encoding(request.value(u"data"_s).toString().toLatin1(), QByteArray::AbortOnBase64DecodingErrors);
    if (!data) throw std::runtime_error("本地翻译请求损坏");
    if (kind == u"text"_s) {
        const auto text = QString::fromUtf8(data.decoded).trimmed();
        if (text.isEmpty()) throw std::runtime_error("请输入要翻译的文字");
        result.insert(u"text"_s, text);
        result.insert(u"translation"_s, engine.translate({text}, target).constFirst());
        return;
    }
    QJsonArray blocks;
    if (kind == u"png"_s) {
        blocks = recognize(data.decoded);
        result.insert(u"raw_blocks"_s, blocks);
    } else if (kind == u"blocks"_s && !target.isEmpty()) {
        blocks = QJsonDocument::fromJson(data.decoded).array();
    } else {
        throw std::runtime_error("无效的本地翻译请求");
    }
    if (blocks.isEmpty()) throw std::runtime_error("没有可复用的识别结果，请重新框选");
    if (!target.isEmpty() && !request.value(u"all_text"_s).toBool()) {
        QJsonArray body;
        for (const auto &block : std::as_const(blocks)) if (!block.toObject().value(u"chrome"_s).toBool()) body.append(block);
        if (!body.isEmpty()) blocks = body;
    }
    QStringList source;
    for (const auto &block : std::as_const(blocks)) {
        const auto text = block.toObject().value(u"text"_s).toString();
        if (text.isEmpty()) throw std::runtime_error("识别结果不完整，请重新框选");
        source << text;
    }
    result.insert(u"text"_s, source.join(u"\n\n"_s));
    if (!target.isEmpty()) {
        const auto translated = engine.translate(source, target);
        for (qsizetype i = 0; i < blocks.size(); ++i) {
            auto block = blocks[i].toObject();
            block.insert(u"translation"_s, translated[i]);
            blocks.replace(i, block);
        }
        result.insert(u"translation"_s, translated.join(u"\n\n"_s));
    }
    result.insert(u"blocks"_s, blocks);
}
}

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    QCommandLineParser parser;
    parser.setApplicationDescription(u"Alt-Trans native offline OCR and translation engine"_s);
    parser.addHelpOption();
    const QCommandLineOption models(u"models"_s, u"Local model directory"_s, u"directory"_s);
    const QCommandLineOption download(u"download"_s, u"Install the verified model packs"_s);
    const QCommandLineOption worker(u"worker"_s, u"Read JSON requests from stdin"_s);
    const QCommandLineOption progress(u"progress"_s, u"Download progress output: text or json"_s, u"mode"_s,
                                      u"text"_s);
    parser.addOptions({models, download, worker, progress});
    parser.process(app);
    if (parser.value(models).isEmpty() || parser.isSet(download) == parser.isSet(worker)) parser.showHelp(2);
    if (parser.isSet(download)) {
        const auto mode = parser.value(progress) == u"json"_s ? ModelProgressMode::Json : ModelProgressMode::Text;
        try {
            installModels(parser.value(models), mode);
            return 0;
        } catch (const std::exception &error) {
            QTextStream(stderr) << QString::fromUtf8(error.what()) << Qt::endl;
            return 1;
        }
    }
    OfflineInference engine(parser.value(models));
    QFile input, output;
    if (!input.open(stdin, QIODevice::ReadOnly) || !output.open(stdout, QIODevice::WriteOnly)) return 1;
    for (;;) {
        const auto line = input.readLine();
        if (line.isEmpty()) break;
        QJsonObject result;
        try {
            const auto request = QJsonDocument::fromJson(line);
            if (!request.isObject()) throw std::runtime_error("无效的本地翻译请求");
            process(result, engine, request.object());
        } catch (const std::exception &error) {
            result.insert(u"error"_s, QString::fromUtf8(error.what()));
        }
        const auto response = QJsonDocument(result).toJson(QJsonDocument::Compact) + '\n';
        if (output.write(response) != response.size() || !output.flush()) return 1;
    }
    return 0;
}
