#include "ocr.h"

#include <QCoreApplication>
#include <QFile>
#include <QJsonObject>
#include <QRegularExpression>
#include <QRect>
#include <leptonica/allheaders.h>
#include <tesseract/baseapi.h>
#include <algorithm>
#include <memory>
#include <stdexcept>

using namespace Qt::StringLiterals;

namespace {
struct Word { QString text; QRect rect; double confidence; };
struct Line { QList<Word> words; QRect rect; double height; bool chrome; };

bool hasLetterOrNumber(const QString &text) {
    return std::any_of(text.begin(), text.end(), [](QChar c) { return c.isLetterOrNumber(); });
}

double median(QList<double> values) {
    std::sort(values.begin(), values.end());
    return (values[(values.size() - 1) / 2] + values[values.size() / 2]) / 2;
}

bool isChrome(const QString &text, const QList<double> &confidence) {
    static const QRegularExpression age(uR"(^(?:[\w.-]+\s*[·•+.-]?\s*)?\d+\s*(?:(?:s|sec|min|m|hr|h|d|days?|mo|yr)\.?\s+ago|(?:分钟|小时|天|月|年)\s*前)$)"_s,
                                        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression actions(uR"(\b(?:reply|share|award|save|report)\b|回复|分享|奖励|举报|收藏)"_s,
                                            QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression startsWithNumber(uR"(^\W*\d)"_s);
    static const QRegularExpression endsSentence(uR"([.。?？]$)"_s);
    static const QRegularExpression latin(uR"(\b[A-Za-z]+\b)"_s);
    static const QRegularExpression han(uR"([\x{3400}-\x{9fff}])"_s);
    const auto score = median(confidence);
    const bool numbered = startsWithNumber.match(text).hasMatch();
    if (text.size() <= 90) {
        if (age.match(text).hasMatch()) return true;
        const auto first = actions.match(text);
        if (first.hasMatch() && actions.match(text, first.capturedEnd()).hasMatch()
            && (!endsSentence.match(text).hasMatch() || numbered)) return true;
    }
    auto matches = latin.globalMatch(text);
    int count = 0;
    bool acronyms = true;
    while (matches.hasNext()) {
        const auto word = matches.next().captured();
        ++count;
        acronyms &= word.size() <= 4 && word == word.toUpper();
    }
    if (count >= 2 && count <= 6 && acronyms && !han.match(text).hasMatch()) return score < 70 || numbered;
    return confidence.size() <= 6 && score < 45;
}

QJsonArray parseTsv(const QString &tsv) {
    static const QRegularExpression chineseSpaces(uR"((?<=[\x{3400}-\x{9fff}]) +(?=[\x{3400}-\x{9fff}，。！？；：]))"_s);
    QJsonArray blocks;
    QList<Line> group;
    QList<Word> words;
    QString paragraphKey, lineKey;
    auto finishGroup = [&] {
        if (group.isEmpty()) return;
        QRect rect;
        QStringList source;
        QList<double> heights;
        for (const auto &line : std::as_const(group)) {
            rect = rect.united(line.rect);
            heights.append(line.height);
            for (const auto &word : line.words) source.append(word.text);
        }
        blocks.append(QJsonObject{{u"text"_s, source.join(u' ').remove(chineseSpaces)},
            {u"x"_s, rect.x()}, {u"y"_s, rect.y()}, {u"width"_s, rect.width()}, {u"height"_s, rect.height()},
            {u"line_height"_s, qRound(median(heights))}, {u"chrome"_s, group.front().chrome}});
        group.clear();
    };
    auto finishLine = [&] {
        while (words.size() > 1 && (words.front().text == u"@"_s ||
               (words.front().confidence < 60 && !hasLetterOrNumber(words.front().text)))) words.removeFirst();
        QRect rect;
        QStringList text;
        QList<double> heights, scores;
        for (const auto &word : std::as_const(words)) {
            rect = rect.united(word.rect);
            text.append(word.text);
            if (hasLetterOrNumber(word.text)) {
                heights.append(word.rect.height());
                scores.append(word.confidence);
            }
        }
        if (!scores.isEmpty()) {
            const bool chrome = isChrome(text.join(u' '), scores);
            if (!group.isEmpty()) {
                const auto &previous = group.back();
                if (chrome != previous.chrome || qAbs(words.front().rect.x() - previous.words.front().rect.x()) > 1.4 * previous.height
                    || rect.top() - previous.rect.bottom() - 1 > 1.25 * previous.height) finishGroup();
            }
            group.append(Line{words, rect, median(heights), chrome});
        }
        words.clear();
    };
    for (const auto &row : tsv.split(u'\n')) {
        const auto fields = row.split(u'\t');
        if (fields.size() < 12 || fields[0] != u"5"_s || fields[11].trimmed().isEmpty()) continue;
        const auto paragraph = fields[1] + u'/' + fields[2] + u'/' + fields[3];
        if (lineKey != fields[4] || paragraphKey != paragraph) finishLine();
        if (paragraphKey != paragraph) finishGroup();
        paragraphKey = paragraph;
        lineKey = fields[4];
        words.append(Word{fields[11].trimmed(), QRect(fields[6].toInt(), fields[7].toInt(), fields[8].toInt(), fields[9].toInt()),
                          qMax(0.0, fields[10].toDouble())});
    }
    finishLine();
    finishGroup();
    return blocks;
}

qsizetype textSize(const QJsonArray &blocks) {
    qsizetype size = 0;
    for (const auto &block : blocks) size += block.toObject().value(u"text"_s).toString().remove(u' ').size();
    return size;
}
}

QJsonArray recognize(const QByteArray &png) {
    auto release = [](PIX *pix) { pixDestroy(&pix); };
    std::unique_ptr<PIX, decltype(release)> image(pixReadMemPng(reinterpret_cast<const l_uint8 *>(png.constData()), png.size()), release);
    if (!image) throw std::runtime_error("选区没有可识别的图像");
    tesseract::TessBaseAPI ocr;
#ifdef Q_OS_WIN
    const auto datapath = (QCoreApplication::applicationDirPath() + u"/tessdata"_s).toUtf8();
    // Read via Qt so installations under non-ASCII Windows usernames work.
    const auto readModel = [](const char *filename, std::vector<char> *data) {
        QFile file(QString::fromUtf8(filename));
        if (!file.open(QIODevice::ReadOnly)) return false;
        const auto contents = file.readAll();
        data->assign(contents.begin(), contents.end());
        return !data->empty();
    };
    const auto init = ocr.Init(datapath.constData(), 0, "eng+chi_sim", tesseract::OEM_DEFAULT,
                               nullptr, 0, nullptr, nullptr, false, readModel);
#else
    const auto init = ocr.Init(nullptr, "eng+chi_sim");
#endif
    if (init != 0)
        throw std::runtime_error("本地 OCR 失败，请检查 Tesseract 英文和简体中文语言包");
    std::vector<std::string> languages;
    ocr.GetLoadedLanguagesAsVector(&languages);
    if (std::find(languages.begin(), languages.end(), "eng") == languages.end()
        || std::find(languages.begin(), languages.end(), "chi_sim") == languages.end())
        throw std::runtime_error("本地 OCR 失败，请检查 Tesseract 英文和简体中文语言包");
    auto pass = [&](tesseract::PageSegMode mode) {
        ocr.SetPageSegMode(mode);
        ocr.SetImage(image.get());
        std::unique_ptr<char[]> tsv(ocr.GetTSVText(0));
        return tsv ? parseTsv(QString::fromUtf8(tsv.get())) : QJsonArray{};
    };
    const auto first = pass(tesseract::PSM_AUTO);
    const auto block = first.at(0).toObject();
    if (first.size() > 1 || block.value(u"height"_s).toDouble() > 1.5 * block.value(u"line_height"_s).toDouble()) return first;
    const auto second = pass(tesseract::PSM_SINGLE_BLOCK);
    if (first.isEmpty() && second.isEmpty()) throw std::runtime_error("未识别到文字，请框选清晰的文字区域");
    return textSize(second) >= textSize(first) ? second : first;
}
