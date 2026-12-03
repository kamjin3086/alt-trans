#pragma once

#include <QStringList>
#include <memory>

class OfflineInference {
public:
    explicit OfflineInference(QString models);
    ~OfflineInference();
    QStringList translate(const QStringList &texts, const QString &target);

private:
    struct Model;
    Model &load(const QString &pair);
    QStringList translateBatch(const QStringList &texts, const QString &target, bool protectTerms);
    QString m_root;
    QString m_pair;
    std::unique_ptr<Model> m_model;
};
