#include "websocket-server.hpp"
#include "platform-catalog.hpp"
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QTimer>
#include <QRandomGenerator>
#include <QHostAddress>
#include <QDateTime>

WebSocketServer::WebSocketServer(quint16 port,QObject *parent):QObject(parent),
 m_server(new QWebSocketServer("Multi-Platform Chat Server",QWebSocketServer::NonSecureMode,this)){
    QByteArray bytes(32,'\0');
    auto *r=QRandomGenerator::system();
    for(int i=0;i<bytes.size();++i)bytes[i]=char(r->bounded(256));
    m_token=QString::fromLatin1(bytes.toHex());
    if(m_server->listen(QHostAddress::LocalHost,port))
        connect(m_server,&QWebSocketServer::newConnection,this,&WebSocketServer::onNewConnection);
}
WebSocketServer::~WebSocketServer(){
    m_server->close();
    auto clients=m_clients;
    m_clients.clear();m_authenticated.clear();
    for(auto *socket:clients){QObject::disconnect(socket,nullptr,this,nullptr);socket->close();delete socket;}
}
void WebSocketServer::setChatAggregator(ChatAggregator *a){
    if(m_aggregator)QObject::disconnect(m_aggregator,nullptr,this,nullptr);
    m_aggregator=a;
    if(a){connect(a,&ChatAggregator::newMessage,this,&WebSocketServer::onNewChatMessage);
       connect(a,&ChatAggregator::historyCleared,this,[this]{broadcastMessage({{"type","clear"}});});}
}
bool WebSocketServer::isRunning()const{return m_server->isListening();}
quint16 WebSocketServer::port()const{return m_server->serverPort();}
int WebSocketServer::clientCount()const{return m_authenticated.size();}
void WebSocketServer::onNewConnection(){
    auto *s=m_server->nextPendingConnection();if(!s)return;
    if(m_clients.size()>=64){s->close();s->deleteLater();return;}
    s->setParent(this);
    s->setMaxAllowedIncomingFrameSize(32768);
    s->setMaxAllowedIncomingMessageSize(32768);
    m_clients.insert(s);
    connect(s,&QWebSocket::textMessageReceived,this,&WebSocketServer::onTextMessageReceived);
    connect(s,&QWebSocket::disconnected,this,&WebSocketServer::onSocketDisconnected);
    QTimer::singleShot(5000,s,[this,s]{if(!m_authenticated.contains(s))s->close(QWebSocketProtocol::CloseCodePolicyViolated,"Authentication required");});
}
void WebSocketServer::onTextMessageReceived(const QString &wire){
    auto *s=qobject_cast<QWebSocket*>(sender());if(!s)return;
    const auto d=QJsonDocument::fromJson(wire.toUtf8());if(!d.isObject())return;
    const auto obj=d.object();const auto type=obj.value("type").toString();
    if(!m_authenticated.contains(s)){
        if(type!="authenticate" || obj.value("token").toString()!=m_token){
            s->close(QWebSocketProtocol::CloseCodePolicyViolated,"Authentication failed");return;
        }
        m_authenticated.insert(s);
        sendToClient(s,{{"type","authenticated"},{"version","2.0.0-dev"}});
        sendHistory(s);
        return;
    }
    if(type=="ping"){sendToClient(s,{{"type","pong"}});return;}
    if(!m_aggregator)return;
    if(type=="ingest"){
        ChatMessage m;m.platform=obj.value("platform").toString();
        m.username=obj.value("username").toString();m.message=obj.value("message").toString();
        const qint64 now=QDateTime::currentMSecsSinceEpoch();
        const qint64 ts=obj.value("timestamp").toInteger(now);
        m.timestamp=(ts>0&&ts<=now+60000&&ts>=now-86400000)?ts:now;
        const auto id=obj.value("id").toString();
        const bool accepted=m_aggregator->ingestExternal(m,id);
        sendToClient(s,{{"type","ack"},{"id",id.left(256)},{"accepted",accepted}});
    }else if(type=="get_platforms"){
        sendToClient(s,{{"type","platforms"},{"native",QJsonArray::fromStringList(m_aggregator->getConnectedPlatforms())},{"collector_recent",QJsonArray::fromStringList(m_aggregator->getRecentCollectorPlatforms())},{"configured",QJsonArray::fromStringList(m_aggregator->getConfiguredPlatforms())}});
    }else if(type=="get_stats"){
        sendToClient(s,{{"type","stats"},{"total_messages",m_aggregator->getTotalMessageCount()},{"native_connected",m_aggregator->getConnectedPlatforms().size()},{"collector_recent",m_aggregator->getRecentCollectorPlatforms().size()}});
    }
}
void WebSocketServer::sendHistory(QWebSocket *s){
    if(!m_aggregator)return;
    QJsonArray messages;
    for(const auto &m:m_aggregator->getRecentMessages(50))messages.append(chatMessageToJson(m));
    sendToClient(s,{{"type","history"},{"messages",messages}});
}
void WebSocketServer::onSocketDisconnected(){
    if(auto *s=qobject_cast<QWebSocket*>(sender())){m_authenticated.remove(s);m_clients.remove(s);s->deleteLater();}
}
void WebSocketServer::onNewChatMessage(const ChatMessage &m){auto o=chatMessageToJson(m);o["type"]="message";broadcastMessage(o);}
void WebSocketServer::broadcastMessage(const QJsonObject &o){const auto clients=m_authenticated;for(auto *s:clients)sendToClient(s,o);}
void WebSocketServer::sendToClient(QWebSocket *s,const QJsonObject &o){
    if(!s||!s->isValid())return;
    if(s->bytesToWrite()>1048576){s->close(QWebSocketProtocol::CloseCodePolicyViolated,"Slow client");return;}
    s->sendTextMessage(QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact)));
}
QJsonObject WebSocketServer::chatMessageToJson(const ChatMessage &m){
    return {{"platform",m.platform},{"username",m.username},{"message",m.message},{"userId",m.userId},
      {"timestamp",m.timestamp},{"isModerator",m.isModerator},{"isSubscriber",m.isSubscriber},{"isOwner",m.isOwner},
      {"isVerified",m.isVerified},{"color",m.color},{"badges",m.badges},{"emotes",m.emotes}};
}
