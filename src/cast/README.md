# src/cast: Chromecast

Casting plays the video on a Chromecast (or a TV with Chromecast built in) instead of this computer. To the Session it is one more playback target (`CastTarget`, see docs/TARGET_CONTRACT.md): `PlaybackSession::setTarget` moves what plays there at the same position, and back.

- `CastDiscovery`: mDNS questions for `_googlecast._tcp.local`, asked from an ephemeral port so the answers come back to it alone (a computer that already runs an mDNS responder on 5353 still finds devices). Only while the Cast card is open, for 30 seconds.
- `CastProtocol`, `CastChannel`: Cast v2 on TLS port 8009: 4-byte length and a protobuf `CastMessage`, the connection, heartbeat, receiver and media namespaces. It starts the Default Media Receiver (`CC1AD845`), and gives up after 20 seconds without an answer.
- `CastServer`: what the TV reads from when the video is not a plain web link: torrents, local files, archive and Usenet streams, and web links that need a login or headers (which stay on this computer). It listens only while casting, on the address that reaches the TV, answers only the TV's address, puts a random 128-bit token in every path, and serves ranges. Each request has its own thread and reader (`ByteReader::clone`).
- `WebVtt`: subtitles as WebVTT, the only text format the receiver reads (SRT and ASS converted).
- `CastTarget`: LOAD with the start position, MEDIA_STATUS to the session's state, position, duration and tracks; pause, seek, speed, the TV's own volume (never above full), subtitles on and off.

The window side is `src/app/Casting` (the `cast` object in QML: devices, castTo, stopCasting), `src/ui/CastDevices.qml` and `CastOverlay.qml`.

Tests: `tests/tst_cast.cpp` (framing, mDNS answers, the media server's rules, a whole cast against a fake device on this computer).
