#include "chat-aggregator.hpp"
#include "platform-catalog.hpp"
#include "platform-handlers/youtube-handler.hpp"
#include "platform-handlers/twitch-handler.hpp"
#include "platform-handlers/rumble-handler.hpp"
#include <QDateTime>

ChatAggregator::ChatAggregator(QObject *parent):QObject(parent){}
ChatAggregator::~ChatAggregator(){disconnectAll();}
PlatformHandler *ChatAggregator::createHandler(const QString &p){
    if(p=="youtube") return new YouTubeHandler(this);
    if(p=="twitch") return new TwitchHandler(this);
    if(p=="rumble") return new RumbleHandler(this);
    return nullptr;
}
void ChatAggregator::addPlatform(const QString &platform,const QString &channel,const QString &token){
    const auto p=canonicalPlatform(platform);
    if(!hasNativeAdapter(p)){
        emit platformError(p,isKnownPlatform(p) ? "Use the local browser collector for this platform; no native API adapter is configured." : "Unknown platform.");
        return;
    }
    removePlatform(p);
    auto *h=createHandler(p);
    if(!h) return;
    m_handlers.insert(p,h);
    connect(h,&PlatformHandler::messageReceived,this,[this,p,h](ChatMessage m){
        if(m_handlers.value(p)!=h)return;
        m.platform=p;
        acceptMessage(m);
    });
    connect(h,&PlatformHandler::connectionStatusChanged,this,[this,p,h](bool active){
        if(m_handlers.value(p)!=h)return;
        if(active) emit platformConnected(p);else emit platformDisconnected(p);
    });
    connect(h,&PlatformHandler::errorOccurred,this,[this,p,h](const QString &error){
        if(m_handlers.value(p)==h)emit platformError(p,error);
    });
    if(!h->connect(channel,token)){
        m_handlers.remove(p);
        QObject::disconnect(h,nullptr,this,nullptr);
        h->disconnect();
        h->deleteLater();
        emit platformError(p,"Connection could not be started. Check the platform credentials and channel.");
    }
}
void ChatAggregator::removePlatform(const QString &p){
    const auto key=canonicalPlatform(p);
    if(auto *h=m_handlers.take(key)){
        QObject::disconnect(h,nullptr,this,nullptr);
        h->disconnect();h->deleteLater();emit platformDisconnected(key);
    }
}
void ChatAggregator::disconnectAll(){
    const auto keys=m_handlers.keys();
    for(const auto &key:keys)removePlatform(key);
}
QStringList ChatAggregator::getConfiguredPlatforms() const{return m_handlers.keys();}
QStringList ChatAggregator::getConnectedPlatforms() const {
    QStringList out;
    for(auto it=m_handlers.cbegin();it!=m_handlers.cend();++it)
        if(it.value()->isConnected())out.append(it.key());
    return out;
}
QStringList ChatAggregator::getRecentCollectorPlatforms() const{
    QStringList out;
    const qint64 now=QDateTime::currentMSecsSinceEpoch();
    for(auto i=m_collectorLast.cbegin();i!=m_collectorLast.cend();++i)
        if(now-i.value()<=120000)out.append(i.key());
    return out;
}
QList<ChatMessage> ChatAggregator::getRecentMessages(int count) const{
    const int n=qBound(0,count,static_cast<int>(m_messageHistory.size()));
    return m_messageHistory.mid(m_messageHistory.size()-n);
}
QList<ChatMessage> ChatAggregator::getMessagesByPlatform(const QString &p,int count) const{
    QList<ChatMessage> out;const auto key=canonicalPlatform(p);
    for(int i=static_cast<int>(m_messageHistory.size())-1;i>=0 && out.size()<count;--i)
        if(m_messageHistory[i].platform==key)out.prepend(m_messageHistory[i]);
    return out;
}
int ChatAggregator::getTotalMessageCount() const{return m_total;}
int ChatAggregator::getMessageCountByPlatform(const QString &p) const{return m_messageCounts.value(canonicalPlatform(p));}
int ChatAggregator::getMaxHistorySize()const{return m_maxHistorySize;}
void ChatAggregator::setMaxHistorySize(int n){
    m_maxHistorySize=qBound(100,n,10000);
    while(m_messageHistory.size()>m_maxHistorySize)m_messageHistory.removeFirst();
}
void ChatAggregator::setMessageFilter(const QStringList &keys){m_filterKeywords.clear();for(const auto &k:keys)if(!k.trimmed().isEmpty())m_filterKeywords<<k.trimmed();}
void ChatAggregator::clearMessageFilter(){m_filterKeywords.clear();}
void ChatAggregator::clearHistory(){m_messageHistory.clear();emit historyCleared();}
bool ChatAggregator::shouldFilterMessage(const ChatMessage &m)const{
    for(const auto &k:m_filterKeywords)if(m.message.contains(k,Qt::CaseInsensitive)||m.username.contains(k,Qt::CaseInsensitive))return true;
    return false;
}
bool ChatAggregator::acceptMessage(ChatMessage m){
    m.platform=canonicalPlatform(m.platform);
    m.username=m.username.trimmed();m.message=m.message.trimmed();
    if(!isKnownPlatform(m.platform)||m.username.isEmpty()||m.message.isEmpty()||m.username.size()>128||m.message.size()>4000)return false;
    if(shouldFilterMessage(m)){emit messageFiltered(m);return false;}
    m_messageHistory.append(m);
    while(m_messageHistory.size()>m_maxHistorySize)m_messageHistory.removeFirst();
    ++m_total;++m_messageCounts[m.platform];
    emit newMessage(m);return true;
}
bool ChatAggregator::ingestExternal(ChatMessage m,const QString &stableId){
    m.platform=canonicalPlatform(m.platform);
    if(!isKnownPlatform(m.platform)||stableId.isEmpty()||stableId.size()>256)return false;
    const auto key=m.platform+":"+stableId;
    if(m_seen.contains(key))return false;
    // Record only accepted IDs; timestamp used for a recent-message indicator, not a connection claim.
    if(!acceptMessage(m))return false;
    m_seen.insert(key);m_seenOrder.enqueue(key);
    while(m_seenOrder.size()>10000)m_seen.remove(m_seenOrder.dequeue());
    m_collectorLast[m.platform]=QDateTime::currentMSecsSinceEpoch();
    return true;
}
