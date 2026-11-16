# Audio fixtures

Engine-authored generated 440 Hz sine wave, 0.1 seconds, stereo, 48 kHz.
No third-party recordings. Generated with FFmpeg:

```
ffmpeg -f lavfi -i 'sine=frequency=440:duration=0.1:sample_rate=48000' -ac 2 tone.wav
ffmpeg -i tone.wav tone.ogg
ffmpeg -i tone.wav tone.mp3
```

AudioTests creates a deterministic malformed corpus in the temporary directory:
empty and pseudo-random files of lengths 0–63, plus truncated headers of all
three formats. Decoder sources are instrumented by sanitizer builds.
