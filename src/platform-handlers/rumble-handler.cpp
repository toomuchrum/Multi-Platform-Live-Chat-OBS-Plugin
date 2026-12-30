#include "rumble-handler.hpp"
#include <QJsonDocument>
#include <QJsonArray>
#include <QNetworkRequest>
#include <QUrlQuery>
#include <QRegularExpression>
#include <QCryptographicHash>
#include <algorithm>

namespace {
constexpr qsizetype MaxResponse = 2 * 1024 * 1024;
constexpr int MaxSeen = 4096;
constexpr int PollMs = 5000;
constexpr int WaitingMs = 15000;

QString identifier(const QJsonValue &value)
{
    if (value.isString()) return value.toString().left(128);
    if (value.isDouble()) {
        const qint64 integer = value.toInteger(-1);
        if (integer >= 0) return QString::number(integer);
    }
    return {};
}

bool parseRow(const QJsonObject &row, const QString &streamId, bool rant,
              RumbleHandler::SnapshotMessage &result)
{
    ChatMessage &msg = result.message;
    msg.platform = "Rumble";
    msg.username = row.value("username").toString().left(256);
    msg.message = row.value("text").toString().left(4096);
    if (msg.username.isEmpty() || msg.message.isEmpty()) return false;
    const QDateTime timestamp = QDateTime::fromString(row.value("created_on").toString(), Qt::ISODateWithMs);
    if (!timestamp.isValid()) return false; // No stable cursor/dedup key without server time.
    msg.timestamp = timestamp.toMSecsSinceEpoch();
    for (const auto &value : row.value("badges").toArray()) {
        const QString badge = value.toString().left(64);
        if (!badge.isEmpty() && msg.badges.size() < 32) msg.badges.insert(badge, true);
    }
    msg.isModerator = msg.badges.contains("admin") || msg.badges.contains("moderator");
    msg.isSubscriber = msg.badges.contains("subscriber") || msg.badges.contains("sub");
    msg.isOwner = msg.badges.contains("owner") || msg.badges.contains("broadcaster");
    msg.isVerified = msg.badges.contains("verified");
    if (rant) {
        msg.badges.insert("rumble_rant", true);
        const qint64 cents = row.value("amount_cents").toInteger(-1);
        if (cents >= 0) msg.badges.insert("rumble_rant_cents", static_cast<double>(cents));
    }

    // Official snapshots do not promise a per-message ID. Use a stable fingerprint,
    // counting identical occurrences per response so same-second repeated posts survive.
    const QString id = identifier(row.value("id"));
    QJsonArray signature;
    signature.append(streamId);
    signature.append(rant ? "rant" : "chat");
    if (!id.isEmpty()) {
        signature.append(id);
    } else {
        signature.append(QString::number(msg.timestamp));
        signature.append(row.value("username").toString());
        signature.append(row.value("text").toString());
        if (rant) signature.append(row.value("amount_cents"));
    }
    const QByteArray hash = QCryptographicHash::hash(QJsonDocument(signature).toJson(QJsonDocument::Compact),
                                                      QCryptographicHash::Sha256);
    result.fingerprint = QString::fromLatin1(hash.toHex());
    return true;
}

void appendRows(const QJsonObject &chat, const QString &arrayField, const QString &latestField,
                const QString &id, bool rant, QList<RumbleHandler::SnapshotMessage> &messages)
{
    const auto rows = chat.value(arrayField).toArray();
    if (!rows.isEmpty()) {
        for (const auto &value : rows) {
            RumbleHandler::SnapshotMessage parsed;
            if (parseRow(value.toObject(), id, rant, parsed)) messages.append(parsed);
        }
    } else {
        RumbleHandler::SnapshotMessage parsed;
        if (parseRow(chat.value(latestField).toObject(), id, rant, parsed)) messages.append(parsed);
    }
}
}

RumbleHandler::RumbleHandler(QObject *parent)
    : PlatformHandler(parent), m_pollTimer(new QTimer(this)),
      m_networkManager(new QNetworkAccessManager(this))
{
    m_pollTimer->setSingleShot(true);
    m_pollTimer->setTimerType(Qt::PreciseTimer);
    QObject::connect(m_pollTimer, &QTimer::timeout, this, &RumbleHandler::onPollTimer);
}

RumbleHandler::~RumbleHandler() { disconnect(); }
QString RumbleHandler::platformName() const { return QStringLiteral("Rumble"); }

bool RumbleHandler::validApiUrl(const QUrl &url)
{
    // The owner-facing API URL contains credentials. Reject unexpected hosts, ports,
    // userinfo, fragments, and redirects to avoid leaking them to another origin.
    return url.isValid() && url.scheme() == "https" && url.host().toLower() == "rumble.com" &&
           url.port(443) == 443 && url.userInfo().isEmpty() && !url.hasFragment() &&
           url.path() == "/-livestream-api/get-data" && !url.query().isEmpty() &&
           url.toString().size() <= 8192;
}

bool RumbleHandler::connect(const QString &channelId, const QString &authToken)
{
    disconnect();
    QString source = channelId.trimmed();
    if (source.compare("auto", Qt::CaseInsensitive) == 0) source.clear();
    if (!source.isEmpty() && !QRegularExpression(QStringLiteral("^[0-9]{1,24}$")).match(source).hasMatch()) {
        emit errorOccurred("Rumble expects auto or the numeric livestream video ID.");
        return false;
    }
    const QUrl api(authToken.trimmed(), QUrl::StrictMode);
    if (!validApiUrl(api)) {
        emit errorOccurred("Rumble requires the private Creator Live Stream API URL from its account settings; not the RTMP URL/key.");
        return false;
    }
    m_channelId = source;
    m_apiUrl = api;
    // Avoid retaining a second credential copy in PlatformHandler::m_authToken.
    m_active = true;
    m_pollTimer->start(0);
    return true;
}

