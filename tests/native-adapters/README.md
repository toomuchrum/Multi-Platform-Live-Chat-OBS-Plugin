# Native adapter fixtures (offline)

These tests exercise the real production parsers and invalid configuration paths without connecting to a live channel or reading credentials. They do not load into OBS. Build with the Qt 6 Core, Network, and WebSockets development packages, CMake and a matching compiler:

    cmake -S tests/native-adapters -B build/native-adapters -DCMAKE_PREFIX_PATH=<matching-Qt-prefix>
    cmake --build build/native-adapters --config Release
    ctest --test-dir build/native-adapters -C Release --output-on-failure

Sources: YouTube Data API liveChatMessages.list, Twitch IRC concepts, Rumble Live Stream API help. Credentials, cookies and live streams are intentionally not exercised by the fixtures.

Live validation (later, separately authorized): connect each read-only adapter to the user's authorized currently-live room, observe at least one genuine message, and check disconnect/reconnect and absence of duplicate replay. The Rumble API offers only a 50-result recent snapshot window; very high traffic and truly indistinguishable repeated rows can be lost. YouTube channel ID discovery is quota-expensive and retries at five-minute intervals; direct current video ID avoids search quota. Twitch requires the receiving login's own token, not the broadcaster's encoder credentials. No sending or moderation is implemented.
