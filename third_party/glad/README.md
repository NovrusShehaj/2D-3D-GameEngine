# glad — OpenGL 3.3 core loader

Generated with glad 2.0.8 for `gl:core=3.3` plus `GL_KHR_debug`:

```sh
glad --api gl:core=3.3 --extensions GL_KHR_debug --out-path third_party/glad c
```

Files:

- `include/glad/gl.h`
- `include/KHR/khrplatform.h`
- `src/gl.c`

The generated loader is an implementation detail of `src/Engine/Platform/`.
No glad, GLFW, or OpenGL header is part of the installed public API. Do not
edit the generated files by hand; regenerate them and record the new version.

## Licence

The generated files carry `SPDX-License-Identifier: (WTFPL OR CC0-1.0) AND
Apache-2.0` and include Khronos header notices. The Apache-2.0 text is in
[`LICENSE`](LICENSE); the generated headers retain their own notices. The
glad generator itself is MIT-licensed.
