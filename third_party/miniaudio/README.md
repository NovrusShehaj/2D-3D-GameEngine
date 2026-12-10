# miniaudio and Vorbis

- miniaudio 0.11.23, commit `f40cf03f80cdb7e741d43e53b7e706e8c1394bcf`,
  https://github.com/mackron/miniaudio. Unmodified `miniaudio.h` and `LICENSE`.
  Selected licence: MIT (upstream also offers public domain).
- stb_vorbis from `nothings/stb` commit
  `f0569113c93ad095470c54bf34a17b36646bbbb5`,
  https://github.com/nothings/stb. `stb_vorbis.c`, MIT/public domain;
  its full MIT notice is embedded at the end of the file.

SHA-256:

```
7e4f3f13c8fe66df2080ac3dd12a89193e3c2463cb7f067c798abd7331cd8ee6 miniaudio.h
dc67ccda169b3818a0c3cacea726d843711a782d7d2d74463153d957951f26dd stb_vorbis.c
```

Local patch: stb_vorbis's runtime global CRC table initialization is replaced by
an immutable precomputed table with identical polynomial values. Opening an OGG
decoder otherwise races with another decoder's loop/seek CRC reads. This was
found by the concurrent voice creation test under TSan; no suppression is used.

The private implementation includes Vorbis declarations before miniaudio and
Vorbis implementation afterward, as upstream requires. Both decoders and the
mixer are instrumented in ASan/UBSan and TSan builds. No public engine header
includes either library. Upgrade source and checksums together and rerun the
malformed corpus and concurrency tests. Review: permissive redistribution,
notices retained, no network or user callback implementation introduced.
