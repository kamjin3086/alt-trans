#include "app/localtextworker.h"

#include <QJsonDocument>
#include <QProcess>
#include <utility>

using namespace Qt::StringLiterals;

LocalTextWorker::LocalTextWorker(QObject *parent) : QObject(parent) {
    m_idle.setSingleShot(true);
    connect(&m_idle, &QTimer::timeout, this, &LocalTextWorker::stopProcess);
    m_deadline.setSingleShot(true);
    m_deadline.setInterval(60000);
    connect(&m_deadline, &QTimer::timeout, this, [this] {
        stopProcess();
        finish({{u"error"_s, u"本地识别或翻译超时，请缩小选区或缩短文字"_s}});
    });
}

LocalTextWorker::~LocalTextWorker() {
    stopProcess();
    // The event loop may already be stopped; reap anything queued for deleteLater.
    for (auto *process : findChildren<QProcess *>(QString(), Qt::FindDirectChildrenOnly)) {
        if (process->state() == QProcess::NotRunning) continue;
        process->kill();
        process->waitForFinished(500);
    }
}

void LocalTextWorker::submit(const QString &program, const QStringList &arguments, const QJsonObject &request,
                             Completion completion) {
    cancel();
    m_idle.stop();
    m_completion = std::move(completion);
    m_request = QJsonDocument(request).toJson(QJsonDocument::Compact) + '\n';
    m_deadline.start();
    if (m_process && m_process->state() == QProcess::Running
        && m_process->program() == program && m_process->arguments() == arguments) {
        m_process->write(std::exchange(m_request, {}));
        return;
    }
    stopProcess();
    auto *process = m_process = new QProcess(this);
    connect(process, &QProcess::started, this, [this, process] {
        if (process == m_process) process->write(std::exchange(m_request, {}));
    });
    connect(process, &QProcess::readyReadStandardOutput, this, [this, process] {
        if (process != m_process || !process->canReadLine()) return;
        const auto doc = QJsonDocument::fromJson(process->readLine());
        if (doc.isObject()) finish(doc.object());
        else {
            stopProcess();
            finish({{u"error"_s, u"本地翻译进程返回了无效结果"_s}});
        }
    });
    connect(process, &QProcess::readyReadStandardError, this, [process] { process->readAllStandardError(); });
    connect(process, &QProcess::errorOccurred, this, [this, process](QProcess::ProcessError error) {
        if (process != m_process || error != QProcess::FailedToStart) return;
        stopProcess();
        finish({{u"error"_s, u"无法启动本地翻译引擎，请重新安装应用"_s}});
    });
    connect(process, qOverload<int, QProcess::ExitStatus>(&QProcess::finished), this, [this, process] {
        if (process != m_process) return;
        stopProcess();
        finish({{u"error"_s, u"本地翻译进程异常退出"_s}});
    });
    process->start(program, arguments);
}

void LocalTextWorker::cancel() {
    if (!m_completion) return;
    m_completion = {};
    m_request.clear();
    m_deadline.stop();
    stopProcess();
}

void LocalTextWorker::setIdleMinutes(int minutes) {
    m_idleMinutes = minutes;
    if (m_idleMinutes < 0 && !m_completion) stopProcess();
    else if (m_idleMinutes > 0 && m_process && !m_completion) m_idle.start(m_idleMinutes * 60'000);
    else if (m_idleMinutes <= 0) m_idle.stop();
}

void LocalTextWorker::releaseModel() {
    if (m_completion) m_releaseAfterJob = true;
    else stopProcess();
}

void LocalTextWorker::finish(const QJsonObject &response) {
    m_deadline.stop();
    auto completion = std::exchange(m_completion, {});
    const bool release = std::exchange(m_releaseAfterJob, false);
    if (m_idleMinutes < 0 || release) stopProcess();
    else if (m_process && m_idleMinutes > 0) m_idle.start(m_idleMinutes * 60'000);
    if (completion) completion(response);
}

void LocalTextWorker::stopProcess() {
    m_idle.stop();
    if (auto *process = std::exchange(m_process, nullptr)) {
        disconnect(process, nullptr, this, nullptr);
        if (process->state() == QProcess::NotRunning) process->deleteLater();
        else {
            connect(process, qOverload<int, QProcess::ExitStatus>(&QProcess::finished), process, &QObject::deleteLater);
            connect(process, &QProcess::errorOccurred, process, [process](QProcess::ProcessError error) {
                if (error == QProcess::FailedToStart) process->deleteLater();
            });
            process->kill();
        }
    }
}
