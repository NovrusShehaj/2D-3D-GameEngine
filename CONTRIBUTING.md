# Contributing

Thanks for helping improve GameEngine. This repository is an experimental
foundation, so small, tested, well-described changes are more useful than broad
rewrites.

## Before you start

1. Read the current [production-readiness roadmap](.agents/production-readiness-master-roadmap.md)
   and the phase that covers your change. Keep each pull request inside one
   phase or one clearly bounded sub-change.
2. Open an issue or a draft PR before large work. The roadmap tracks known
   gaps; do not silently re-scope a phase.
3. Follow the [dependency policy](THIRD_PARTY.md) before adding a library.
4. Report security problems privately; see [Security](#security).

## Build, test, and format

Requirements: CMake 3.21+, a C++17 compiler, GLFW 3.3+, OpenGL development
files, and clang-format 18 (GLM is no longer a dependency). The static C++
runtime archive (Fedora: `libstdc++-static`) is needed only for the `package`
preset. See [development](docs/development.md) for platform and
non-standard-prefix commands.

```sh
cmake --preset debug
cmake --build --preset debug --parallel 2
ctest --preset ci-debug --no-tests=error

cmake --preset release
cmake --build --preset release --parallel 2
ctest --preset ci-release --no-tests=error

cmake --preset sanitize
cmake --build --preset sanitize --parallel 2
ctest --preset ci-sanitize --no-tests=error
```

The `ci-*` presets select the deterministic `unit` label. Testing the
display-dependent lifecycle case requires a display:

```sh
ctest --preset ci-graphics --no-tests=error
```

Use `python3 scripts/format.py --check` before opening a PR. The formatter is
pinned to clang-format 18; [development](docs/development.md#formatting) lists
apt, pip-wheel, uv, and container instructions. Do not reformat unrelated files
in a behavioural change.

## Branches, commits, and pull requests

- Branch from up-to-date `main`. Use `feat/`, `fix/`, `docs/`, or `test/`
  prefixes with a short topic, for example `feat/render2d-sprites`.
- Keep one phase per branch and one pull request per phase or approved
  sub-phase. Do not combine unrelated phases.
- Commit in coherent units. Separate formatting-only commits from behavioural
  commits. Use the imperative mood in the subject and explain the reason in the
  body.
- Do not commit generated build trees, dependency caches, credentials, or
  machine-specific paths.
- Update tests, documentation, `CHANGELOG.md`, and the roadmap status in the
  same PR.
- Fill in the [pull request template](.github/PULL_REQUEST_TEMPLATE.md),
  including the test commands and their results.

## Review and merge policy

`main` is intended to require a pull request, the successful required checks,
and a strict up-to-date branch. Do not merge with a failing, skipped, or
disabled required check. While hosted runners are unavailable the required
checks are the [local gate](docs/development.md#local-gate-while-hosted-runners-are-unavailable)
([ADR 0012](docs/adr/0012-support-matrix-ci-and-save-compatibility.md)): one
green run of the Linux jobs on the pull request's head, and two complete runs
of every applicable job for a release candidate.

This is currently a single-maintainer project (Q8). The minimum substitute for
a second approval is a documented self-review against the PR checklist with a
**24-hour cooling period** after the final push. Record the self-review in the
PR. Add a second reviewer to the branch-protection rule as soon as one exists.
Nothing in this policy permits merging a known production-blocking defect.

## Tests

- Add a regression for every fixed failure path, not only a happy-path test.
- Keep deterministic tests free of displays, controllers, and wall-clock
  dependence. Use the `unit` label for those.
- Put real-window or real-context tests behind the `graphics` label and make
  them skip cleanly (exit 77) when no display exists.
- Run Debug, Release, and sanitizer configurations with the project warning
  flags. A new warning is a defect.
- Do not suppress sanitizer findings, disable a test, or loosen a tolerance to
  make a change pass.

## Dependencies

Follow [THIRD_PARTY.md](THIRD_PARTY.md):

- System packages for platform dependencies.
- Vendored source for small libraries, with the licence and provenance.
- `FetchContent` pinned to a full commit hash for larger libraries.
- No floating versions, no unlicensed code, and no mixed acquisition methods.

A dependency change must update the inventory, notices, source archive,
changelog, and tests.

## Security

Do not open a public issue for a vulnerability or a leaked credential. Use
GitHub's private vulnerability reporting for this repository if it is enabled;
otherwise contact the maintainer through the repository profile. Do not include
secret values, tokens, private keys, or personal data in issues, logs, test
fixtures, or commits.

If a secret is committed, rotate or revoke it first. Removing it from the
current tree is not sufficient; history rewriting needs explicit owner approval.

## Licensing of contributions

The project is licensed under the [MIT License](LICENSE). By submitting a pull
request, you agree that your contribution is provided under the same MIT terms
and that you have the right to submit it. Do not copy code from a project whose
licence is incompatible with MIT.

## Releases and tags

Release and tag rules are in [docs/release.md](docs/release.md). In short:

- Tags are annotated `vMAJOR.MINOR.PATCH` and are created only from `main` after
  the roadmap gates pass.
- While in `0.x`, breaking changes are allowed with a migration note and a
  changelog entry.
- Never move or delete a published tag. Pre-releases use `-rc.N`.
- The changelog is the source of the release notes.

## Questions

If a requirement is ambiguous, say so in the issue or PR instead of inventing a
silent convention. The roadmap's open questions are the right place to record
project-level decisions.
