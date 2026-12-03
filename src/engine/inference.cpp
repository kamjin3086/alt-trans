#include "inference.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSet>
#include <QThread>
#include <ctranslate2/translator.h>
#include <sentencepiece_processor.h>
#include <algorithm>
#include <stdexcept>
#include <utility>

using namespace Qt::StringLiterals;

namespace {
const QRegularExpression han(uR"([\x{3400}-\x{9fff}\x{f900}-\x{faff}\x{20000}-\x{323af}])"_s);
const QRegularExpression englishWord(uR"((?<!\w)[A-Za-z]+(?:['’][A-Za-z]+)*(?!\w))"_s,
                                     QRegularExpression::UseUnicodePropertiesOption);
const QRegularExpression sentenceBreak(uR"(\r?\n[\r\n\t ]*|(?<=[.!?;])[ \t]+|(?<=[。！？；])(?![。！？；]))"_s);
const QRegularExpression hanRun(han.pattern() + u"+"_s);
const QRegularExpression protectedTerm(uR"(`[^`\n]+`|https?://[^\s<>()`]+(?<![.,;:!?])|\b(?:RTX|GTX|RX|ARC)\s+\d{3,5}(?:\s+(?:Ti|XT|XTX|SUPER))?\b|\b[A-Za-z][A-Za-z_-]*\d+(?:\.\d+)+\b)"_s);

qsizetype countMatches(const QRegularExpression &expression, const QString &text) {
    qsizetype count = 0;
    auto matches = expression.globalMatch(text);
    while (matches.hasNext()) { matches.next(); ++count; }
    return count;
}

QStringList splitKeepingMatches(const QString &text, const QRegularExpression &expression) {
    QStringList parts;
    auto matches = expression.globalMatch(text);
    qsizetype start = 0;
    while (matches.hasNext()) {
        const auto match = matches.next();
        parts << text.mid(start, match.capturedStart() - start) << match.captured();
        start = match.capturedEnd();
    }
    parts << text.mid(start);
    return parts;
}

QString keepWhitespace(const QString &before, const QString &after) {
    qsizetype start = 0, end = before.size();
    while (start < end && before[start].isSpace()) ++start;
    while (end > start && before[end - 1].isSpace()) --end;
    return start == end ? before : before.left(start) + after + before.mid(end);
}

void loadTokenizer(sentencepiece::SentencePieceProcessor &processor, const QString &path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) throw std::runtime_error(file.errorString().toStdString());
    const auto bytes = file.readAll();
    const auto status = processor.LoadFromSerializedProto(std::string_view(bytes.constData(), bytes.size()));
    if (!status.ok()) throw std::runtime_error("离线分词器无法加载");
}
}

struct OfflineInference::Model {
    sentencepiece::SentencePieceProcessor source;
    sentencepiece::SentencePieceProcessor target;
    std::unique_ptr<ctranslate2::Translator> translator;
};

OfflineInference::OfflineInference(QString models) : m_root(std::move(models)) {}
OfflineInference::~OfflineInference() = default;

OfflineInference::Model &OfflineInference::load(const QString &pair) {
    if (m_model && m_pair == pair) return *m_model;
    const QDir dir(QDir(m_root).filePath(u"translation/"_s + pair));
    for (const auto &name : {u"model.bin"_s, u"config.json"_s, u"shared_vocabulary.json"_s, u"source.spm"_s, u"target.spm"_s}) {
        if (!QFileInfo(dir.filePath(name)).isFile())
            throw std::runtime_error(u"缺少 %1 离线模型，请在设置的「离线资源」中安装"_s.arg(pair).toStdString());
    }
    m_model.reset();
    auto next = std::make_unique<Model>();
    loadTokenizer(next->source, dir.filePath(u"source.spm"_s));
    loadTokenizer(next->target, dir.filePath(u"target.spm"_s));
    ctranslate2::ReplicaPoolConfig config;
    config.num_threads_per_replica = qBound(1, QThread::idealThreadCount(), 8);
    next->translator = std::make_unique<ctranslate2::Translator>(dir.path().toStdString(), ctranslate2::Device::CPU,
        ctranslate2::ComputeType::INT8, std::vector<int>{0}, false, config);
    m_pair = pair;
    m_model = std::move(next);
    return *m_model;
}

