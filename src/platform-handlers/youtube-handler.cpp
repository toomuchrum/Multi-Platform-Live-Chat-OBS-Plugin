#include "youtube-handler.hpp"
#include <QJsonDocument>
#include <QJsonArray>
#include <QNetworkRequest>
#include <QRegularExpression>

namespace {
constexpr qsizetype MaxResponse = 2 * 1024 * 1024;
constexpr int MaxSeen = 4096;
constexpr int ChannelDiscoveryMs = 300000; // search.list consumes substantial quota.
const QRegularExpression VideoIdRx(QStringLiteral("^[A-Za-z0-9_-]{11}$"));
const QRegularExpression ChannelIdRx(QStringLiteral("^UC[A-Za-z0-9_-]{22}$"));
const QRegularExpression CredentialRx(QStringLiteral("^[A-Za-z0-9._~-]{1,4096}$"));
QString apiReason(const QJsonObject &obj)
{
    const auto errors = obj.value("error").toObject().value("errors").toArray();
    return errors.isEmpty() ? QString() : errors.first().toObject().value("reason").toString();
}
}

YouTubeHandler::YouTubeHandler(QObject *parent)
    : PlatformHandler(parent),
      m_networkManager(new QNetworkAccessManager(this)), m_pollTimer(new QTimer(this))
{
    m_pollTimer->setSingleShot(true);
    m_pollTimer->setTimerType(Qt::PreciseTimer);
    QObject::connect(m_pollTimer, &QTimer::timeout, this, &YouTubeHandler::onPollTimer);
}

YouTubeHandler::~YouTubeHandler() { disconnect(); }
QString YouTubeHandler::platformName() const { return QStringLiteral("YouTube"); }

QString YouTubeHandler::parseVideoId(const QString &value)
{
    const QString input = value.trimmed();
    if (VideoIdRx.match(input).hasMatch()) return input;
    const QUrl url(input, QUrl::StrictMode);
    if (!url.isValid() || (url.scheme() != "https" && url.scheme() != "http")) return {};
    const QString host = url.host().toLower();
    QString candidate;
    if (host == "youtu.be") {
        candidate = url.path().section('/', 1, 1);
    } else if (host == "youtube.com" || host == "www.youtube.com" || host == "m.youtube.com") {
        if (url.path() == "/watch") candidate = QUrlQuery(url).queryItemValue("v");
        else if (url.path().startsWith("/live/") || url.path().startsWith("/embed/"))
            candidate = url.path().section('/', 2, 2);
    }
    return VideoIdRx.match(candidate).hasMatch() ? candidate : QString();
}

bool YouTubeHandler::connect(const QString &channelId, const QString &authToken)
{
    disconnect();
    m_channelId = channelId.trimmed();
    m_authToken = authToken.trimmed();
    m_oauth = m_authToken.startsWith("Bearer ", Qt::CaseInsensitive);
    if (m_oauth) m_authToken = m_authToken.mid(7).trimmed();
    if (!CredentialRx.match(m_authToken).hasMatch()) {
        m_authToken.clear();
        emit errorOccurred("YouTube requires a Data API key or Bearer OAuth token.");
        return false;
    }

    m_channelLookup = ChannelIdRx.match(m_channelId).hasMatch();
    m_directChat = m_channelId.startsWith("chat:");
    m_videoId = parseVideoId(m_channelId);
    if (m_directChat) {
        m_liveChatId = m_channelId.mid(5);
        if (!QRegularExpression(QStringLiteral("^[A-Za-z0-9_.=-]{1,512}$")).match(m_liveChatId).hasMatch())
            m_liveChatId.clear();
    }
    if ((!m_channelLookup && !m_directChat && m_videoId.isEmpty()) ||
        (m_directChat && m_liveChatId.isEmpty())) {
        m_authToken.clear();
        emit errorOccurred("YouTube expects an 11-character video ID, watch/live URL, UC channel ID, or chat:LIVE_CHAT_ID.");
        return false;
    }
    m_active = true;
    // Accepted configuration, not yet connected. Only a successful chat response proves connectivity.
    m_pollTimer->start(0);
    return true;
}

void YouTubeHandler::disconnect()
{
    m_active = false;
    m_pollTimer->stop();
    if (m_reply) {
        QNetworkReply *reply = m_reply;
        m_reply = nullptr;
        QObject::disconnect(reply, nullptr, this, nullptr);
        reply->abort();
        reply->deleteLater();
    }
    m_body.clear();
    m_tooLarge = false;
    m_seen.clear();
    m_seenOrder.clear();
    m_nextPageToken.clear();
    m_liveChatId.clear();
    m_videoId.clear();
    m_authToken.clear();
    m_lastError.clear();
    m_retryDelayMs = 5000;
    m_channelLookup = m_directChat = m_oauth = false;
    setConnected(false);
}

