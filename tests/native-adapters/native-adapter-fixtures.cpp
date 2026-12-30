#include "../../src/platform-handlers/youtube-handler.hpp"
#include "../../src/platform-handlers/twitch-handler.hpp"
#include "../../src/platform-handlers/rumble-handler.hpp"
#include <QCoreApplication>
#include <QJsonDocument>
#include <QDebug>
#include <cstdlib>
namespace {
int checks = 0;
void expect(bool condition, const char *description)
{
    ++checks;
    if (!condition) { qCritical() << "FAIL:" << description; std::exit(1); }
}
QJsonObject json(const QByteArray &text) { return QJsonDocument::fromJson(text).object(); }
}
int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    const QString video = "abcdefghijk";
    expect(YouTubeHandler::parseVideoId(video) == video, "YouTube raw video id");
    expect(YouTubeHandler::parseVideoId("https://www.youtube.com/watch?v=abcdefghijk") == video, "YouTube watch URL");
    expect(YouTubeHandler::parseVideoId("https://youtu.be/abcdefghijk") == video, "YouTube short URL");
    expect(YouTubeHandler::parseVideoId("https://www.youtube.com/live/abcdefghijk") == video, "YouTube live URL");
    expect(YouTubeHandler::parseVideoId("https://youtube.com.evil.test/watch?v=abcdefghijk").isEmpty(), "YouTube rejects misleading host");

    ChatMessage msg;
    QString id;
    const auto yt = json(R"JSON({
      "id":"fixture-yt-1",
      "snippet":{"type":"textMessageEvent","hasDisplayContent":true,"displayMessage":"Welcome to the stream","publishedAt":"2025-01-14T16:08:06Z"},
      "authorDetails":{"displayName":"Test Viewer","channelId":"testchannel","profileImageUrl":"https://example.test/avatar.png","isChatModerator":true,"isChatSponsor":true,"isChatOwner":false,"isVerified":true}
    })JSON");
    expect(YouTubeHandler::parseMessage(yt, msg, id), "YouTube documented fixture accepted");
    expect(id == "fixture-yt-1", "YouTube ID for dedup");
    expect(msg.platform == "YouTube" && msg.username == "Test Viewer" && msg.message == "Welcome to the stream", "YouTube normalized text");
    expect(msg.isModerator && msg.isSubscriber && msg.isVerified && !msg.isOwner, "YouTube normalized flags");
    expect(msg.timestamp == 1736870886000LL, "YouTube timestamp");
    auto hidden = yt;
    auto snippet = hidden.value("snippet").toObject();
    snippet["hasDisplayContent"] = false;
    hidden["snippet"] = snippet;
    expect(!YouTubeHandler::parseMessage(hidden, msg, id), "YouTube hidden event skipped");
    hidden.remove("id");
    expect(!YouTubeHandler::parseMessage(hidden, msg, id), "YouTube missing ID rejected");

    ChatMessage twitch;
    QString channel;
    const QString line = "@badges=moderator/1,subscriber/12;color=#FF4500;display-name=Test\\sViewer;id=fixture-twitch;mod=1;subscriber=1;tmi-sent-ts=1736870886000;user-id=123 :testviewer!testviewer@testviewer.tmi.twitch.tv PRIVMSG #mychannel :Hello Twitch";
    expect(TwitchHandler::parseIRCMessage(line, twitch, id, channel), "Twitch tagged PRIVMSG accepted");
    expect(twitch.username == "Test Viewer" && twitch.message == "Hello Twitch", "Twitch tag escaping and text");
    expect(twitch.color == "#FF4500" && twitch.isModerator && twitch.isSubscriber, "Twitch metadata");
    expect(twitch.userId == "123" && twitch.timestamp == 1736870886000LL && id == "fixture-twitch" && channel == "mychannel", "Twitch identifiers and timestamp");
    ChatMessage basic;
    expect(TwitchHandler::parseIRCMessage(":foo!foo@foo.tmi.twitch.tv PRIVMSG #bar :test", basic, id, channel), "Twitch no-tags fallback");
    expect(basic.username == "foo" && basic.message == "test" && id.isEmpty(), "Twitch fallback identity");
    ChatMessage shared;
    expect(TwitchHandler::parseIRCMessage("@id=duplicate;source-id=origin :foo!foo@foo.tmi.twitch.tv PRIVMSG #bar :test", shared, id, channel), "Twitch shared chat");
    expect(id == "origin", "Twitch shared chat prefers source ID for dedup");
    expect(!TwitchHandler::parseIRCMessage("PING :tmi.twitch.tv", basic, id, channel), "Twitch nonchat ignored");
    expect(!TwitchHandler::parseIRCMessage(line + "\r\nPRIVMSG #bar :extra", basic, id, channel), "Twitch rejects multiline parser input");

    expect(RumbleHandler::validApiUrl(QUrl("https://rumble.com/-livestream-api/get-data?key=FIXTURE")), "Rumble exact official HTTPS API route");
    expect(!RumbleHandler::validApiUrl(QUrl("https://rumble.com.evil.test/-livestream-api/get-data?key=FIXTURE")), "Rumble rejects misleading host");
    expect(!RumbleHandler::validApiUrl(QUrl("http://rumble.com/-livestream-api/get-data?key=FIXTURE")), "Rumble rejects plaintext");
    expect(!RumbleHandler::validApiUrl(QUrl("https://rumble.com:8443/-livestream-api/get-data?key=FIXTURE")), "Rumble rejects nonstandard port");
    expect(!RumbleHandler::validApiUrl(QUrl("https://rumble.com/-livestream-api/get-data")), "Rumble rejects missing private URL query");
    const auto snapshot = json(R"JSON({
      "livestreams":[
        {"id":12345,"is_live":true,"stream_key":"REDACTED_FIXTURE","chat":{
          "recent_messages":[
            {"username":"A","text":"second","badges":["moderator"],"created_on":"2025-01-14T16:08:07Z"},
            {"username":"B","text":"first","created_on":"2025-01-14T16:08:06Z"},
            {"username":"B","text":"first","created_on":"2025-01-14T16:08:06Z"},
            {"username":"bad","text":"missing timestamp"}],
          "latest_message":{"username":"A","text":"second","created_on":"2025-01-14T16:08:07Z"},
          "recent_rants":[{"username":"C","text":"rant","amount_cents":100,"created_on":"2025-01-14T16:08:08Z"}]}},
        {"id":"98765","is_live":false,"chat":{"recent_messages":[]}}
      ]})JSON");
    QList<RumbleHandler::SnapshotMessage> messages;
    bool live = false;
    expect(RumbleHandler::parseSnapshot(snapshot, "auto", messages, live) && live, "Rumble fixture active stream");
    expect(messages.size() == 4, "Rumble preserves identical posts but omits malformed and latest duplicate");
    expect(messages[0].message.message == "first" && messages[2].message.message == "second", "Rumble chronological order");
    expect(messages[0].fingerprint == messages[1].fingerprint, "Rumble stable fingerprint for duplicate occurrence counting");
    expect(messages[2].message.isModerator && messages[3].message.badges.value("rumble_rant").toBool(), "Rumble badges and rant");
    expect(messages[3].message.badges.value("rumble_rant_cents").toInt() == 100, "Rumble rant amount metadata");
    expect(RumbleHandler::parseSnapshot(snapshot, "12345", messages, live) && live && messages.size() == 4, "Rumble exact stream ID");
    expect(RumbleHandler::parseSnapshot(snapshot, "98765", messages, live) && !live && messages.isEmpty(), "Rumble offline stream not connected");
    expect(!RumbleHandler::parseSnapshot(json("{}"), "auto", messages, live), "Rumble invalid snapshot rejected");

    // No valid connection is attempted: fixtures never access platform services.
    YouTubeHandler youtube;
    TwitchHandler twitchHandler;
    RumbleHandler rumble;
    expect(!youtube.connect("abcdefghijk", "") && !youtube.isConnected(), "YouTube missing credentials fail");
    expect(!twitchHandler.connect("mychannel", "") && !twitchHandler.isConnected(), "Twitch missing credentials fail");
    expect(!rumble.connect("auto", "https://example.test"), "Rumble invalid URL fails");
    youtube.disconnect(); twitchHandler.disconnect(); rumble.disconnect();
    qInfo() << "PASS" << checks << "offline native adapter checks (no network/live claims)";
    return 0;
}
