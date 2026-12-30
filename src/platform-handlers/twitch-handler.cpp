#include "twitch-handler.hpp"
#include <QRegularExpression>
#include <QUrl>

namespace {
const QRegularExpression LoginRx(QStringLiteral("^[A-Za-z0-9_]{1,25}$"));
const QRegularExpression TokenRx(QStringLiteral("^[A-Za-z0-9._~-]{1,4096}$"));
constexpr int MaxSeen = 4096;
constexpr qsizetype MaxLine = 8192;
constexpr qsizetype MaxSocketMessage = 128 * 1024;

// IRCv3 tag values use backslash escapes, not URL encoding.
QString decodeTag(const QString &encoded)
{
    QString value;
    value.reserve(encoded.size());
    for (qsizetype i = 0; i < encoded.size(); ++i) {
        if (encoded.at(i) != QChar('\\')) { value += encoded.at(i); continue; }
        if (++i >= encoded.size()) break;
        const QChar c = encoded.at(i);
        switch (c.unicode()) {
        case ':': value += ';'; break;
        case 's': value += ' '; break;
        case '\\': value += '\\'; break;
        case 'r': value += '\r'; break;
        case 'n': value += '\n'; break;
        default: value += c; break;
        }
    }
    return value;
}

QMap<QString, QString> parseTags(const QString &tagString)
{
    QMap<QString, QString> tags;
    for (const QString &tag : tagString.split(';', Qt::SkipEmptyParts)) {
        if (tags.size() >= 128) break;
        const qsizetype eq = tag.indexOf('=');
        const QString key = (eq < 0 ? tag : tag.left(eq));
        if (key.isEmpty() || key.size() > 128) continue;
        tags.insert(key, eq < 0 ? QString() : decodeTag(tag.mid(eq + 1)));
    }
    return tags;
}

QString normalizeChannel(QString channel)
{
    channel = channel.trimmed();
    if (channel.startsWith('#')) channel.remove(0, 1);
    if (channel.contains("://")) {
        const QUrl url(channel, QUrl::StrictMode);
        const QString host = url.host().toLower();
        if (!url.isValid() || url.scheme() != "https" ||
            (host != "twitch.tv" && host != "www.twitch.tv" && host != "m.twitch.tv")) return {};
        channel = url.path().section('/', 1, 1);
    }
    return LoginRx.match(channel).hasMatch() ? channel.toLower() : QString();
}
}

TwitchHandler::TwitchHandler(QObject *parent)
    : PlatformHandler(parent),
      m_webSocket(new QWebSocket("", QWebSocketProtocol::VersionLatest, this)),
      m_pingTimer(new QTimer(this)), m_reconnectTimer(new QTimer(this)), m_joinTimer(new QTimer(this))
{
    m_reconnectTimer->setSingleShot(true);
    m_joinTimer->setSingleShot(true);
    m_webSocket->setMaxAllowedIncomingFrameSize(MaxSocketMessage);
    m_webSocket->setMaxAllowedIncomingMessageSize(MaxSocketMessage);
    QObject::connect(m_webSocket, &QWebSocket::connected, this, &TwitchHandler::onWebSocketConnected);
    QObject::connect(m_webSocket, &QWebSocket::disconnected, this, &TwitchHandler::onWebSocketDisconnected);
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
    QObject::connect(m_webSocket, &QWebSocket::errorOccurred, this, &TwitchHandler::onWebSocketError);
#else
    QObject::connect(m_webSocket, QOverload<QAbstractSocket::SocketError>::of(&QWebSocket::error),
                     this, &TwitchHandler::onWebSocketError);
#endif
    QObject::connect(m_webSocket, &QWebSocket::textMessageReceived, this, &TwitchHandler::onTextMessageReceived);
    QObject::connect(m_webSocket, &QWebSocket::pong, this, [this]() { m_lastReceived.restart(); });
    QObject::connect(m_pingTimer, &QTimer::timeout, this, &TwitchHandler::onPingTimer);
    QObject::connect(m_reconnectTimer, &QTimer::timeout, this, &TwitchHandler::openSocket);
    QObject::connect(m_joinTimer, &QTimer::timeout, this, [this]() {
        if (!m_active || m_connected) return;
        if (m_lastError != "Twitch authentication/join timed out; retrying.") {
            m_lastError = "Twitch authentication/join timed out; retrying.";
            emit errorOccurred(m_lastError);
        }
        m_webSocket->abort();
        scheduleReconnect();
    });
}

