#pragma once
#include "../platform-handler.hpp"
#include <QWebSocket>
#include <QTimer>
#include <QElapsedTimer>
#include <QMap>
#include <QSet>
#include <QQueue>

class TwitchHandler final : public PlatformHandler {
    Q_OBJECT
public:
    explicit TwitchHandler(QObject *parent = nullptr);
    ~TwitchHandler() override;
    QString platformName() const override;
    bool connect(const QString &channelId, const QString &authToken = "") override;
    void disconnect() override;

    // Native adapter is deliberately receive-only.
    void sendMessage(const QString &message) override;
    static bool parseIRCMessage(const QString &line, ChatMessage &message,
                                QString &messageId, QString &channel);
private slots:
    void onWebSocketConnected();
    void onWebSocketDisconnected();
    void onWebSocketError(QAbstractSocket::SocketError error);
    void onTextMessageReceived(const QString &message);
    void onPingTimer();
    void openSocket();
private:
    void setConnected(bool connected);
    void scheduleReconnect();
    void stopWithError(const QString &reason);
    void processLine(const QString &line);
    bool remember(const QString &messageId);
    QWebSocket *m_webSocket;
    QTimer *m_pingTimer;
    QTimer *m_reconnectTimer;
    QTimer *m_joinTimer;
    QElapsedTimer m_lastReceived;
    QString m_nickname;
    QString m_lastError;
    bool m_active = false;
    bool m_authenticated = false;
    int m_retryMs = 2000;
    QSet<QString> m_seen;
    QQueue<QString> m_seenOrder;
};
