# Destination coverage and readiness gates

This matrix describes intended routes, not a claim of live delivery. Every connection must be verified with an actual message received during a live stream.

| Platform | Intended route | Current condition |
|---|---|---|
| YouTube | YouTube Data API videos.list + liveChatMessages.list | Native adapter, fixture and live credentials required |
| Twitch | Official authenticated IRC over TLS WebSocket | Native adapter, fixture and live credentials required |
| Rumble | Creator Live Stream API, private API URL | Native adapter, fixture and live owner API access required; never use stream key |
| Kick | Local visible chat collector; official signed webhook is a future alternative | Actual chat row selection and live test |
| Pilled.net | Visible live chat/comment popout | Collector validation required |
| Odysee | Visible live chat | Collector validation required |
| BitChute | Visible live chat | Collector validation required |
| GETTR | Visible live chat | Collector validation required |
| Nimo TV | Visible live chat/popout | Collector validation required |
| Loco | Visible stream chat | Collector validation required |
| Jaco | Visible live chat | Collector validation required |
| FC2 Live | Visible live chat | Collector validation required |
| SOOP | Visible chat dashboard/popout | Collector validation required |
| VK Video | Visible creator / live chat | Collector validation required |
| Rooter | Visible creator / live chat | Collector validation required |
| Bigo Live | Visible stream chat | Collector validation required |
| Instagram | Visible Live Producer chat | Collector validation required |
| LiveMe | Visible live chat | Experimental custom selectors only |
| Pump.fun | Visible livestream chat | Collector validation required; no trading or financial actions |
| Substack | Visible live chat | Collector validation required |
| TikTok | Direct visible TikTok live chat | Collector validation required, not through Restream |
| Dailymotion | Visible chat if provided by event | Experimental custom selectors; not via Restream |
| Restream | Dedicated supported-source chat page | Collector validation required; cannot infer actual platform from generic messages |
| Locals, Facebook, X, DLive, Retake, niconico, Gab | Visible public live chat, if available | Unverified; custom selector only until tested |
| Glimesh | Original service closed | Unavailable; do not pretend connected |

A separate browser companion is required only where there is no suitable documented direct read interface. It captures selected visible fields with explicit per-tab approval, sends text only to WS loopback, and never uses cookies, extracts credentials, sends messages to platforms, or automatically activates tabs. The native dock is the single place to consume chat. For a platform with native capture, do not simultaneously enable a collector for the same channel (duplicates may have incompatible IDs).

## References

- [YouTube Data API live chat list](https://developers.google.com/youtube/data/reference/rest/v3/liveChatMessages/list)
- [Twitch IRC interface](https://dev.twitch.tv/docs/chat/irc/)
- [Rumble official live stream API](https://rumble.support/help/how-to-use-rumble-s-live-stream-api)
- [Kick official event types](https://github.com/KickEngineering/KickDevDocs/blob/main/events/event-types.md)
- [Restream incoming chat platform matrix](https://support.restream.io/en/articles/2388185-read-incoming-chat-messages)
- [OBS plugin template](https://github.com/obsproject/obs-plugintemplate)

No native or collector integration is considered verified by a successful RTMP connection. Streaming credentials are unrelated to chat access; never enter a stream key as a chat credential.
