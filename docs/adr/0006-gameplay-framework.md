# ADR 0006: 2D gameplay framework (P12)

- Status: accepted (P12/P13, 2026-11-16)
- Numbering: 0004/0005 were taken by the P14–P17 branches, which were written
  later in time but on top of this phase's work-in-progress commit.

## Context

Gate A needs a polished 2D platformer built only from engine features. Before
P12 a game had raw device state, a fixed-step loop, physics, and audio, but no
reusable input actions, menus, saves, animation, or camera behaviour. Each item
had to be used by the P13 slice or cut.

## Decisions

1. **Input actions are evaluated once per rendered frame and latched into fixed
   ticks.** `Application` gained `ProcessInput(dt)`, called after input/window
   events and before the frame's fixed steps. `ActionMap::Update` produces an
   `ActionFrame` (down/pressed/released bits plus values quantized to 1/127);
   `ActionLatch` gives each edge to exactly one tick. Alternatives: reading
   input inside `FixedUpdate` (duplicates or loses edges when a frame runs 0 or
   2 ticks) or in `Update` (adds a frame of latency).
2. **Quantized action frames are the unit of determinism.** Because values are
   quantized and the simulation reads only consumed frames, `ActionRecording`
   reproduces a run bit-for-bit at any render rate. This replaced an initial
   idea of recording raw device events, which depend on frame timing.
3. **Bindings are data, actions are code.** Games declare actions; binding
   files (`GameEngine.InputBindings` v1) only map existing actions to inputs.
   Unknown actions in a file are skipped with a warning; any invalid entry
   rejects the whole file (transactional).
4. **Saves are small typed key/value documents with integrity checks.**
   `GameEngine.Save` v1 stores fields in key order with an FNV-1a checksum;
   64-bit ints are strings so they round-trip exactly. Writes go through a temp
   file, fsync, backup copy, and atomic rename; reads ignore stale temps and
   fall back to the backup. Newer versions are refused, never downgraded. Game
   schemas are versioned by the game (a `schema` field), not the engine.
   Alternative rejected: serializing whole scenes as saves (too large, couples
   save compatibility to every component change).
5. **State stack with deferred operations.** States may pop or replace
   themselves from inside their own update; operations apply after dispatch.
   Overlays (pause, results) draw over the state below and block its updates.
6. **Minimal retained UI.** A flat list of panels/labels/buttons/progress bars in
   virtual coordinates with spatial focus navigation is enough for a HUD and
   menus with gamepad support. No layout engine, styling language, or text
   input widgets until a game needs them.
7. **Sprite animation via a small parameter state machine.** Float/bool
   parameters, one-shot triggers, any-state transitions, and "wait for clip
   end" cover platformer characters. Skeletal animation is separate (P17).
8. **Particles are deterministic and fixed-capacity** so effects never allocate
   during play and tests can compare runs.

## Consequences

- Integration exposed engine defects that were fixed in this phase: trigger
  events for zero-area edge touches and rays missing on tile seams (Physics2D),
  linear-only texture loading and atlas bleeding (Assets/Render2D), no
  controller bounce (`CharacterController::Launch`), and no re-press edge for a
  key released and pressed within one frame (ActionMap).
- `ActionFrame` supports at most 32 actions; raise `kMaxActions` if a game
  needs more.
- The UI has no text entry, scrolling, or clipping; the save format has no
  arrays or nested objects (use multiple keys).
