#pragma once

#include <QObject>
#include <QJsonObject>
#include <QString>

class ConfigStore final : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString shortcut READ shortcut WRITE setShortcut NOTIFY changed)
    Q_PROPERTY(QString defaultAction READ defaultAction WRITE setDefaultAction NOTIFY changed)
    Q_PROPERTY(QString targetLanguage READ targetLanguage WRITE setTargetLanguage NOTIFY changed)
    Q_PROPERTY(QString provider READ provider WRITE setProvider NOTIFY changed)
    Q_PROPERTY(QString apiBaseUrl READ apiBaseUrl WRITE setApiBaseUrl NOTIFY changed)
    Q_PROPERTY(QString apiModel READ apiModel WRITE setApiModel NOTIFY changed)
    Q_PROPERTY(QString apiKey READ apiKey WRITE setApiKey NOTIFY changed)
    Q_PROPERTY(bool apiVision READ apiVision WRITE setApiVision NOTIFY changed)
    Q_PROPERTY(int screenIndex READ screenIndex WRITE setScreenIndex NOTIFY changed)
    Q_PROPERTY(bool autoStart READ autoStart WRITE setAutoStart NOTIFY changed)
    Q_PROPERTY(bool offlineModelInstalled READ offlineModelInstalled WRITE setOfflineModelInstalled NOTIFY changed)
    Q_PROPERTY(int modelIdleMinutes READ modelIdleMinutes WRITE setModelIdleMinutes NOTIFY changed)

public:
    explicit ConfigStore(QObject *parent = nullptr);

    QString shortcut() const;
    QString defaultAction() const;
    QString targetLanguage() const;
    QString provider() const;
    QString apiBaseUrl() const;
    QString apiModel() const;
    QString apiKey() const;
    bool apiVision() const;
    int screenIndex() const;
    bool autoStart() const;
    bool offlineModelInstalled() const;
    int modelIdleMinutes() const;

    void setShortcut(const QString &value);
    void setDefaultAction(const QString &value);
    void setTargetLanguage(const QString &value);
    void setProvider(const QString &value);
    void setApiBaseUrl(const QString &value);
    void setApiModel(const QString &value);
    void setApiKey(const QString &value);
    void setApiVision(bool value);
    void setScreenIndex(int value);
    void setAutoStart(bool value);
    void setOfflineModelInstalled(bool value);
    void setModelIdleMinutes(int value);

    Q_INVOKABLE void resetDefaults();
    Q_INVOKABLE QString configPath() const;

signals:
    void changed();

private:
    void setDefaultValues();
    void load();
    void save();
    void syncAutostart() const;
    void loadApiKey();
    QJsonObject m_values;
    QString m_apiKey;
};