TwitchHandler::~TwitchHandler() { disconnect(); }
QString TwitchHandler::platformName() const { return QStringLiteral("Twitch"); }

bool TwitchHandler::connect(const QString &channelId, const QString &authToken)
{
    disconnect();
    m_channelId = normalizeChannel(channelId);
    if (m_channelId.isEmpty()) {
        emit errorOccurred("Twitch requires a valid channel login or Twitch channel URL.");
        return false;
    }

    // Existing dialog exposes one masked field: login:oauth:token (or login:token).
    const QString credentials = authToken.trimmed();
    const qsizetype colon = credentials.indexOf(':');
    if (colon < 1) {
        emit errorOccurred("Twitch requires login:oauth:token with a user access token granted chat:read.");
        return false;
    }
    m_nickname = credentials.left(colon).toLower();
    m_authToken = credentials.mid(colon + 1);
    if (m_authToken.startsWith("oauth:", Qt::CaseInsensitive)) m_authToken.remove(0, 6);
    if (!LoginRx.match(m_nickname).hasMatch() || !TokenRx.match(m_authToken).hasMatch()) {
        m_authToken.clear();
        emit errorOccurred("Twitch login/token format is invalid.");
        return false;
    }
    m_active = true;
    // Return true for an accepted configuration, not evidence of network connectivity.
    m_reconnectTimer->start(0);
    return true;
}

void TwitchHandler::disconnect()
{
    m_active = false;
    m_authenticated = false;
    m_pingTimer->stop();
    m_joinTimer->stop();
    m_reconnectTimer->stop();
    m_webSocket->abort();
    m_lastReceived.invalidate();
    m_authToken.clear();
    m_nickname.clear();
    m_seen.clear();
    m_seenOrder.clear();
    m_lastError.clear();
    m_retryMs = 2000;
    setConnected(false);
}

void TwitchHandler::sendMessage(const QString &message)
{
    Q_UNUSED(message);
    // Sending, moderation and bot privileges are outside this receive-only adapter.
    emit errorOccurred("Twitch adapter is read-only.");
}

void TwitchHandler::openSocket()
{
    if (!m_active || m_webSocket->state() != QAbstractSocket::UnconnectedState) return;
    m_authenticated = false;
    m_joinTimer->start(20000);
    m_webSocket->open(QUrl(QStringLiteral("wss://irc-ws.chat.twitch.tv:443")));
}

void TwitchHandler::onWebSocketConnected()
{
    if (!m_active) { m_webSocket->abort(); return; }
    m_lastReceived.start();
    // TLS certificate failures are not ignored. No user text is ever sent to chat.
    m_webSocket->sendTextMessage("CAP REQ :twitch.tv/tags twitch.tv/commands\r\n");
    m_webSocket->sendTextMessage("PASS oauth:" + m_authToken + "\r\n");
    m_webSocket->sendTextMessage("NICK " + m_nickname + "\r\n");
    m_joinTimer->start(15000);
    m_pingTimer->start(30000);
}

void TwitchHandler::setConnected(bool connected)
{
    if (m_connected != connected) {
        m_connected = connected;
        emit connectionStatusChanged(connected);
    }
}

void TwitchHandler::scheduleReconnect()
{
    if (!m_active || m_reconnectTimer->isActive()) return;
    m_reconnectTimer->start(m_retryMs);
    m_retryMs = qMin(m_retryMs * 2, 60000);
}

