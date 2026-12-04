#include "app/configstore.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QSaveFile>
#include <QStandardPaths>
#include <QProcess>
#include <QStringList>

namespace {
QString pathForConfig() {
    const auto dir = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
    return dir + QStringLiteral("/config.json");
}
}

ConfigStore::ConfigStore(QObject *parent) : QObject(parent) {
    setDefaultValues();
    load();
}

QString ConfigStore::shortcut() const { return m_values.value("shortcut").toString(); }
QString ConfigStore::defaultAction() const { return m_values.value("defaultAction").toString(); }
QString ConfigStore::targetLanguage() const { return m_values.value("targetLanguage").toString(); }
QString ConfigStore::provider() const { return m_values.value("provider").toString(); }
QString ConfigStore::apiBaseUrl() const { return m_values.value("apiBaseUrl").toString(); }
QString ConfigStore::apiModel() const { return m_values.value("apiModel").toString(); }
QString ConfigStore::apiKey() const { return m_apiKey; }
bool ConfigStore::apiVision() const { return m_values.value("apiVision").toBool(); }
int ConfigStore::screenIndex() const { return m_values.value("screenIndex").toInt(); }
bool ConfigStore::autoStart() const { return m_values.value("autoStart").toBool(); }
bool ConfigStore::offlineModelInstalled() const { return m_values.value("offlineModelInstalled").toBool(); }
// 0 keeps the engine loaded until the app quits, -1 releases it after every job, and
// anything above is the idle window in minutes.
int ConfigStore::modelIdleMinutes() const {
    return m_values.value(QStringLiteral("modelIdleMinutes")).toInt();
}

void ConfigStore::setShortcut(const QString &value) { const auto normalized = value.trimmed(); if (normalized.isEmpty() || shortcut() == normalized) return; m_values["shortcut"] = normalized; save(); emit changed(); }
void ConfigStore::setDefaultAction(const QString &value) { if (defaultAction() != value) { m_values["defaultAction"] = value; save(); emit changed(); } }
void ConfigStore::setTargetLanguage(const QString &value) { if (targetLanguage() != value) { m_values["targetLanguage"] = value; save(); emit changed(); } }
void ConfigStore::setProvider(const QString &value) { if (provider() != value) { m_values["provider"] = value; save(); emit changed(); } }
void ConfigStore::setApiBaseUrl(const QString &value) { if (apiBaseUrl() != value) { m_values["apiBaseUrl"] = value; save(); emit changed(); } }
void ConfigStore::setApiModel(const QString &value) { if (apiModel() != value) { m_values["apiModel"] = value; save(); emit changed(); } }
void ConfigStore::setApiKey(const QString &value) {
    if (m_apiKey == value) return;
    m_apiKey = value;
    // secret-tool is provided by GNOME's Secret Service.  If it is missing,
    // the key remains in memory for this session and ALTRANS_API_KEY can be
    // used as a non-persistent fallback.
    if (!QStandardPaths::findExecutable(QStringLiteral("secret-tool")).isEmpty()) {
        QProcess::execute(QStringLiteral("secret-tool"), QStringList{QStringLiteral("clear"), QStringLiteral("service"), QStringLiteral("io.github.alttrans")});
        if (!m_apiKey.isEmpty()) {
            QProcess process;
            process.start(QStringLiteral("secret-tool"), QStringList{QStringLiteral("store"), QStringLiteral("--label=Alt-Trans API key"), QStringLiteral("service"), QStringLiteral("io.github.alttrans")});
            if (process.waitForStarted(1000)) {
                process.write(m_apiKey.toUtf8());
                process.closeWriteChannel();
                process.waitForFinished(3000);
            }
        }
    }
    emit changed();
}
void ConfigStore::setApiVision(bool value) { if (apiVision() != value) { m_values["apiVision"] = value; save(); emit changed(); } }
// -1 means "capture the screen the main window is on"; 0 and up are a fixed monitor.
void ConfigStore::setScreenIndex(int value) { value = qMax(-1, value); if (screenIndex() != value) { m_values["screenIndex"] = value; save(); emit changed(); } }
void ConfigStore::setAutoStart(bool value) { if (autoStart() != value) { m_values["autoStart"] = value; save(); syncAutostart(); emit changed(); } }
void ConfigStore::setOfflineModelInstalled(bool value) { if (offlineModelInstalled() != value) { m_values["offlineModelInstalled"] = value; save(); emit changed(); } }

