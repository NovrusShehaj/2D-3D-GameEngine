# Product asset manifest v1 (ENG-P2-004)

Use an explicit absolute product root and absolute manifest path; neither is
resolved against the process working directory. The manifest is a UTF-8 JSON
object with exactly these fields:

```json
{"schema":"gameengine.asset_manifest.v1","assets":[
  {"id":"example","path":"text/example.txt",
   "sha256":"ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad",
   "required":true,"dependencies":[]}
]}
```

The example digest describes the three bytes `abc`. Paths are portable ASCII,
relative, slash-delimited; IDs and paths must be unique ignoring ASCII case.
SHA-256 is lowercase hex. Dependencies are exact IDs, acyclic, and sorted
before traversal. Required files must exist and match the digest; optional
missing files are allowed, but cannot be loaded by ID. Symlinks are rejected.
The limits are 4 MiB of manifest input, 4096 entries, 128 dependency depth,
and 64 MiB per asset.

`Manifest::Load` validates before replacing the caller's existing inventory.
`ReadVerified` returns only the bytes whose digest was checked; use it in
cooking workflows. `DependencyOrder` provides deterministic dependency-first IDs.

`AssetManager::ConfigureManifest(manifestPath, productRoot, true, {}, error)`
explicitly sets the shipping root; the shipping flag rejects a nonempty
development override. `LoadById<T>(id,error)` verifies the entry and its
dependencies before calling existing typed loaders. Replacement invalidates
changed paths and transitive dependents while retaining unrelated cached
handles. Legacy path loading still exists for existing games; it is not a
shipping integrity boundary. Async pending publications from a superseded
manifest are rejected.

The product root is assumed stable while reading or loading; path-based
typed loaders reopen files and this is not a security sandbox for concurrent
untrusted mutation. SHA-256 checks content consistency, not authenticity.
Manifest creation/signing, archive integration and full shipping game
qualification are separate tasks.