void TwitchHandler::onWebSocketDisconnected()
{
    m_pingTimer->stop();
    m_joinTimer->stop();
    m_authenticated = false;
    setConnected(false);
    scheduleReconnect();
}

void TwitchHandler::onWebSocketError(QAbstractSocket::SocketError error)
{
    Q_UNUSED(error);
    if (!m_active) return;
    // Never expose a protocol response containing an OAuth token.
    const QString reason = "Twitch transport failed; retrying.";
    if (reason != m_lastError) { m_lastError = reason; emit errorOccurred(reason); }
    setConnected(false);
    m_webSocket->abort();
    m_pingTimer->stop();
    m_joinTimer->stop();
    scheduleReconnect();
}

void TwitchHandler::stopWithError(const QString &reason)
{
    disconnect();
    emit errorOccurred(reason);
}

void TwitchHandler::onTextMessageReceived(const QString &message)
{
    if (!m_active) return;
    m_lastReceived.restart();
    if (message.size() > MaxSocketMessage) { stopWithError("Twitch message batch exceeded size limit."); return; }
    // Each WebSocket text message contains complete IRC lines, possibly batched.
    for (QString line : message.split('\n', Qt::SkipEmptyParts)) {
        if (line.endsWith('\r')) line.chop(1);
        if (!m_active) break;
        if (line.size() <= MaxLine) processLine(line);
    }
}

void TwitchHandler::processLine(const QString &line)
{
    if (line.startsWith("PING ")) {
        m_webSocket->sendTextMessage("PONG " + line.mid(5) + "\r\n");
        return;
    }

    // Strip optional tags and prefix for exact IRC command dispatch.
    QString body = line;
    QMap<QString, QString> tags;
    if (body.startsWith('@')) {
        const auto space = body.indexOf(' ');
        if (space < 0) return;
        tags = parseTags(body.mid(1, space - 1));
        body = body.mid(space + 1);
    }
    QString prefix;
    if (body.startsWith(':')) {
        const auto space = body.indexOf(' ');
        if (space < 0) return;
        prefix = body.mid(1, space - 1);
        body = body.mid(space + 1);
    }
    const QString command = body.section(' ', 0, 0);
    QString args = body.mid(command.size()).trimmed();
    if (command == "NOTICE") {
        const QString id = tags.value("msg-id");
        if (id == "login_authentication_failed" || id == "msg_banned" ||
            id == "msg_channel_suspended" || id == "msg_requires_verified_phone_number" ||
            args.contains("Login authentication failed", Qt::CaseInsensitive) ||
            args.contains("Improperly formatted auth", Qt::CaseInsensitive) ||
            args.contains("Invalid NICK", Qt::CaseInsensitive)) {
            stopWithError("Twitch denied authentication or channel access. Verify login and chat:read authorization.");
        }
        return; // Never display untrusted NOTICE contents with credentials.
    }
    if (command == "001") {
        if (!m_authenticated) {
            m_authenticated = true;
            m_webSocket->sendTextMessage("JOIN #" + m_channelId + "\r\n");
        }
        return;
    }
    if (command == "RECONNECT") {
        setConnected(false);
        m_webSocket->abort();
        scheduleReconnect();
        return;
    }
    if (!m_authenticated) return;
    const QString channel = "#" + m_channelId;
    const QString firstArg = args.section(' ', 0, 0);
    if ((command == "ROOMSTATE" && firstArg.compare(channel, Qt::CaseInsensitive) == 0) ||
        (command == "JOIN" && args.remove(':').compare(channel, Qt::CaseInsensitive) == 0 &&
         prefix.section('!', 0, 0).compare(m_nickname, Qt::CaseInsensitive) == 0)) {
        m_joinTimer->stop();
        m_retryMs = 2000;
        m_lastError.clear();
        setConnected(true);
        return;
    }
    if (command == "PART" && prefix.section('!', 0, 0).compare(m_nickname, Qt::CaseInsensitive) == 0 &&
        firstArg.compare(channel, Qt::CaseInsensitive) == 0) {
        setConnected(false);
        m_webSocket->abort();
        scheduleReconnect();
        return;
    }

    ChatMessage msg;
    QString id, origin;
    if (!parseIRCMessage(line, msg, id, origin) || origin != m_channelId) return;
    // A successfully received message also proves that the room was joined.
    m_joinTimer->stop();
    m_retryMs = 2000;
    m_lastError.clear();
    setConnected(true);
    if (id.isEmpty() || remember(id)) emit messageReceived(msg);
}

