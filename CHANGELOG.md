# Changelog

All notable changes to this project are recorded here. The format follows
[Keep a Changelog](https://keepachangelog.com/en/1.1.0/). The project uses
semantic versioning from 1.0.0 onward; while in `0.x`, breaking changes are
allowed when they include a migration note and a changelog entry.

The first release tag will be `v0.1.0` only when the roadmap's M0 conditions
hold and the release gates in [`docs/release.md`](docs/release.md) pass. Nothing
in this file claims that a release has been published.

## [Unreleased]

### Added

- MIT `LICENSE` for the engine, copyright (c) 2026 Novrus Shehaj.
- `THIRD_PARTY.md` with the hybrid system/vendored/pinned-`FetchContent`
  dependency policy, the current inventory, and release attribution rules.
- `CONTRIBUTING.md`: build/test/format workflow, branch and commit conventions,
  review policy, dependency rules, security reporting, and release process.
- `.github/PULL_REQUEST_TEMPLATE.md` aligned with the roadmap's phase checklist.
- `docs/security-scan.md` and the redacted full-history gitleaks report under
  `.agents/evidence/p02/`.
- `CHANGELOG.md` and a `docs/release.md` versioning/tagging scheme.
- CMake install rules for `LICENSE`, `THIRD_PARTY.md`, and `CHANGELOG.md`.

### Changed

- README licensing and dependency-policy text now records the MIT grant and the
  hybrid acquisition policy instead of the previous blocked/no-grant state.
- `docs/release.md` records the resolved licensing gate, the secret-scan status,
  and the versioning/tagging rules.
- CMake package compatibility changes from `SameMajorVersion` to
  `SameMinorVersion` while the project is in `0.x`, so a `0.1` consumer is not
  silently paired with a future `0.2` package.
- `scripts/source_archive.py` includes `LICENSE`, `CHANGELOG.md`,
  `CONTRIBUTING.md`, and `THIRD_PARTY.md`.

### Fixed

- Phase 00 baseline: allocation probe new/delete family matching, clean-tree
  source-archive creation, unused `kTiny`, stale formatter/CI/sanitizer text,
  and the pre-P00 release-note commit statement.

### Removed

- Phase 00 removed the unreferenced header-self-containment helper, the unused
  validation script, the five comment-only test headers, and the duplicate
  `engine-tests-headless` CTest registration.

## Pending Phase 01

The CI/toolchain work is being developed in parallel on
`feat/production-readiness-p01-ci` (PR #2). It is not part of this changelog
until it merges; its entries will cover the GCC/Clang matrices, the dedicated
format job, `unit`/`graphics` labels, the real-GLFW lifecycle test, and the
benchmark artifact upload.
