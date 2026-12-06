# Raylib for y--

[raylib](https://www.raylib.com) 6.2 with **raymath**, **rlgl** and **raygui** 5.0, in one module under raylib's own
names. The build fetches both at pinned versions and links raylib statically into `liby-raylib.so`.

Of the 989 functions of the four headers, 936 are bound: 836 generated from raylib's own API description and 100
written by hand. The other 53 are left out on purpose: the Init/Close/Unload functions (objects do that), C memory
helpers, and callbacks that would run on the audio thread. `src_gen/coverage.txt` lists every function and how it is bound.

```ymm
import Raylib

define function main(): {
    let _win = Raylib.Window(800, 450, "hello")
    Raylib.SetTargetFPS(60)
    let ball = Raylib.Vector2(400, 225)
    while not Raylib.WindowShouldClose() do: {
        if Raylib.IsKeyDown(Raylib.KEY_RIGHT): { ball.x += 4 }
        Raylib.BeginDrawing()
        Raylib.ClearBackground(Raylib.RAYWHITE)
        Raylib.DrawCircleV(ball, 30, Raylib.MAROON)
        Raylib.DrawText("move the ball with the arrow key", 10, 10, 20, Raylib.DARKGRAY)
        Raylib.EndDrawing()
    }
}
```

## No init, no unload

- **`Raylib.Window(width, height, title)`** opens the window (InitWindow). Every GPU object (Texture,
  RenderTexture, Font, Shader, Model, uploaded Mesh, Material) keeps the window open, so it closes after the last
  of them, whatever order the variables go in. Set flags with `SetConfigFlags` before creating the window. Drawing or
  loading for the GPU with no window raises a ValueError instead of crashing.
- **The audio device** opens with the first Sound, Music or AudioStream and closes after the last.
  `Raylib.AudioDevice()` keeps it open in between (for `SetMasterVolume` before loading anything, say).
- **Resources unload themselves** when the last reference goes. A model keeps the textures and shaders its
  materials use; `LoadModelFromMesh` takes the mesh, and the Mesh object then shows the model's mesh. A sound
  alias keeps its source. Fonts, shaders and textures that raygui, `SetShapesTexture` or
  `SetAutomationEventList` use stay alive while they are set.

## How C things look in y--

- **Value structs** (Vector2, Vector3, Vector4/Quaternion, Matrix, Color, Rectangle, Camera3D/Camera, Camera2D,
  Ray, RayCollision, BoundingBox, NPatchInfo, Transform, BoneInfo, VrDeviceInfo, VrStereoConfig, AutomationEvent,
  GlyphInfo, MaterialMap) are objects with fields: `Raylib.Vector2(3, 4)`, `v.x`. Wherever one is asked, a list in
  field order works too: `DrawCircleV([400, 225], 30, [190, 33, 55, 255])`. Vectors take `+ - * /` and unary minus,
  matrices `*`, and all print readably.
- **A pointer to a struct** that raylib changes (`UpdateCamera(&camera, mode)`) changes the object in place:
  `Raylib.UpdateCamera(cam, Raylib.CAMERA_ORBITAL)`.
- **A pointer to a number** is a reference: `GuiCheckBox(bounds, "on", @checked)`, `GetCodepoint(text, @size)`.
  When the value is only written (`@size`, `@frames`), the reference is optional.
- **Resource fields** are mirrored: `texture.width`, `image.format`, `font.texture`, `target.texture`,
  `model.meshes`, `music.looping`. Fields a program may set take effect at the next call that uses the object:
  `model.transform`, `model.meshMaterial`, `model.materials[0].shader`, `material.maps[i].texture`, `shader.locs[i]`,
  `music.looping`.
- **Arrays** come back as lists (`LoadImageColors`, `LoadCodepoints`, `LoadDirectoryFiles`, `LoadModelAnimations`)
  and go in as lists (`DrawLineStrip(points, color)`; the count is the list's length).
- **Raw data**: bytes are `list[int]` (a str is accepted as its bytes); pixels for `UpdateTexture` are bytes in the
  texture's format or a list of Colors; samples for `UpdateSound` and `UpdateAudioStream` are floats from -1 to 1;
  shader values for `SetShaderValue` are a number, a list of numbers or a Vector/Color/Matrix. rlgl buffers take a
  list of numbers stored in 4 bytes each, element buffers a list of ints (unsigned shorts).
- **Mesh from lists**: `Raylib.Mesh({"vertices": [...], "indices": [...], ...})`, then `UploadMesh(mesh, false)`;
  `mesh.get_array("normals")` and `mesh.set_array(...)` read and change the CPU copy.
- **Text**: `TextFormat(format, [values])` takes printf specifiers and a list. `TextReplace`, `TextInsert` and
  `TextReplaceBetween` have no length limit; the other text functions keep raylib's 1024-byte limit.
- **Callbacks**: `SetTraceLogCallback(fn)` and the four file callbacks take y-- functions (None restores raylib's
  own). Errors raise y-- errors: a missing file is a FileNotFoundError, a resource raylib could not make an IOError,
  a bad argument a ValueError or TypeError.

## Building and testing

With `y---lang` and `y-lib-kit` next to this folder: `bash ../y-lib-kit/libtest.sh . ../y---lang` builds the
library, runs `tests/` on the VM, from `.ymc` and as a native executable, and writes `docs/` (`raylib.txt`,
`raylib.man`, `raylib.json`). The tests:

- `cpu.ymm` needs no window: values, operators, raymath, images, a mesh, text, data, files, waves, errors.
- `gpu.ymm` opens a hidden window (`FLAG_WINDOW_HIDDEN`; it needs a display) and reads pixels back: 2D shapes,
  textures, fonts, a shader, a model whose material and transform are changed through fields, a mesh built from
  lists, raygui, and the window's lifetime.
- `audio.ymm` opens the audio device and plays at volume 0: sounds, aliases, music from memory, streams, and the
  device's lifetime.

All three also pass under AddressSanitizer (the binding's code instrumented; leaks reported only in the y-- parser).

The bindings are generated: `python3 gen/generate.py` reads `gen/api/*_api.json` (made by raylib's
`tools/rlparser` from raylib.h, raymath.h, rlgl.h and raygui.h) and writes `src_gen/`. Do not edit `src_gen/`;
change the generator, `src/special.cpp` (functions written by hand) or `src/rt.cpp` (structs, resources, lifetime).

## Not covered

- Audio callbacks and processors (`SetAudioStreamCallback`, `Attach*Processor`): they run on the audio thread,
  where y-- code never runs. Feed a stream with `UpdateAudioStream` when `IsAudioStreamProcessed` says so.
- Native pointers: `GetWindowHandle`, `rlGetProcAddress`, `rlLoadExtensions`, `rlEnableStatePointer`.
- Not run here: a visible window with real input, gamepads, VR, model files with animations (no model file in the
  tests), and sound you can hear.
