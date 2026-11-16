# ADR 0001: In-house sparse-set entity/component store

Date: 2026-11-16

## Status

Accepted for P09.

## Context

P09 needs a data model for Gate A: platformer-scale scenes with a few hundred
to a few thousand entities, core 2D components, deterministic serialization,
stable handles across destruction, and ordered fixed/update systems. The
roadmap compares a small in-house sparse-set store with EnTT and requires the
decision to cite Gate A needs, not advanced sandbox scale.

## Decision

Use a small in-house sparse-set component store:

- 1-based `Entity { index, generation }` handles.
- A dense component array plus a sparse entity-index map per component type.
- Swap-remove on destruction; generation increments and the index is recycled.
- `View<T>()` returns a copy of entity handles so callers may destroy while
  iterating that copy.
- Ordered `SystemPhase::FixedUpdate` and `SystemPhase::Update` system lists.
- A typed `EventBus` for gameplay events.
- Versioned, canonical JSON scenes with explicit component fields.

## Consequences

- No new dependency, no archetype/chunk machinery, and no hidden allocation
  model beyond standard vectors.
- Lookup and removal are O(1); iteration over a component type is dense.
- A few thousand entities fit comfortably; Gate C-scale archetype performance
  is not addressed.
- Adding a component type requires a small explicit pool addition to `Scene`.
- Prefab inheritance, 3D components, networking replication, and an editor are
  excluded as specified by P09.

## Alternatives considered

- **EnTT:** mature and faster at large scale, but adds a broad dependency and
  an archetype model that Gate A does not need. Revisit if Gate C scale or
  advanced tooling makes the dependency worthwhile.
- **Plain object lists:** simple, but handle staleness, component iteration,
  and serialization would be repeatedly reinvented per game.
- **Scene graph inheritance:** rejected because it couples rendering and
  gameplay and makes destruction/lifetime harder to reason about.
