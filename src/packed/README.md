# src/packed: files inside archives, and Usenet posts

Add-ons can hand out a video that sits inside an archive (`rarUrls`, `zipUrls`, `tarUrls`, with `fileIdx` or `fileMustInclude`) or in a Usenet post (`nzbUrl` and `servers`). This layer plays those without unpacking anything to disk first: mpv reads `cjpack://<id>/` (an mpv stream protocol, like `torrent://`), and every read becomes a read of the right bytes of the right volume or article.

- `PackPlan` (in `src/common`): what an add-on's stream asks for, as the source's origin (`cjpack:{json}`) and URL. StremioProtocol builds it.
- `Archives`: indexes RAR 4 and RAR 5 (stored only, the way video releases are packed; compressed or password archives are refused with a reason), ZIP (stored, and deflated without seeking, as Stremio's own server), ZIP64 and TAR (ustar, GNU long names, pax). Multi-volume sets are put in order (`.part01.rar`, `.rar/.r00`, `.z01/.zip`, `.001`) and indexed in parallel. `ArchiveFileReader` maps a file's spans onto volumes and keeps the next volume open ahead.
- `Usenet`: NZB parsing, yEnc decoding with its CRC check, NNTP (plain or TLS, `AUTHINFO`, `BODY`), and `UsenetPool`: one worker per connection a server allows, urgent reads ahead of prefetch, an article missing on one server tried on the next, a memory cache (96 MB, 32 MB on the light version). A post holding a RAR or ZIP set is opened through `Archives`; a video posted as is plays directly; par2 and the like are skipped.
- `PackedTransport`: the `cjpack://` protocol, the cookie table, cancelling (a new video cancels the old plan's reads at once), and `openReader()` for the Cast media server.

Nothing of the video is written to disk. A Usenet login is part of the stream's origin, kept in watch history like a web stream's headers and left out of logs and shareable exports (see docs/PRIVACY.md). 7z and tar.gz are refused: they cannot be read at a point without decompressing everything before it.

Tests: `tests/tst_packed.cpp` (archives written by `tests/ArchiveWriters.h`, checked with 7-Zip; a fake NNTP server; a real play with a seek in mpv).