bool TwitchHandler::parseIRCMessage(const QString &line, ChatMessage &msg, QString &id, QString &channel)
{
    if (line.isEmpty() || line.size() > MaxLine || line.contains('\r') || line.contains('\n')) return false;
    static const QRegularExpression rx(QStringLiteral(
        "^(?:@([^ ]+) )?:([^ !]+)![^ ]+ PRIVMSG #([A-Za-z0-9_]{1,25}) :(.*)$"));
    const auto match = rx.match(line);
    if (!match.hasMatch()) return false;
    const auto tags = parseTags(match.captured(1));
    msg.platform = "Twitch";
    msg.username = tags.value("display-name");
    if (msg.username.isEmpty()) msg.username = match.captured(2);
    msg.username = msg.username.left(256);
    msg.message = match.captured(4).left(4096);
    if (msg.username.isEmpty() || msg.message.isEmpty()) return false;
    if (msg.message.startsWith(QChar(0x01)) && msg.message.endsWith(QChar(0x01)) &&
        msg.message.startsWith(QString(QChar(0x01)) + "ACTION "))
        msg.message = msg.message.mid(8, msg.message.size() - 9);
    channel = match.captured(3).toLower();
    id = tags.value("source-id"); // Shared chat duplicates use the source message ID.
    if (id.isEmpty()) id = tags.value("id");
    id = id.left(512);
    msg.userId = tags.value("user-id").left(128);
    const QString color = tags.value("color");
    if (QRegularExpression(QStringLiteral("^#[0-9A-Fa-f]{6}$")).match(color).hasMatch()) msg.color = color;
    bool validTime = false;
    const qint64 timestamp = tags.value("tmi-sent-ts").toLongLong(&validTime);
    if (validTime && timestamp > 0) msg.timestamp = timestamp;
    for (const QString &badge : tags.value("badges").split(',', Qt::SkipEmptyParts)) {
        const QString type = badge.section('/', 0, 0);
        if (!type.isEmpty() && type.size() <= 64) msg.badges.insert(type, badge.section('/', 1));
    }
    msg.isOwner = msg.badges.contains("broadcaster");
    msg.isModerator = tags.value("mod") == "1" || msg.badges.contains("moderator");
    msg.isSubscriber = tags.value("subscriber") == "1" || msg.badges.contains("subscriber") ||
                       msg.badges.contains("founder");
    msg.isVerified = msg.badges.contains("partner");
    // IRC emotes are spans; preserve the metadata without injecting HTML.
    if (!tags.value("emotes").isEmpty()) msg.emotes.insert("irc_spans", tags.value("emotes").left(4096));
    return true;
}

bool TwitchHandler::remember(const QString &id)
{
    if (m_seen.contains(id)) return false;
    m_seen.insert(id);
    m_seenOrder.enqueue(id);
    while (m_seenOrder.size() > MaxSeen) m_seen.remove(m_seenOrder.dequeue());
    return true;
}

void TwitchHandler::onPingTimer()
{
    if (!m_active || !m_webSocket->isValid()) return;
    if (m_lastReceived.isValid() && m_lastReceived.elapsed() > 100000) {
        m_webSocket->abort();
        scheduleReconnect();
        return;
    }
    m_webSocket->ping(); // RFC 6455 keepalive, independent of IRC PING/PONG.
}
