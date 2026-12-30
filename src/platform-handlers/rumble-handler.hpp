#pragma once
#include "../platform-handler.hpp"
#include <QTimer>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QByteArray>
#include <QHash>
#include <QQueue>
#include <QUrl>

class RumbleHandler final : public PlatformHandler {
    Q_OBJECT
public:
    struct SnapshotMessage {
        ChatMessage message;
        QString fingerprint;
    };
    explicit RumbleHandler(QObject *parent = nullptr);
    ~RumbleHandler() override;
    QString platformName() const override;
    bool connect(const QString &channelId, const QString &authToken = "") override;
    void disconnect() override;

    // Pure parser for the official Live Stream API v1.1, including its bounded recent-message window.
    static bool parseSnapshot(const QJsonObject &root, const QString &streamId,
                              QList<SnapshotMessage> &messages, bool &hasLiveChat);
    static bool validApiUrl(const QUrl &url);
private slots:
    void onPollTimer();
private:
    void handleReply(QNetworkReply *reply);
    void setConnected(bool connected);
    void retry(const QString &reason, int delayMs);
    void stopWithError(const QString &reason);
    void deliver(const QList<SnapshotMessage> &messages);
    QTimer *m_pollTimer;
    QNetworkAccessManager *m_networkManager;
    QNetworkReply *m_reply = nullptr;
    QUrl m_apiUrl;
    QByteArray m_body;
    bool m_tooLarge = false;
    bool m_active = false;
    QString m_lastError;
    int m_retryMs = 5000;
    QHash<QString, int> m_seenCounts;
    QQueue<QString> m_seenOrder;
};
