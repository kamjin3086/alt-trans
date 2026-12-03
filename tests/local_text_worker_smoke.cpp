#include "app/localtextworker.h"

#include <QCoreApplication>
#include <QFile>
#include <QJsonDocument>
#include <cstdio>
#include <QTimer>

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    const QStringList args{QStringLiteral("--echo")};
    if (app.arguments().mid(1) == args) {
        QFile input, output;
        if (!input.open(stdin, QIODevice::ReadOnly) || !output.open(stdout, QIODevice::WriteOnly)) return 1;
        for (;;) {
            const auto line = input.readLine();
            if (line.isEmpty()) break;
            auto result = QJsonDocument::fromJson(line).object();
            result.insert(QStringLiteral("pid"), QCoreApplication::applicationPid());
            output.write(QJsonDocument(result).toJson(QJsonDocument::Compact) + '\n');
            if (!output.flush()) return 2;
        }
        return 0;
    }
    LocalTextWorker worker;
    const auto executable = QCoreApplication::applicationFilePath();
    QTimer::singleShot(5000, &app, [&app] { app.exit(1); });
    worker.submit(executable, args, {{QStringLiteral("sequence"), 1}}, [&](const QJsonObject &first) {
        const auto firstPid = first.value(QStringLiteral("pid")).toInt();
        if (!firstPid || first.value(QStringLiteral("sequence")).toInt() != 1) { app.exit(2); return; }
        worker.submit(executable, args, {{QStringLiteral("sequence"), 2}}, [&, firstPid](const QJsonObject &second) {
            if (second.value(QStringLiteral("pid")).toInt() != firstPid ||
                second.value(QStringLiteral("sequence")).toInt() != 2) { app.exit(3); return; }
            worker.setKeepWarm(false);
            worker.submit(executable, args, {}, [&, firstPid](const QJsonObject &third) {
                const auto thirdPid = third.value(QStringLiteral("pid")).toInt();
                if (!thirdPid || thirdPid == firstPid) { app.exit(4); return; }
                worker.submit(executable, args, {}, [&, thirdPid](const QJsonObject &fourth) {
                    const auto fourthPid = fourth.value(QStringLiteral("pid")).toInt();
                    app.exit(fourthPid && fourthPid != thirdPid ? 0 : 5);
                });
            });
        });
    });
    return app.exec();
}