void ConfigStore::setModelIdleMinutes(int value) {
    if (modelIdleMinutes() == value) return;
    m_values["modelIdleMinutes"] = value;
    save();
    emit changed();
}

void ConfigStore::resetDefaults() {
    setDefaultValues();
    save();
    syncAutostart();
    emit changed();
}

void ConfigStore::setDefaultValues() {
    m_values = QJsonObject{
        // One default everywhere: Super+Shift is free on GNOME, KDE and Windows,
        // and Q/W sit under the left hand, unlike Ctrl+Alt+T.
        {"shortcut", QStringLiteral("Super+Shift+Q")},
        {"defaultAction", QStringLiteral("translate")},
        {"targetLanguage", QStringLiteral("zh-Hans")},
        {"provider", QStringLiteral("offline")},
        {"apiBaseUrl", QStringLiteral("https://api.openai.com/v1")},
        {"apiModel", QStringLiteral("gpt-4.1-mini")},
        {"apiVision", true},
        {"screenIndex", -1},
        {"autoStart", true},
        {"offlineModelInstalled", false},
        {"modelIdleMinutes", 0}
    };
}

QString ConfigStore::configPath() const { return pathForConfig(); }

void ConfigStore::load() {
    QFile file(pathForConfig());
    if (!file.open(QIODevice::ReadOnly)) { loadApiKey(); syncAutostart(); return; }
    QJsonParseError error;
    const auto json = QJsonDocument::fromJson(file.readAll(), &error);
    if (error.error != QJsonParseError::NoError || !json.isObject()) { loadApiKey(); syncAutostart(); return; }
    const auto object = json.object();
    for (auto it = object.begin(); it != object.end(); ++it) {
        if (m_values.contains(it.key())) m_values[it.key()] = it.value();
    }
    // Older builds stored a warm/cold switch with a fixed two-minute idle window. Keep
    // anyone who turned caching off from suddenly holding the model in memory; the rest
    // get the new default of never releasing.
    if (object.contains(QStringLiteral("keepModelWarm")) && !object.contains(QStringLiteral("modelIdleMinutes")))
        m_values[QStringLiteral("modelIdleMinutes")] = object.value(QStringLiteral("keepModelWarm")).toBool(true) ? 0 : -1;
    if (defaultAction() != QStringLiteral("translate") && defaultAction() != QStringLiteral("extract")
        && defaultAction() != QStringLiteral("screenshot")) m_values["defaultAction"] = QStringLiteral("translate");
    loadApiKey();
    syncAutostart();
}

void ConfigStore::save() {
    const auto path = pathForConfig();
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) return;
    file.write(QJsonDocument(m_values).toJson(QJsonDocument::Indented));
    file.commit();
}

void ConfigStore::syncAutostart() const {
#ifndef Q_OS_WIN
    const auto path = QStandardPaths::writableLocation(QStandardPaths::ConfigLocation) + QStringLiteral("/autostart/io.github.alttrans.desktop");
    if (!autoStart()) {
        QFile::remove(path);
        return;
    }
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) return;
    file.write("[Desktop Entry]\nType=Application\nName=Alt-Trans\nExec=alt-trans --background\nX-GNOME-Autostart-enabled=true\n");
    file.commit();
#endif
}

void ConfigStore::loadApiKey() {
    if (!QStandardPaths::findExecutable(QStringLiteral("secret-tool")).isEmpty()) {
        QProcess process;
        process.start(QStringLiteral("secret-tool"), QStringList{QStringLiteral("lookup"), QStringLiteral("service"), QStringLiteral("io.github.alttrans")});
        if (process.waitForFinished(1500) && process.exitCode() == 0) m_apiKey = QString::fromUtf8(process.readAllStandardOutput()).trimmed();
    }
}
