# cgltf

Upstream: https://github.com/jkuhlmann/cgltf
Pin: `85cd62382dfea638278962690cf515023f33ed00` (header version 1.15).
Licence: MIT, retained in `LICENSE`. Source is unmodified.

The private C implementation is instrumented in ASan/UBSan builds. The engine
adapter restricts external reads to AssetManager's canonical root, uses a
bounded allocator, checks accessor sizes/alignment before cgltf validation and
unpacking, caps hierarchy depth and output budgets, and rejects unsupported
required extensions and animated mesh features rather than misrendering them.
Model fixtures and malformed corpus are exercised by Render3DImportTests.

SHA-256 is recorded in `SHA256SUMS`. Updates must retain source/licence pins,
rerun the mutation corpus and independent/reference image tests, and update
THIRD_PARTY.md. No additional runtime dependency or public third-party header.