void YouTubeHandler::setConnected(bool connected)
{
    if (m_connected != connected) {
        m_connected = connected;
        emit connectionStatusChanged(connected);
    }
}

void YouTubeHandler::onPollTimer()
{
    if (!m_active || m_reply) return;
    QUrlQuery query;
    if (!m_liveChatId.isEmpty()) {
        query.addQueryItem("part", "snippet,authorDetails");
        query.addQueryItem("liveChatId", m_liveChatId);
        query.addQueryItem("maxResults", "200");
        if (!m_nextPageToken.isEmpty()) query.addQueryItem("pageToken", m_nextPageToken);
        request(RequestKind::Chat, "/youtube/v3/liveChat/messages", query);
    } else if (m_videoId.isEmpty() && m_channelLookup) {
        query.addQueryItem("part", "id");
        query.addQueryItem("channelId", m_channelId);
        query.addQueryItem("type", "video");
        query.addQueryItem("eventType", "live");
        query.addQueryItem("order", "date");
        query.addQueryItem("maxResults", "5");
        request(RequestKind::Search, "/youtube/v3/search", query);
    } else if (!m_videoId.isEmpty()) {
        query.addQueryItem("part", "liveStreamingDetails");
        query.addQueryItem("id", m_videoId);
        request(RequestKind::Video, "/youtube/v3/videos", query);
    }
}

void YouTubeHandler::request(RequestKind kind, const QString &endpoint, const QUrlQuery &query)
{
    QUrl url(QStringLiteral("https://youtube.googleapis.com") + endpoint);
    url.setQuery(query);
    QNetworkRequest req(url);
    req.setTransferTimeout(15000);
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    req.setAttribute(QNetworkRequest::CacheLoadControlAttribute, QNetworkRequest::AlwaysNetwork);
    req.setRawHeader("Accept", "application/json");
    if (m_oauth) req.setRawHeader("Authorization", "Bearer " + m_authToken.toUtf8());
    else req.setRawHeader("X-Goog-Api-Key", m_authToken.toUtf8());
    m_body.clear();
    m_tooLarge = false;
    QNetworkReply *reply = m_networkManager->get(req);
    m_reply = reply;
    reply->setReadBufferSize(MaxResponse + 1);
    QObject::connect(reply, &QNetworkReply::readyRead, this, [this, reply]() {
        if (reply != m_reply || m_tooLarge) return;
        if (reply->bytesAvailable() > MaxResponse - m_body.size()) {
            m_tooLarge = true;
            reply->abort();
            return;
        }
        m_body += reply->readAll();
    });
    QObject::connect(reply, &QNetworkReply::finished, this, [this, reply, kind]() { handleReply(reply, kind); });
}

void YouTubeHandler::retry(const QString &reason, int delayMs)
{
    setConnected(false);
    if (reason != m_lastError) {
        m_lastError = reason;
        emit errorOccurred(reason);
    }
    if (m_active) m_pollTimer->start(delayMs);
}

void YouTubeHandler::stopWithError(const QString &reason)
{
    disconnect();
    emit errorOccurred(reason);
}