QStringList OfflineInference::translate(const QStringList &texts, const QString &target) {
    return translateBatch(texts, target, true);
}

QStringList OfflineInference::translateBatch(const QStringList &texts, const QString &target, bool protectTerms) {
    const bool toEnglish = target == u"en"_s;
    if (!toEnglish && target != u"zh-Hans"_s)
        throw std::runtime_error("离线翻译目前只支持简体中文和英语，请在设置中更改目标语言");
    auto needsTranslation = [&](const QString &unit) {
        const auto chinese = countMatches(han, unit);
        return toEnglish ? chinese > 0 : countMatches(englishWord, unit) > chinese;
    };
    QList<QStringList> plans;
    Model *model = nullptr;
    std::vector<std::vector<std::string>> batches;
    struct Span { qsizetype row, column; size_t start, end; };
    QList<Span> spans;
    for (const auto &text : texts) {
        const auto units = splitKeepingMatches(text, sentenceBreak);
        auto &plan = plans.emplaceBack();
        for (qsizetype i = 0; i < units.size(); ++i) {
            const auto &unit = units[i];
            if (toEnglish && i >= 2 && units[i - 1].isEmpty() && !units[i - 2].isEmpty()
                && u"。！？；"_s.contains(units[i - 2].back()) && !unit.isEmpty() && !unit.front().isSpace()) plan << u" "_s;
            if (!toEnglish && needsTranslation(unit) && han.match(unit).hasMatch()) plan << splitKeepingMatches(unit, hanRun);
            else plan << unit;
        }
        for (qsizetype i = 0; i < plan.size(); ++i) {
            if (!needsTranslation(plan[i])) continue;
            if (!model) model = &load(toEnglish ? u"zh-en"_s : u"en-zh"_s);
            const auto tokens = model->source.EncodeAsPieces(plan[i].trimmed().toStdString());
            const auto start = batches.size();
            for (size_t offset = 0; offset < tokens.size(); offset += 384) {
                auto &batch = batches.emplace_back(tokens.begin() + offset, tokens.begin() + std::min(tokens.size(), offset + 384));
                batch.emplace_back("</s>");
            }
            if (batches.size() > start) spans.append(Span{plans.size() - 1, i, start, batches.size()});
        }
    }
    if (batches.empty()) return texts;
    ctranslate2::TranslationOptions options;
    options.beam_size = 4;
    options.max_input_length = 385;
    options.max_decoding_length = 512;
    const auto results = model->translator->translate_batch(batches, options, 16);
    for (const auto &span : spans) {
        QStringList pieces;
        for (size_t i = span.start; i < span.end; ++i)
            pieces << QString::fromStdString(model->target.DecodePieces(results.at(i).hypotheses.at(0)));
        const auto rendered = pieces.join(toEnglish ? u" "_s : QString()).trimmed();
        if (rendered.isEmpty()) throw std::runtime_error("离线模型没有返回译文");
        auto &unit = plans[span.row][span.column];
        unit = keepWhitespace(unit, rendered);
    }
    QStringList translated;
    for (const auto &plan : std::as_const(plans)) translated << plan.join(QString()).trimmed();
    if (!protectTerms) return translated;

    QList<qsizetype> repairRows;
    QList<QStringList> repairParts;
    QStringList fragments;
    for (qsizetype i = 0; i < texts.size(); ++i) {
        auto parts = splitKeepingMatches(texts[i], protectedTerm);
        bool repair = false;
        for (qsizetype j = 1; j < parts.size(); j += 2)
            repair |= translated[i].count(parts[j]) < texts[i].count(parts[j]);
        if (!repair) continue;
        repairRows.append(i);
        for (qsizetype j = 0; j < parts.size(); j += 2) fragments << parts[j];
        repairParts.append(std::move(parts));
    }
    if (!fragments.isEmpty()) {
        const auto recovered = translateBatch(fragments, target, false);
        qsizetype next = 0;
        for (qsizetype i = 0; i < repairRows.size(); ++i) {
            auto &parts = repairParts[i];
            for (qsizetype j = 0; j < parts.size(); j += 2) parts[j] = keepWhitespace(parts[j], recovered[next++].trimmed());
            translated[repairRows[i]] = parts.join(QString()).trimmed();
        }
    }
    return translated;
}
