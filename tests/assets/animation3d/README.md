# Animation fixture provenance

`humanoid.gltf` and the malformed variants are engine-authored MIT fixtures,
created by `scripts/generate_animation3d_fixture.py`. No external model, motion
capture or image content is used. Six rigidly weighted joints form a deliberately
simple humanoid with idle, walk and translating run clips. Eight malformed files
exercise joint bounds, inverse binds, channel targets, accessor outputs, nonfinite weights, vertex joints, key times
and zero quaternions.
Regenerate from the repository root, then update `SHA256SUMS` if intentionally
changing the fixture. Render image tolerances and measured counts are recorded
in the P16–P17 evidence; pose images compare GPU deformation with CPU geometry.