void RumbleHandler::disconnect()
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
    m_apiUrl = QUrl();
    m_authToken.clear();
    m_body.clear();
    m_tooLarge = false;
    m_lastError.clear();
    m_retryMs = 5000;
    m_seenCounts.clear();
    m_seenOrder.clear();
    setConnected(false);
}

void RumbleHandler::setConnected(bool connected)
{
    if (m_connected != connected) {
        m_connected = connected;
        emit connectionStatusChanged(connected);
    }
}

void RumbleHandler::retry(const QString &reason, int delayMs)
{
    setConnected(false);
    if (m_lastError != reason) { m_lastError = reason; emit errorOccurred(reason); }
    if (m_active) m_pollTimer->start(delayMs);
}

void RumbleHandler::stopWithError(const QString &reason)
{
    disconnect();
    emit errorOccurred(reason);
}

void RumbleHandler::onPollTimer()
{
    if (!m_active || m_reply) return;
    QNetworkRequest req(m_apiUrl);
    req.setTransferTimeout(15000);
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    req.setAttribute(QNetworkRequest::CacheLoadControlAttribute, QNetworkRequest::AlwaysNetwork);
    req.setAttribute(QNetworkRequest::CacheSaveControlAttribute, false);
    req.setRawHeader("Accept", "application/json");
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
    QObject::connect(reply, &QNetworkReply::finished, this, [this, reply]() { handleReply(reply); });
}

void RumbleHandler::handleReply(QNetworkReply *reply)
{
    if (reply != m_reply) return;
    m_reply = nullptr;
    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const auto error = reply->error();
    bool retryAfterOk = false;
    const qint64 retryAfter = reply->rawHeader("Retry-After").toLongLong(&retryAfterOk);
    if (reply->bytesAvailable() > MaxResponse - m_body.size()) m_tooLarge = true;
    if (!m_tooLarge) m_body += reply->readAll();
    const QByteArray body = m_body;
    m_body.clear();
    reply->deleteLater();
    if (!m_active) return;
    if (m_tooLarge) { stopWithError("Rumble API response exceeded the size limit."); return; }

    // API responses contain the creator's stream_key. Never log the body or URL.
    if (status == 401 || status == 403 || status == 404 || (status >= 300 && status < 400)) {
        stopWithError("Rumble rejected or redirected the API request. Check the private creator API URL.");
        return;
    }
    if (error != QNetworkReply::NoError || status != 200) {
        int delay = status == 429 ? qMax(m_retryMs, 60000) : m_retryMs;
        if (retryAfterOk && retryAfter > 86400) { stopWithError("Rumble requested an unusually long retry delay."); return; }
        if (retryAfterOk && retryAfter > 0) delay = qMax(delay, static_cast<int>(retryAfter * 1000));
        m_retryMs = qMin(m_retryMs * 2, 120000);
        retry("Rumble transport or API request failed; retrying.", delay);
        return;
    }

    const QJsonDocument doc = QJsonDocument::fromJson(body);
    QList<SnapshotMessage> messages;
    bool hasLiveChat = false;
    if (!doc.isObject() || !parseSnapshot(doc.object(), m_channelId, messages, hasLiveChat)) {
        const int delay = m_retryMs;
        m_retryMs = qMin(m_retryMs * 2, 120000);
        retry("Rumble returned an invalid API snapshot; retrying.", delay);
        return;
    }
    m_retryMs = 5000;
    if (!hasLiveChat) {
        retry("Rumble API responded; waiting for the requested live chat.", WaitingMs);
        return;
    }
    m_lastError.clear();
    setConnected(true);
    deliver(messages);
    if (m_active) m_pollTimer->start(PollMs);
}

bool RumbleHandler::parseSnapshot(const QJsonObject &root, const QString &streamId,
                                  QList<SnapshotMessage> &messages, bool &hasLiveChat)
{
    messages.clear();
    hasLiveChat = false;
    if (!root.value("livestreams").isArray()) return false;
    for (const auto &value : root.value("livestreams").toArray()) {
        const QJsonObject stream = value.toObject();
        const QString id = identifier(stream.value("id"));
        if (!stream.value("is_live").toBool() || id.isEmpty() ||
            (!streamId.isEmpty() && streamId.compare("auto", Qt::CaseInsensitive) != 0 && id != streamId)) continue;
        if (!stream.value("chat").isObject()) continue;
        const auto chat = stream.value("chat").toObject();
        if (!chat.contains("recent_messages") && !chat.contains("latest_message") &&
            !chat.contains("recent_rants") && !chat.contains("latest_rant")) continue;
        hasLiveChat = true;
        appendRows(chat, "recent_messages", "latest_message", id, false, messages);
        appendRows(chat, "recent_rants", "latest_rant", id, true, messages);
    }
    std::stable_sort(messages.begin(), messages.end(), [](const SnapshotMessage &a, const SnapshotMessage &b) {
        return a.message.timestamp < b.message.timestamp;
    });
    return true;
}

void RumbleHandler::deliver(const QList<SnapshotMessage> &messages)
{
    QHash<QString, int> currentCounts;
    for (const auto &entry : messages) {
        const int count = ++currentCounts[entry.fingerprint];
        const int previous = m_seenCounts.value(entry.fingerprint, 0);
        if (count <= previous) continue;
        if (!m_seenCounts.contains(entry.fingerprint)) m_seenOrder.enqueue(entry.fingerprint);
        m_seenCounts.insert(entry.fingerprint, count);
        while (m_seenOrder.size() > MaxSeen) m_seenCounts.remove(m_seenOrder.dequeue());
        emit messageReceived(entry.message);
    }
}
