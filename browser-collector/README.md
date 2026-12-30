# TCW local browser chat collector (development prototype)

Independent Chromium Manifest V3 extension for the native TCW OBS plugin. It reads only user-selected chat rows in a selected public livestream chat tab and sends text to the fixed loopback URL `ws://127.0.0.1:8765`. It does not use Social Stream Ninja source, browser cookies, passwords, remote APIs, or stream keys. It cannot publish a chat message or change a stream. Runtime installation and live site verification are not implied.

## Setup (only when the streamer approves an isolated test)

1. First start the compatible local native chat plugin/test server on port 8765 and copy its pairing token from the plugin's setup screen. It must listen on loopback only. Do not share the token or use a platform password/stream key.
2. In a separate test browser profile, enable developer mode at `chrome://extensions` and use **Load unpacked** with the browser-collector folder. This requires explicit approval; no installation has been performed.
3. Open the actual public live chat page, or the provider's chat popout. Mute any watch-player audio (not entire browser). Keep the tab open. Click the extension icon on that tab. Only that tab is authorized; navigation stops capture.
4. Use the page Inspector to identify one chat list, its message rows, and distinct author and message elements within each row. Enter narrow CSS selectors. For example, inspector may show a parent list `#chat`, repeated items `.message-row`, and children `.author` and `.body`. Those are examples, not a claim of universal selectors. A native row ID is optional.
5. **Preview matching rows** and inspect the sample author/message pairs. Do not start if private messages, settings, credentials, comments on unrelated pages or system activity are present. Preview requires at least one visible real chat row. Confirm every pair looks correct. Enter the plugin token and click **Start this tab**. Prior rows are seeded for deduplication but not transmitted. The extension displays local plugin authentication and accepted/rejected acknowledgment counts; a received native plugin message is the real proof, not this status alone.
6. Repeat manually per other destination. No auto navigation, auto logins or automatic collection from all tabs. **Stop this tab** or **Stop all tabs** when done. Token is held only in current extension session memory; it is erased when last capture stops. No network transmission except loopback. No external relay.
7. Generic browser collection depends on the page's DOM and a logged-in session where required. Changes in page structure, consent walls, unavailable chat, iframe-only content, login prompts, or missing preview rows require a manual review. Capturing inside cross-origin iframes is intentionally not included. No false green status.

## Protocol

Connect to ws://127.0.0.1:8765. Send JSON authenticate transaction with local pairing token, wait for authenticated response, send only type=ingest records with platform, id, username, message and epoch-ms timestamp. If the socket fails, a capped in-memory queue is retried when appropriate; acknowledged records are not replayed. Unacknowledged disconnects may lose a record, so verify on real live message. If the token changes, stop all tabs and re-pair. User-facing chat text must be rendered as text (not HTML). No chat data is persisted by the extension. The token is 64 hex characters and changes when the OBS plugin restarts. IDs are room-scoped; native IDs preferred, with short-lived duplicate suppression for sites lacking IDs.

## Current coverage - not live verified

The current SSN public manifest and source files show browser collection feasibility; this extension is independently written with manually reviewed selectors and no copied upstream source. It has only synthetic DOM tests until real user-approved chat testing. No host has been logged into, no pages navigated, no plugin installed. A matching route means a candidate for manual visible-DOM capture, not a completed native integration. Some pages have variants or popouts; if the selected route is rejected, do not broaden to the whole site without validating it is public chat. Known browser provider types are normalized to native-plugin canonical IDs; SOOP becomes soop; VK variants become vk. Restream is a separate provider and TikTok/Dailymotion are not automatically read via Restream.

| Platform | Evidence / suggested live-chat page | Local collector default |
|---|---|---|
| Nimo | www.nimo.tv or dashboard.nimo.tv /popout/chat/... | Source-evidenced selector proposal; preview required |
| Loco | loco.com/chat/streamers/... or live stream | Partial hints; body must be selected and verified |
| Jaco | jaco.live/golive or live room | Source-evidenced initial selectors; preview required |
| FC2 | live.fc2.com/<broadcast ID>/ | Source-evidenced initial selectors; preview required |
| SOOP | www.sooplive.com/chat/...; play.sooplive.com; dashboard popup | Source-evidenced initial selectors; preview required; only public chat, no whispers |
| VK | live.vkvideo.ru/<channel>/only-chat; legacy vk.com live | Legacy-selector proposal only; current VK Video requires manual selection |
| Rooter | rooter.gg watch/stream/live room | Guided manual selectors. Source parsing confirms feasibility; no separate author/body assumption |
| Bigo | www.bigo.tv watch channel | Source-evidenced selector proposal; preview required |
| Pump.fun | pump.fun/coin/<room> or /livechat/... | Guided manual selectors; disable when chat not live |
| Substack | live-stream page on substack.com; event URL | Guided manual selectors |
| TikTok | www.tiktok.com/@channel/live or Live Center | Guided manual selectors; no unrestricted native developer API confirmed |
| Pilled | pilled.net/comment/... or foxhole live | Source-evidenced initial selectors; preview required |
| Restream | chat.restream.io/chat | Guided manual selectors; official Restream OAuth read API for supported destinations only |
| LiveMe | actual supported public watch/room route | Experimental manual only; no SSN source or official public chat API verified |
| Dailymotion | dailymotion.com/video/... | Experimental manual only. Video comments may not be live chat. No Restream chat support verified |
| Glimesh | Official glimesh.tv now shows a closure memorial; no active web chat verified | Unavailable; excluded from capture routes |
| YouTube, Twitch, Kick, Rumble, GETTR, Odysee, BitChute, Instagram, Facebook, DLive, Retake, X, Locals, Gab, niconico | Explicit allowed candidate watch/chat routes; use native API where available | Manual selectors, not site-specific automated adapter claims |

**Sources:** [SSN manifest](https://github.com/steveseguin/social_stream/blob/main/manifest.json), [SSN source directory](https://github.com/steveseguin/social_stream/tree/main/sources), [SOOP developer portal](https://developers.sooplive.co.kr/), [SOOP API/Chat SDK update](https://sotong.sooplive.com/?b_no=9999&board_type=servicenotice&work=view), [Restream chat's supported platforms](https://support.restream.io/en/articles/2388185-read-incoming-chat-messages), [Restream stream destinations](https://support.restream.io/en/articles/872029-supported-social-platforms), [Restream official read-only Chat WebSocket](https://developers.restream.io/chat/getting-started), [Dailymotion comments](https://faq.dailymotion.com/hc/en-us/articles/5987687913106-Create-and-manage-your-comments). SSN's upstream GPLv3 licensed implementation is not copied or bundled. Independent compatibility hints are based on public page-element identifiers.

## Test

Run `node tests/core.test.js` from this directory. The pure Node tests use synthetic DOM objects (no live browser/accounts) to test row extraction, plain text, visibility, duplicate suppression, native IDs, startup real-history suppression, and host/selector validation. `node --check core.js`, `node --check collector.js`, `node --check background.js`, `node --check popup.js` check JavaScript syntax. A real Chromium installation, loopback protocol test, per-platform public DOM verification and actual incoming chat must still be approved and run.