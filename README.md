# Raylib for y--

[raylib](https://www.raylib.com) 6.2 with **raymath**, **rlgl** and **raygui** 5.0 as y-- objects. The build fetches
both at pinned versions and links raylib statically into `liby-raylib.so`.

```ymm
import Raylib

define function main(): {
    let win = Raylib.Window(800, 450, "hello")
    win.set_target_fps(60)
    let ball = Raylib.Vector2(400, 225)
    let target = Raylib.RenderTexture(64, 64)
    while not win.should_close() do: {
        if Raylib.Keyboard.is_down(Raylib.Key.RIGHT): { ball.x += 4 }
        target.begin()
        target.clear(Raylib.Color.BLANK)
        target.draw_circle_v(<32, 32>, 30, Raylib.Color.MAROON)
        target.end()
        win.begin_drawing()
        win.clear(Raylib.Color.RAYWHITE)
        target.texture.draw_v(ball - <32, 32>, Raylib.Color.WHITE)
        win.draw_text("move the ball with the right arrow", 10, 10, 20, Raylib.Color.DARKGRAY)
        win.end_drawing()
    }
}
```

## The objects

| Object | Made with | What it does |
|---|---|---|
| `Window` | `Raylib.Window(w, h, title)` | the window: `should_close`, `set_target_fps`, `begin_drawing`/`end_drawing`, `fps`, `frame_time`, size, position, state, cursor, clipboard, screenshots; and every drawing method (`clear`, `draw_circle`, `draw_text`, `draw_cube`, `draw_grid`, ...) |
| `RenderTexture` | `Raylib.RenderTexture(w, h)` | an off-screen canvas: `begin`/`end`, the same drawing methods, `texture` |
| `Image` | `Raylib.Image(path)`, `Image.gen_color(...)`, `Image.from_memory(...)` | pixels in memory: `resize`, `crop`, `flip_*`, `draw_*`, `get_color`, `colors`, `export`, `to_texture`, ... |
| `Texture` | `Raylib.Texture(path)`, `image.to_texture()` | pixels on the GPU: `draw`, `draw_ex`, `draw_rec`, `draw_pro`, `update`, `set_filter`, `to_image` |
| `Font` | `Raylib.Font(path)`, `Font.load_ex(...)`, `Font.default_font()` | `draw`, `measure`, `glyph_info`, `image_text` |
| `Shader` | `Raylib.Shader(vs, fs)`, `Shader.from_memory(vs, fs)` | `location`, `set_value`, `begin`/`end`, `locs` |
| `Camera2D`, `Camera3D` | `Raylib.Camera3D(position, target, up, fovy, projection)` | `begin`/`end`, `update`, `matrix`, `world_to_screen`, `screen_to_world_ray`, billboards |
| `Mesh`, `Model`, `Material`, `ModelAnimation` | `Mesh.gen_cube(...)`, `Raylib.Mesh({...})`, `Raylib.Model(path)`, `mesh.to_model()` | `draw`, `draw_ex`, `bounding_box`, `upload`, `set_texture`, `update_animation`; `model.materials[0].shader = shader` |
| `Wave`, `Sound`, `Music`, `AudioStream` | `Raylib.Wave(path)`, `Raylib.Sound(path)`, `wave.to_sound()`, `Raylib.Music(path)` | `play`, `stop`, `pause`, `resume`, `is_playing`, `set_volume`, `set_pitch`, `set_pan`, `update`, `samples`, `crop`, `to_format` |
| `Vector2`, `Vector3`, `Vector4`, `Quaternion`, `Matrix` | `Raylib.Vector2(x, y)`, `Vector2.zero()`, `Matrix.translate(...)`, `Quaternion.from_euler(...)` | every raymath function as a method: `length`, `normalize`, `dot_product`, `lerp`, `rotate`, `transform`, `invert`, `to_matrix`, ...; operators `+ - * /`, unary `-`, `===`, printing |
| `Color` | `Raylib.Color(r, g, b, a)`, `Color.RED`, `Color.from_hsv(...)` | `fade`, `lerp`, `tint`, `brightness`, `to_int`, `to_hsv` |
| `Rectangle`, `BoundingBox`, `Ray` | `Raylib.Rectangle(x, y, w, h)` | `collides`, `overlap`, `contains`, `collides_circle`; `box.collides_sphere`; `ray.collision_box`, `ray.collision_mesh` |
| `Keyboard`, `Mouse`, `Touch`, `Gesture` | used through the class | `Keyboard.is_down(Key.A)`, `Mouse.position()`, `Mouse.is_button_pressed(MouseButton.LEFT)`, `Gesture.is_detected(...)` |
| `Gamepad`, `Monitor` | `Raylib.Gamepad(0)`, `Raylib.Monitor(0)` | `pad.is_button_down(...)`, `pad.axis_movement(...)`; `monitor.width()`, `monitor.refresh_rate()` |
| `Gui` | used through the class | raygui: `Gui.button(bounds, text)`, `Gui.slider(bounds, left, right, @value, min, max)`, `Gui.set_style(...)` |
| `Rlgl` | used through the class | rlgl: `Rlgl.begin(Rlgl.QUADS)`, `Rlgl.vertex2f(x, y)`, `Rlgl.end()` |
| `AudioDevice` | `Raylib.AudioDevice()` (optional) | keeps the audio device open; `AudioDevice.set_master_volume(v)` |

Functions that belong to no object are module functions with snake_case names: files (`Raylib.load_file_data`,
`Raylib.file_exists`), text (`Raylib.text_format`, `Raylib.text_split`), compression and hashes, random numbers,
point and circle collisions, splines, logging, `Raylib.set_config_flags`.

C enums are y-- enums without their prefix: `Raylib.Key.SPACE`, `Raylib.MouseButton.LEFT`, `Raylib.Flag.WINDOW_HIDDEN`,
`Raylib.PixelFormat.UNCOMPRESSED_R8G8B8A8`, `Raylib.ShaderUniform.VEC4`, `Raylib.CameraProjection.PERSPECTIVE`, with
`Key.names()`, `Key.name(65)` and the other Enum methods. Colors are `Raylib.Color.RED` and the like.
Where raylib's C API takes or gives an `int` that is one of these enums, the y-- signature names the enum: `Keyboard.is_down(key: Key)`,
`Keyboard.key_pressed() -> Key`, `Mouse.is_button_down(button: MouseButton)`, `begin_blend_mode(mode: BlendMode)`,
`set_trace_log_level(log_level: LogLevel)`, `Gamepad.button_pressed() -> GamepadButton`, `Gesture.detected() -> GestureType`,
`Camera3D(..., projection: CameraProjection)` and so on (`gen/generate.py`, `ENUM_PARAMS` / `ENUM_RETURNS` / `ENUM_FIELDS`).
A member is its int value, so `65` works for `Key.A`; an int that is no member is refused.

## No init, no unload

- The window opens with the Window object. Every GPU object (texture, render texture, font, shader, model, uploaded
  mesh) keeps it open, so it closes after the last of them, whatever order the variables go in.
  `Raylib.Window.is_open()` says whether one is open. Set flags with `Raylib.set_config_flags` before creating it.
- The audio device opens with the first Sound, Music or AudioStream and closes after the last.
- Every object unloads what it holds when its last reference goes, or with `close()`. A model keeps the textures
  and shaders its materials use; `mesh.to_model()` hands the mesh to the model; a sound alias keeps its source.
- Drawing on a RenderTexture outside its `begin()`/`end()`, or on the window while a render texture is being drawn
  into, raises a ValueError instead of drawing in the wrong place. Loading a missing file raises FileNotFoundError.

## Values

- Wherever a Vector2, Vector3, Color, Rectangle or other value is asked, a built-in vector `<x, y>` or a list in field
  order works too: `win.draw_circle_v(<400, 225>, 30, [190, 33, 55, 255])`.
- Fields are snake_case (`wave.frame_count`, `font.base_size`, `model.mesh_count`). Fields a program may set take
  effect at the next call: `model.transform`, `model.mesh_material`, `model.materials[i].shader` and `.maps`,
  `shader.locs[i]`, `music.looping`.
- Number, text and true/false fields have their type in strict programs: `v.x` is a `float`, `image.width` an `int`. A field that takes a vector or a list too (`camera.target`) or an enum member (`image.format`) has none; give a variable for it a type.
- Flags are enum members given one after another (or as a list): `Raylib.set_config_flags(Raylib.Flag.WINDOW_RESIZABLE, Raylib.Flag.MSAA_4X_HINT)`, `win.set_state(...)`, `win.is_state(...)`, `Raylib.Gesture.set_enabled(...)`.
- A pointer to a number is a reference: `Raylib.Gui.check_box(bounds, "on", @checked)`, `q.to_axis_angle(axis, @angle)`.
- Bytes are lists of ints (a str is accepted as its bytes); pixels for `texture.update` are bytes or Colors; samples
  for `sound.update` and `stream.update` are floats from -1 to 1.

## Building and testing

With `y---lang` and `y-lib-kit` next to this folder: `bash ../y-lib-kit/libtest.sh . ../y---lang` builds the
library, runs `tests/` on the VM, from `.ymc` and as a native executable, and writes `docs/` (`raylib.txt`,
`raylib.man`, `raylib.json`).

- `cpu.ymm` needs no window: vectors, quaternions, matrices, colors, collisions, enums, images, a mesh, text, files, waves, errors.
- `gpu.ymm` opens a hidden window (`Flag.WINDOW_HIDDEN`; it needs a display) and reads pixels back: drawing on a
  render texture, textures, fonts, a shader, a model whose material and transform are changed through fields, a mesh
  built from lists, raygui, and the window's lifetime.
- `audio.ymm` opens the audio device and plays at volume 0.

`Raylib.save_file_text` writes the whole text as given on every system, also a `\0` inside it (raylib itself stops at the first `\0`, and on Windows turns each `\n` into `\r\n`).

`gpu.ymm` and `audio.ymm` need a display with OpenGL and a sound device. On a machine without them (a CI runner) the test prints `SKIP` and the reason and stops; the lines before it are still compared.

All three pass under AddressSanitizer.

The bindings are generated: `gen/generate.py` reads `gen/api/*_api.json` (raylib's `tools/rlparser` output for
raylib.h, raymath.h, rlgl.h and raygui.h) and writes `src_gen/`; `gen/objects.py` decides which object or class each
function belongs to and its y-- name. Do not edit `src_gen/`. `src_gen/coverage.txt` lists every C function and
`src_gen/map.cpp` where it went (raylib's name is also in each function's doc).

## Not covered

- Audio callbacks and processors: they run on the audio thread, where y-- code never runs.
- Native pointers: `GetWindowHandle`, `rlGetProcAddress`, `rlLoadExtensions`, `rlEnableStatePointer`.
- Not run here: a visible window with real input, gamepads, VR, model files with animations, and sound you can hear.

## Code of other projects

The library file contains these projects on every system, linked statically. CMake downloads them and checks their SHA-256.

- raylib 6.2. zlib licence: [LICENSE](https://github.com/raysan5/raylib/blob/6.2/LICENSE).
- GLFW, which comes with raylib. zlib licence: [LICENSE.md](https://github.com/raysan5/raylib/blob/6.2/src/external/glfw/LICENSE.md).
- The single-file libraries in raylib's [src/external](https://github.com/raysan5/raylib/tree/6.2/src/external) (stb, miniaudio, dr_libs, cgltf, qoi and others). Each file names its own licence in its header: public domain, MIT, zlib or the like.
- raygui 5.0. zlib licence: [LICENSE](https://github.com/raysan5/raygui/blob/5.0/LICENSE).
