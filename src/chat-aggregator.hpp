#pragma once
#include <QObject>
#include <QMap>
#include <QList>
#include <QSet>
#include <QQueue>
#include "platform-handler.hpp"

class ChatAggregator : public QObject {
    Q_OBJECT
public:
    explicit ChatAggregator(QObject *parent=nullptr);
    ~ChatAggregator() override;
    void addPlatform(const QString &platform,const QString &channelId,const QString &authToken="");
    void removePlatform(const QString &platform);
    void disconnectAll();
    QList<ChatMessage> getRecentMessages(int count=100) const;
    QList<ChatMessage> getMessagesByPlatform(const QString &platform,int count=50) const;
    QStringList getConnectedPlatforms() const;
    QStringList getConfiguredPlatforms() const;
    QStringList getRecentCollectorPlatforms() const;
    int getTotalMessageCount() const;
    int getMessageCountByPlatform(const QString &platform) const;
    void setMaxHistorySize(int size);
    int getMaxHistorySize() const;
    void setMessageFilter(const QStringList &keywords);
    void clearMessageFilter();
    void clearHistory();
    // Local collector: true means accepted, not proof of a native API connection.
    bool ingestExternal(ChatMessage message,const QString &stableId);
signals:
    void newMessage(const ChatMessage &message);
    void platformConnected(const QString &platform);
    void platformDisconnected(const QString &platform);
    void platformError(const QString &platform,const QString &error);
    void messageFiltered(const ChatMessage &message);
    void historyCleared();
private:
    PlatformHandler *createHandler(const QString &platform);
    bool shouldFilterMessage(const ChatMessage &message) const;
    bool acceptMessage(ChatMessage message);
    QMap<QString,PlatformHandler*> m_handlers;
    QList<ChatMessage> m_messageHistory;
    QMap<QString,int> m_messageCounts;
    QMap<QString,qint64> m_collectorLast;
    QSet<QString> m_seen;
    QQueue<QString> m_seenOrder;
    QStringList m_filterKeywords;
    int m_maxHistorySize=500;
    int m_total=0;
};
