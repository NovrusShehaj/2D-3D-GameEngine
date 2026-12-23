# ADR 0011: Advanced rendering, environmental audio and the graphics API baseline

Accepted for P24, 2026-11-17, on the owner-requested combined P23–P25 branch
(overriding the proposed `p24a`–`p24d` branches). Gates A and B remain open.

## Graphics API re-evaluation (§5.5)

Question: do OpenGL 3.3's limits (no compute shaders, storage buffers,
multi-draw-indirect or cube-map arrays) justify raising the baseline or adding
a backend now?

Decision: **stay on OpenGL 3.3 core for P24**, with these substitutions:

| Feature | Typical modern approach | P24 on GL 3.3 |
| --- | --- | --- |
| Clustered lighting | compute light culling into SSBOs | CPU froxel binning (16x9x24) uploaded as buffer textures (`samplerBuffer`/`usamplerBuffer`, core since 3.1) |
| Occlusion culling | GPU Hi-Z + indirect draws | CPU depth pyramid of conservative occluder boxes |
| SSAO / fog | compute at reduced resolution | half-resolution fragment passes with bilinear composite |
| Reflection probes | cube-map arrays | two bound cube maps (fragment sampler limit 16) |

Measured on the owner-agreed P20/P22 workstation (Intel UHD 620, Mesa) at
1280x720 (`RenderFeatureBench`): CPU binning of 516 lights 0.8–1.2 ms; CPU
occlusion of 513 objects 1.7–2.0 ms; clustered shading of 512 point + 4 spot
lights is *cheaper* on the GPU than the old 8+4 uniform loop. The CPU costs are
inside the proposed budgets below on a cool CPU. Straight after 40 minutes of
sandbox laps, the throttled laptop measured 1.6 and 3.1 ms, which exceeds
them. The GPU is the bottleneck on this integrated
part with or without compute. A Vulkan (or GL 4.3+) backend would let binning,
occlusion and indirect draws move to the GPU, but it is a large, separate
project with its own validation cost, and the gate blockers today are hosted
CI, platform coverage and reference hardware — not the API.

Revisit triggers: a reference machine/budget that the CPU binning or occlusion
cannot meet; > 1024 dynamic lights or > ~2,000 occludees per view; a need for
GPU-driven rendering or bindless resources; dropping macOS GL (deprecated) as
a target. The first step would be a `RenderDevice` backend seam, not a rewrite.

## Feature design

- **Clustered forward lighting.** Lights are assigned conservatively (sphere vs
  cluster AABB in view space); a CPU property test checks 29,000 random points
  against brute force with zero missing lights. Clusters keep up to 64 lights;
  overflow is counted in `FrameStatistics`. Shadowed spots (≤4) stay on the
  uniform path because shadow lookups use derivatives that are undefined in
  non-uniform loops. Limits: 1024 point, 256 spot lights.
- **Prepass, SSAO, SSR.** A depth/normal/roughness/metallic prepass (octahedral
  normals) runs only when AO or SSR is enabled. SSAO (16-tap hemisphere, 4x4
  blur) is half resolution and scales ambient light only. SSR ray-marches view
  space (48 steps + 6 binary refinements), fades by roughness, edges, distance
  and Fresnel, and is composited additively. It is an approximation over IBL,
  not an energy-conserving replacement.
- **Reflection probes.** Up to two boxes, captured by the renderer (sky + lit
  opaque/transparent, no shadows/screen effects) into a cube map, prefiltered
  like the environment and box-projected per fragment with an edge fade.
- **Volumetric fog.** Height-attenuated density, Henyey-Greenstein sun
  in-scattering with cascade-shadow visibility, ambient in-scattering, at half
  resolution with interleaved-gradient jitter.
- **Time of day and weather.** Astronomical sun position (declination, hour
  angle, latitude), warm low sun, moonlight at night, sky gradients and a disk
  for IBL; a deterministic weather blend (cloud, rain, fog, wind) drives sun
  dimming, fog, surface wetness (darker, smoother upward faces) and a rain
  overlay.
- **Occlusion culling.** Occluders are boxes inside opaque geometry; a texel is
  written only when a face fully covers it, at the face's farthest depth, so the
  buffer never claims more occlusion than exists. A property test confirms that
  no culled object has a visible sample point (1,034 culled of 2,400).
- **Per-pass GPU timestamps** (shadows, prepass, AO, opaque, reflections, fog,
  post) are reported from a four-frame query ring.
- **Environmental audio.** A Freeverb-style comb/all-pass reverb node sits on the
  SFX bus; its parameters blend from the strongest zone around the listener.
  Spatial voices route through a per-voice one-pole low-pass/gain node set by
  `SetOcclusion`; `RaycastOcclusion` derives occlusion from five physics rays.
  Audio-thread nodes read parameters through atomics only.

## Proposed per-feature budgets (not yet agreed)

At 1280x720 on the reference workstation, measured with `RenderFeatureBench
--verify-budgets`: clustered lighting vs the uniform baseline ≤ +2.0 ms GPU;
AO (prepass + AO) ≤ 4.5 ms; SSR (prepass + reflections) ≤ 3.0 ms; probes ≤
1.5 ms; fog ≤ 5.0 ms; light binning ≤ 1.5 ms CPU; occlusion ≤ 2.5 ms CPU. They
were proposed after the first measurement and need owner agreement (Q9) before
they become gate criteria.

## Consequences

The renderer's public structs grow (backwards compatible defaults; the uniform
path remains). Image tests compare five reviewed llvmpipe references and assert
each feature's behaviour; hardware Mesa reproduces them within 0.03 mean error.

GL 3.3 without direct state access needs bindings to create resources, and
state queries or `glGetError` are synchronous under Mesa's default threaded
dispatch (glthread). The OpenWorld strict captures showed streaming
frames above 2 ms whose main-thread CPU time was under 1 ms. Mesh and untextured model
construction therefore avoid such queries and defer error checks to the next
render (`docs/render3d.md`). The streaming sample also runs the driver on its
main thread (`mesa_glthread=false` unless the environment sets it): with
glthread, upload data is copied into command batches on the main thread and a
strict lap exceeded 2 ms of streaming CPU in a two-upload frame. Without it, the
full-lap median frame time does not rise (1.14 ms off vs 1.20 ms on), and
streaming peaks at 0.98 ms CPU. Explicit upload queues and persistent mapped
buffers would need GL 4.4 or Vulkan; this is a cost of staying on GL 3.3 and is
recorded for the next API re-evaluation, but it does not change the decision.
Camera inputs are validated before projection (`ValidateCamera`) so invalid
cameras cannot reach undefined float-to-int conversions (audit AUD-03).
