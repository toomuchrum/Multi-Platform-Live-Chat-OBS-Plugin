# Multi-Platform Live Chat OBS Plugin - OBS 33 development branch

A dedicated native QWidget dock inside OBS Studio. The project collects and displays chat; it does not change stream keys, ingest endpoints, OBS scenes, or audio settings. No dependency on Social Stream Ninja.

## Development status

Target: **OBS Studio 33.0.3, Windows x64, Qt 6.11.1**. This is an experimental build branch until native load testing and live platform checks pass.

- Native API adapters being validated: **YouTube, Twitch, Rumble**.
- Other supported source labels can use the optional **local-only browser collector**. Each chat tab requires explicit activation and verification of its visible message fields. A platform label is not proof of a live integration.
- No chat posting, relay to external servers, passwords, or stream keys are collected by the browser collector. Local pairing tokens change with OBS restart and must remain private.
- The native dock distinguishes active direct APIs, recently observed collector traffic, and configured connections. It never calls a configured or unsupported source connected.
- Optional transparent text overlay connects to the same authenticated localhost listener; no remote avatar fetches or HTML from chat input.

See [destination capability matrix](docs/DESTINATIONS.md), [build instructions](docs/BUILDING.md) and [browser collector](browser-collector/README.md). A successful fixture test verifies parsing/transport, not actual platform availability. Test each live account before relying on it.

## Safe installation

Build and package using the exact OBS and Qt target in the build instructions. Never overwrite OBS's existing Qt DLLs. Test in an isolated portable OBS profile with no broadcast before installing in your actual setup.

MIT project. Platform API documentation and browser compatibility references are linked in the destination matrix. No Social Stream Ninja source is vendored.
