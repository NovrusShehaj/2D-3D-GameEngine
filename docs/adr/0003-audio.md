# ADR 0003: miniaudio engine and incremental compressed music

Accepted 2026-11-16 for P11.

Use pinned miniaudio 0.11.23 plus stb_vorbis for WAV, MP3 and OGG/Vorbis.
The engine API and node graph provide the master/music/SFX hierarchy. The
engine's own device callback invokes only library code: no user callback,
allocation of engine objects, logging sink, or C++ exception crosses a native
audio callback. Library status codes are handled on the control thread.

The asset cache owns bounded compressed bytes (64 MiB maximum per source),
validates a decodable first frame and returns a typed placeholder on failure.
Each voice retains shared source ownership, owns its decoder, and streams PCM
incrementally from those bytes. There is no full-track PCM allocation or disk
I/O during mixing. This is compressed-memory streaming, not disk streaming;
tracks exceeding the asset limit require a future disk-backed data source.

Keep all wrapper maps and lifecycle operations on one control thread. Only
miniaudio's documented thread-safe node controls are shared with the mixer.
Never read or seek the voice decoder from the control thread while attached.
Sound uninitialization detaches the node before decoder/source destruction;
shutdown removes voices, groups, then the engine/device. The null device uses
the same engine/node graph with explicit frame reads for deterministic CI.

Focus policy: stop/start the master group, preserving individual pause state
and playheads. Volume and pause may take up to one cached processing block
(480 frames, 10 ms at 48 kHz) to affect downstream output. Real-device backend
latency is additional. Physical audible checks remain manual per OS.

TSan found an upstream stb_vorbis race when opening an OGG decoder while another
loops. The vendored decoder uses an equivalent immutable CRC table to remove
those shared writes. The concurrency regression creates/stops voices during
mixing; no sanitizer suppression or library de-instrumentation is used.
