#pragma once

#include <QByteArray>
#include <QJsonObject>
#include <QObject>
#include <QStringList>
#include <QTimer>
#include <functional>

class QProcess;

// Runs one request at a time over private stdin/stdout pipes. No service or socket.
class LocalTextWorker final : public QObject {
public:
    using Completion = std::function<void(const QJsonObject &)>;
    explicit LocalTextWorker(QObject *parent = nullptr);
    ~LocalTextWorker() override;

    void submit(const QString &program, const QStringList &arguments, const QJsonObject &request, Completion completion);
    void cancel();
    void setKeepWarm(bool keepWarm);
    void releaseModel();

private:
    void finish(const QJsonObject &response);
    void stopProcess();

    QProcess *m_process{nullptr};
    QTimer m_idle;
    QTimer m_deadline;
    Completion m_completion;
    QByteArray m_request;
    bool m_keepWarm{true};
    bool m_releaseAfterJob{false};
};
