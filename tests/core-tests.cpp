#include <QtTest/QtTest>
#include <QSignalSpy>
#include <QWebSocket>
#include <QJsonDocument>
#include <QJsonObject>
#include "chat-aggregator.hpp"
#include "websocket-server.hpp"
#include "platform-catalog.hpp"

class CoreTests:public QObject {
 Q_OBJECT
private slots:
 void canonical(){
    QCOMPARE(canonicalPlatform("Pilled.net"),QString("pilled"));
    QCOMPARE(canonicalPlatform("SOOPLive"),QString("soop"));
    QCOMPARE(canonicalPlatform("Twitter/X"),QString("x"));
    QVERIFY(isKnownPlatform("dailymotion"));
    QVERIFY(!hasNativeAdapter("pilled"));
 }
 void ingress(){
    ChatAggregator a;QSignalSpy spy(&a,&ChatAggregator::newMessage);
    ChatMessage m;m.platform="Pilled.net";m.username="reader";m.message="Hello";
    QVERIFY(a.ingestExternal(m,"1"));QCOMPARE(a.getTotalMessageCount(),1);
    QVERIFY(!a.ingestExternal(m,"1"));QCOMPARE(a.getTotalMessageCount(),1);
    QCOMPARE(a.getRecentMessages().first().platform,QString("pilled"));
    QVERIFY(a.getConnectedPlatforms().isEmpty());
    QVERIFY(a.getRecentCollectorPlatforms().contains("pilled"));
    m.platform="unknown";QVERIFY(!a.ingestExternal(m,"2"));
    QCOMPARE(spy.size(),1);
    a.clearHistory();QVERIFY(a.getRecentMessages().isEmpty());
 }
 void authenticatedBridge(){
    ChatAggregator a;WebSocketServer server(0);server.setChatAggregator(&a);
    QVERIFY(server.isRunning());const QUrl url(QString("ws://127.0.0.1:%1").arg(server.port()));
    QWebSocket bad;QSignalSpy badClose(&bad,&QWebSocket::disconnected);QSignalSpy badRead(&bad,&QWebSocket::textMessageReceived);
    bad.open(url);QTRY_VERIFY(bad.isValid());bad.sendTextMessage("{\"type\":\"get_stats\"}");
    QTRY_VERIFY(!badClose.isEmpty());QCOMPARE(badRead.size(),0);
    QWebSocket client;QSignalSpy received(&client,&QWebSocket::textMessageReceived);
    client.open(url);QTRY_VERIFY(client.isValid());
    auto send=[&](QJsonObject j){client.sendTextMessage(QString::fromUtf8(QJsonDocument(j).toJson(QJsonDocument::Compact)));};
    send({{"type","authenticate"},{"token",server.sessionToken()}});QTRY_VERIFY(received.size()>=2);
    QCOMPARE(server.clientCount(),1);
    send({{"type","ingest"},{"platform","pilled"},{"id","unit-123"},{"username","test"},{"message","<b>plain text</b>"}});
    QTRY_COMPARE(a.getTotalMessageCount(),1);
    QCOMPARE(a.getRecentMessages().first().message,QString("<b>plain text</b>"));
    send({{"type","ingest"},{"platform","pilled"},{"id","unit-123"},{"username","test"},{"message","again"}});
    QTRY_VERIFY(received.size()>=5);QCOMPARE(a.getTotalMessageCount(),1);
    client.close();
 }
};
QTEST_GUILESS_MAIN(CoreTests)
#include "core-tests.moc"