void YouTubeHandler::handleReply(QNetworkReply *reply, RequestKind kind)
{
    if (reply != m_reply) return;
    m_reply = nullptr;
    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const auto netError = reply->error();
    if (reply->bytesAvailable() > MaxResponse - m_body.size()) m_tooLarge = true;
    if (!m_tooLarge) m_body += reply->readAll();
    const QByteArray body = m_body;
    m_body.clear();
    reply->deleteLater();
    if (!m_active) return;
    if (m_tooLarge) { stopWithError("YouTube response exceeded the size limit."); return; }

    // Never put the request, raw response or tokens in logs or error signals.
    const QJsonDocument doc = QJsonDocument::fromJson(body);
    const QJsonObject root = doc.object();
    const QString reason = apiReason(root);
    if (status == 401 || reason == "quotaExceeded" || reason == "dailyLimitExceeded" ||
        reason == "keyInvalid" || reason == "accessNotConfigured") {
        stopWithError("YouTube credentials, API setup, or quota require attention.");
        return;
    }
    if (kind == RequestKind::Chat &&
        (status == 404 || reason == "liveChatEnded" || reason == "liveChatDisabled" ||
         reason == "liveChatNotFound")) {
        if (m_directChat) { stopWithError("YouTube live chat ended or is unavailable."); return; }
        m_liveChatId.clear();
        m_nextPageToken.clear();
        m_seen.clear();
        m_seenOrder.clear();
        if (m_channelLookup) m_videoId.clear();
        retry("YouTube live chat unavailable; waiting for an active broadcast.",
              m_channelLookup ? ChannelDiscoveryMs : 60000);
        return;
    }
    if (status == 403 && reason != "rateLimitExceeded" && reason != "userRateLimitExceeded") {
        stopWithError("YouTube denied chat access. Check API key/OAuth and chat permissions.");
        return;
    }
    if (netError != QNetworkReply::NoError || status != 200 || !doc.isObject() ||
        !root.value("items").isArray()) {
        int delay = m_retryDelayMs;
        if (status == 429 || reason == "rateLimitExceeded" || reason == "userRateLimitExceeded")
            delay = qMax(delay, 60000);
        m_retryDelayMs = qMin(m_retryDelayMs * 2, 120000);
        retry("YouTube request failed or returned invalid data; retrying.", delay);
        return;
    }

    m_retryDelayMs = 5000;
    if (kind == RequestKind::Search) {
        for (const auto &item : root.value("items").toArray()) {
            const QString id = item.toObject().value("id").toObject().value("videoId").toString();
            if (VideoIdRx.match(id).hasMatch()) { m_videoId = id; break; }
        }
        if (m_videoId.isEmpty()) {
            retry("No live YouTube broadcast found; retrying in five minutes.", ChannelDiscoveryMs);
        } else m_pollTimer->start(0);
        return;
    }
    if (kind == RequestKind::Video) {
        const auto items = root.value("items").toArray();
        const QString id = items.isEmpty() ? QString() :
            items.first().toObject().value("liveStreamingDetails").toObject().value("activeLiveChatId").toString();
        if (id.isEmpty() || id.size() > 512) {
            if (m_channelLookup) m_videoId.clear();
            retry("YouTube has no active live chat yet.", m_channelLookup ? ChannelDiscoveryMs : 60000);
        } else {
            m_liveChatId = id;
            m_nextPageToken.clear();
            m_pollTimer->start(0);
        }
        return;
    }

    m_lastError.clear();
    setConnected(true);
    parseChatMessages(root);
    const QString next = root.value("nextPageToken").toString();
    if (next.size() > 4096) { stopWithError("YouTube returned an invalid page token."); return; }
    m_nextPageToken = next;
    // Never poll sooner than the server's required interval. Protect timer conversion.
    const double interval = root.value("pollingIntervalMillis").toDouble(10000.0);
    if (interval > 86400000.0) { stopWithError("YouTube requested an unusually long polling interval."); return; }
    m_pollTimer->start(qMax(1000, static_cast<int>(interval + 1.0)));
}

bool YouTubeHandler::parseMessage(const QJsonObject &item, ChatMessage &msg, QString &id)
{
    id = item.value("id").toString();
    if (id.isEmpty() || id.size() > 512) return false;
    const QJsonObject snippet = item.value("snippet").toObject();
    const QJsonObject author = item.value("authorDetails").toObject();
    const QString display = snippet.value("displayMessage").toString();
    if (!snippet.value("hasDisplayContent").toBool(true) || display.isEmpty()) return false;
    msg.platform = "YouTube";
    msg.username = author.value("displayName").toString().left(256);
    if (msg.username.isEmpty()) return false;
    msg.message = display.left(4096);
    msg.userId = author.value("channelId").toString().left(512);
    const QUrl avatar(author.value("profileImageUrl").toString());
    if (avatar.scheme() == "https") msg.avatarUrl = avatar.toString().left(2048);
    msg.isModerator = author.value("isChatModerator").toBool();
    msg.isSubscriber = author.value("isChatSponsor").toBool();
    msg.isOwner = author.value("isChatOwner").toBool();
    msg.isVerified = author.value("isVerified").toBool();
    const QDateTime date = QDateTime::fromString(snippet.value("publishedAt").toString(), Qt::ISODateWithMs);
    if (date.isValid()) msg.timestamp = date.toMSecsSinceEpoch();
    return true;
}

bool YouTubeHandler::remember(const QString &id)
{
    if (m_seen.contains(id)) return false;
    m_seen.insert(id);
    m_seenOrder.enqueue(id);
    while (m_seenOrder.size() > MaxSeen) m_seen.remove(m_seenOrder.dequeue());
    return true;
}

void YouTubeHandler::parseChatMessages(const QJsonObject &json)
{
    const auto items = json.value("items").toArray();
    for (const auto &value : items) {
        ChatMessage msg;
        QString id;
        if (parseMessage(value.toObject(), msg, id) && remember(id)) emit messageReceived(msg);
    }
}
