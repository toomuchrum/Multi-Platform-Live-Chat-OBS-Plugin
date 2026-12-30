#pragma once
#include <QObject>
#include <QWebSocketServer>
#include <QWebSocket>
#include <QSet>
#include <QPointer>
#include "chat-aggregator.hpp"

class WebSocketServer : public QObject {
    Q_OBJECT
public:
    explicit WebSocketServer(quint16 port=8765,QObject *parent=nullptr);
    ~WebSocketServer() override;
    void setChatAggregator(ChatAggregator *aggregator);
    bool isRunning()const;
    quint16 port()const;
    int clientCount()const;
    QString sessionToken()const{return m_token;}
private slots:
    void onNewConnection();
    void onTextMessageReceived(const QString &message);
    void onSocketDisconnected();
    void onNewChatMessage(const ChatMessage &message);
private:
    void sendToClient(QWebSocket *client,const QJsonObject &json);
    void sendHistory(QWebSocket *client);
    void broadcastMessage(const QJsonObject &json);
    QJsonObject chatMessageToJson(const ChatMessage &message);
    QWebSocketServer *m_server;
    QSet<QWebSocket*> m_clients;
    QSet<QWebSocket*> m_authenticated;
    QPointer<ChatAggregator> m_aggregator;
    QString m_token;
};
