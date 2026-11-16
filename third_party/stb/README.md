# stb_image

Pinned from `nothings/stb` commit `9600522de53973336fa033a289858a4354cbb04c`.

Only the PNG/JPEG decoder is compiled. The engine wrapper defines
`STBI_NO_STDIO`, `STBI_ONLY_PNG`, and `STBI_ONLY_JPEG` and decodes from memory,
so image files are not exposed to stb's stdio paths.

The upstream library is public domain or MIT-licensed (choose either); the
upstream MIT text is in [`LICENSE`](LICENSE). The header retains its own
notice. Do not edit `stb_image.h`; update the pinned commit and record it here.
