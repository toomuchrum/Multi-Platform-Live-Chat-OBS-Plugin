#pragma once
#include "../platform-handler.hpp"
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QTimer>
#include <QSet>
#include <QQueue>
#include <QByteArray>
#include <QUrl>
#include <QUrlQuery>

class YouTubeHandler final : public PlatformHandler {
    Q_OBJECT
public:
    explicit YouTubeHandler(QObject *parent = nullptr);
    ~YouTubeHandler() override;
    QString platformName() const override;
    bool connect(const QString &channelId, const QString &authToken = "") override;
    void disconnect() override;

    // Pure, offline-testable parsing of documented API shapes.
    static QString parseVideoId(const QString &value);
    static bool parseMessage(const QJsonObject &item, ChatMessage &message, QString &id);
private slots:
    void onPollTimer();
private:
    enum class RequestKind { Search, Video, Chat };
    void request(RequestKind kind, const QString &endpoint, const QUrlQuery &query);
    void handleReply(QNetworkReply *reply, RequestKind kind);
    void parseChatMessages(const QJsonObject &json);
    void retry(const QString &reason, int delayMs);
    void stopWithError(const QString &reason);
    void setConnected(bool connected);
    bool remember(const QString &id);
    QNetworkAccessManager *m_networkManager;
    QTimer *m_pollTimer;
    QNetworkReply *m_reply = nullptr;
    QByteArray m_body;
    bool m_tooLarge = false;
    bool m_active = false;
    bool m_oauth = false;
    bool m_channelLookup = false;
    bool m_directChat = false;
    QString m_videoId;
    QString m_liveChatId;
    QString m_nextPageToken;
    QString m_lastError;
    QSet<QString> m_seen;
    QQueue<QString> m_seenOrder;
    int m_retryDelayMs = 5000;
};
