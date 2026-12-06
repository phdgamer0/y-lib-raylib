"""Where each raylib function lives in the y-- API: a method of an object, a static function of a class, or a
module function. Rules first, then OVERRIDES for the names the rules get wrong.

target(name, params, ret) -> (kind, owner, method)
  kind: 'method' (owner instance, first C parameter is self), 'static' (owner class), 'ctor' (owner constructor),
        'canvas' (a drawing method of Window and RenderTexture), 'module' (Raylib.<method>)
"""
import re

# value and resource types that get methods; the token is how the type appears inside C names
TYPES = {  # canonical type: tokens, longest first
    'Image': ['Image'], 'Texture': ['TextureCubemap', 'Texture'], 'RenderTexture': ['RenderTexture'], 'Font': ['Font'],
    'Mesh': ['Mesh'], 'Shader': ['Shader'], 'Material': ['Material'], 'Model': ['ModelAnimation', 'Model'],
    'ModelAnimation': ['ModelAnimation'], 'Wave': ['Wave'], 'Sound': ['SoundAlias', 'Sound'], 'Music': ['MusicStream', 'Music'],
    'AudioStream': ['AudioStream'], 'AutomationEventList': ['AutomationEventList', 'AutomationEvent'], 'Vector2': ['Vector2'],
    'Vector3': ['Vector3'], 'Vector4': ['Vector4'], 'Quaternion': ['Quaternion'], 'Matrix': ['Matrix'], 'Color': ['Color'],
    'Rectangle': ['Rectangle', 'Rec'], 'Camera3D': ['Camera3D', 'Camera'], 'Camera2D': ['Camera2D', 'Camera'], 'Ray': ['Ray'],
    'BoundingBox': ['BoundingBox'], 'VrStereoConfig': ['VrStereo'], 'rlRenderBatch': ['RenderBatch'],
}
CTOR = {'LoadImage': 'Image', 'LoadTexture': 'Texture', 'LoadRenderTexture': 'RenderTexture', 'LoadFont': 'Font', 'LoadModel': 'Model',
        'LoadShader': 'Shader', 'LoadWave': 'Wave', 'LoadSound': 'Sound', 'LoadMusicStream': 'Music', 'LoadAudioStream': 'AudioStream',
        'LoadAutomationEventList': 'AutomationEventList', 'rlLoadRenderBatch': 'rlRenderBatch'}
INPUT = [('Key', 'Keyboard'), ('CharPressed', 'Keyboard'), ('Mouse', 'Mouse'), ('Gamepad', 'Gamepad'), ('Touch', 'Touch'), ('Gesture', 'Gesture')]
WINDOW = ('Window', 'Screen', 'Render', 'Clipboard', 'Cursor', 'FPS', 'FrameTime', 'TargetFPS', 'EventWaiting', 'Fullscreen',
          'Borderless', 'Maximize', 'Minimize', 'Restore', 'SwapScreenBuffer', 'PollInputEvents', 'TakeScreenshot', 'DroppedFiles',
          'FileDropped', 'ExitKey', 'ConfigFlags')

OVERRIDES = {
    # window and frame
    'BeginDrawing': ('method', 'Window', 'begin_drawing'), 'EndDrawing': ('method', 'Window', 'end_drawing'),
    'ClearBackground': ('canvas', None, 'clear'), 'GetTime': ('module', None, 'get_time'), 'WaitTime': ('module', None, 'wait_time'),
    'SetConfigFlags': ('module', None, 'set_config_flags'), 'GetMonitorCount': ('static', 'Monitor', 'count'),
    'GetCurrentMonitor': ('static', 'Monitor', 'current'), 'OpenURL': ('module', None, 'open_url'),
    'BeginBlendMode': ('canvas', None, 'begin_blend_mode'), 'EndBlendMode': ('canvas', None, 'end_blend_mode'),
    'BeginScissorMode': ('canvas', None, 'begin_scissor_mode'), 'EndScissorMode': ('canvas', None, 'end_scissor_mode'),
    'BeginTextureMode': ('method', 'RenderTexture', 'begin'), 'EndTextureMode': ('method', 'RenderTexture', 'end'),
    'BeginMode2D': ('method', 'Camera2D', 'begin'), 'EndMode2D': ('method', 'Camera2D', 'end'),
    'BeginMode3D': ('method', 'Camera3D', 'begin'), 'EndMode3D': ('method', 'Camera3D', 'end'),
    'BeginShaderMode': ('method', 'Shader', 'begin'), 'EndShaderMode': ('method', 'Shader', 'end'),
    'BeginVrStereoMode': ('method', 'VrStereoConfig', 'begin'), 'EndVrStereoMode': ('method', 'VrStereoConfig', 'end'),
    'LoadVrStereoConfig': ('static', 'VrStereoConfig', 'load'),
    'DrawFPS': ('canvas', None, 'draw_fps'),
    # cameras
    'UpdateCamera': ('method', 'Camera3D', 'update'), 'UpdateCameraPro': ('method', 'Camera3D', 'update_pro'),
    'GetCameraMatrix': ('method', 'Camera3D', 'matrix'), 'GetCameraMatrix2D': ('method', 'Camera2D', 'matrix'),
    'GetScreenToWorldRay': ('method', 'Camera3D', 'screen_to_world_ray', 1), 'GetScreenToWorldRayEx': ('method', 'Camera3D', 'screen_to_world_ray_ex', 1),
    'GetWorldToScreen': ('method', 'Camera3D', 'world_to_screen', 1), 'GetWorldToScreenEx': ('method', 'Camera3D', 'world_to_screen_ex', 1),
    'GetWorldToScreen2D': ('method', 'Camera2D', 'world_to_screen', 1), 'GetScreenToWorld2D': ('method', 'Camera2D', 'screen_to_world', 1),
    # textures and images
    'LoadTextureFromImage': ('method', 'Image', 'to_texture'), 'LoadTextureCubemap': ('method', 'Image', 'to_cubemap'),
    'LoadImageFromTexture': ('method', 'Texture', 'to_image'), 'LoadImageFromScreen': ('method', 'Window', 'screenshot_image'),
    'LoadRenderTextureEx': ('static', 'RenderTexture', 'with_depth'),
    'ImageFromImage': ('method', 'Image', 'sub_image'), 'ImageFromChannel': ('method', 'Image', 'channel'),
    'ImageText': ('static', 'Image', 'text'), 'ImageTextEx': ('method', 'Font', 'image_text'),
    'ExportImage': ('method', 'Image', 'export'), 'ExportImageToMemory': ('method', 'Image', 'export_to_memory'),
    'ExportImageAsCode': ('method', 'Image', 'export_as_code'), 'LoadImageColors': ('method', 'Image', 'colors'),
    'LoadImagePalette': ('method', 'Image', 'palette'), 'GetImageAlphaBorder': ('method', 'Image', 'alpha_border'),
    'GetImageColor': ('method', 'Image', 'get_color'), 'IsImageValid': ('method', 'Image', 'is_valid'),
    'UpdateTexture': ('method', 'Texture', 'update'), 'UpdateTextureRec': ('method', 'Texture', 'update_rec'),
    'GenTextureMipmaps': ('method', 'Texture', 'gen_mipmaps'), 'SetTextureFilter': ('method', 'Texture', 'set_filter'),
    'SetTextureWrap': ('method', 'Texture', 'set_wrap'), 'IsTextureValid': ('method', 'Texture', 'is_valid'),
    'IsRenderTextureValid': ('method', 'RenderTexture', 'is_valid'), 'SetShapesTexture': ('method', 'Texture', 'use_for_shapes'),
    'GetShapesTexture': ('static', 'Texture', 'shapes'), 'GetShapesTextureRectangle': ('static', 'Texture', 'shapes_rectangle'),
    'GetPixelColor': ('static', 'Color', 'from_pixel'), 'SetPixelColor': ('method', 'Color', 'to_pixel', 0),
    'GetPixelDataSize': ('module', None, 'get_pixel_data_size'),
    # fonts and text
    'GetFontDefault': ('static', 'Font', 'default_font'), 'LoadFontEx': ('static', 'Font', 'load_ex'), 'LoadFontFromImage': ('method', 'Image', 'to_font'),
    'LoadFontFromMemory': ('static', 'Font', 'from_memory'), 'LoadFontData': ('static', 'Font', 'load_data'),
    'GenImageFontAtlas': ('static', 'Image', 'font_atlas'), 'IsFontValid': ('method', 'Font', 'is_valid'),
    'ExportFontAsCode': ('method', 'Font', 'export_as_code'), 'DrawText': ('canvas', None, 'draw_text'),
    'DrawTextEx': ('method', 'Font', 'draw'), 'DrawTextPro': ('method', 'Font', 'draw_pro'), 'DrawTextCodepoint': ('method', 'Font', 'draw_codepoint'),
    'DrawTextCodepoints': ('method', 'Font', 'draw_codepoints'), 'MeasureText': ('module', None, 'measure_text'),
    'MeasureTextEx': ('method', 'Font', 'measure'), 'MeasureTextCodepoints': ('method', 'Font', 'measure_codepoints'),
    'GetGlyphIndex': ('method', 'Font', 'glyph_index'), 'GetGlyphInfo': ('method', 'Font', 'glyph_info'),
    'GetGlyphAtlasRec': ('method', 'Font', 'glyph_atlas_rec'), 'SetTextLineSpacing': ('module', None, 'set_text_line_spacing'),
    # shaders
    'LoadShaderFromMemory': ('static', 'Shader', 'from_memory'), 'IsShaderValid': ('method', 'Shader', 'is_valid'),
    'GetShaderLocation': ('method', 'Shader', 'location'), 'GetShaderLocationAttrib': ('method', 'Shader', 'location_attrib'),
    'SetShaderValue': ('method', 'Shader', 'set_value'), 'SetShaderValueV': ('method', 'Shader', 'set_value_v'),
    'SetShaderValueMatrix': ('method', 'Shader', 'set_value_matrix'), 'SetShaderValueTexture': ('method', 'Shader', 'set_value_texture'),
    # models
    'LoadModelFromMesh': ('method', 'Mesh', 'to_model'), 'IsModelValid': ('method', 'Model', 'is_valid'),
    'GetModelBoundingBox': ('method', 'Model', 'bounding_box'), 'GetMeshBoundingBox': ('method', 'Mesh', 'bounding_box'),
    'UploadMesh': ('method', 'Mesh', 'upload'), 'UpdateMeshBuffer': ('method', 'Mesh', 'update_buffer'), 'DrawMesh': ('method', 'Mesh', 'draw'),
    'DrawMeshInstanced': ('method', 'Mesh', 'draw_instanced'), 'ExportMesh': ('method', 'Mesh', 'export'), 'ExportMeshAsCode': ('method', 'Mesh', 'export_as_code'),
    'GenMeshTangents': ('method', 'Mesh', 'gen_tangents'), 'LoadMaterials': ('static', 'Material', 'load_all'),
    'LoadMaterialDefault': ('static', 'Material', 'default_material'), 'IsMaterialValid': ('method', 'Material', 'is_valid'),
    'SetMaterialTexture': ('method', 'Material', 'set_texture'), 'SetModelMeshMaterial': ('method', 'Model', 'set_mesh_material'),
    'LoadModelAnimations': ('static', 'ModelAnimation', 'load'), 'UpdateModelAnimation': ('method', 'Model', 'update_animation'),
    'UpdateModelAnimationEx': ('method', 'Model', 'update_animation_ex'), 'IsModelAnimationValid': ('method', 'Model', 'is_animation_valid'),
    'DrawBoundingBox': ('method', 'BoundingBox', 'draw'), 'DrawRay': ('method', 'Ray', 'draw'),
    'DrawBillboard': ('method', 'Camera3D', 'draw_billboard'), 'DrawBillboardRec': ('method', 'Camera3D', 'draw_billboard_rec'),
    'DrawBillboardPro': ('method', 'Camera3D', 'draw_billboard_pro'),
    # audio
    'LoadSoundFromWave': ('method', 'Wave', 'to_sound'), 'LoadSoundAlias': ('method', 'Sound', 'alias'), 'LoadWaveFromMemory': ('static', 'Wave', 'from_memory'),
    'LoadMusicStreamFromMemory': ('static', 'Music', 'from_memory'), 'LoadWaveSamples': ('method', 'Wave', 'samples'),
    'ExportWave': ('method', 'Wave', 'export'), 'ExportWaveAsCode': ('method', 'Wave', 'export_as_code'),
    'IsAudioDeviceReady': ('static', 'AudioDevice', 'is_ready'), 'SetMasterVolume': ('static', 'AudioDevice', 'set_master_volume'),
    'GetMasterVolume': ('static', 'AudioDevice', 'master_volume'), 'SetAudioStreamBufferSizeDefault': ('static', 'AudioStream', 'set_buffer_size_default'),
    # automation
    'SetAutomationEventList': ('method', 'AutomationEventList', 'use'), 'SetAutomationEventBaseFrame': ('static', 'AutomationEventList', 'set_base_frame'),
    'StartAutomationEventRecording': ('static', 'AutomationEventList', 'start_recording'), 'StopAutomationEventRecording': ('static', 'AutomationEventList', 'stop_recording'),
    'PlayAutomationEvent': ('static', 'AutomationEventList', 'play_event'), 'ExportAutomationEventList': ('method', 'AutomationEventList', 'export'),
    # colors
    'Fade': ('method', 'Color', 'fade'), 'GetColor': ('static', 'Color', 'from_int'), 'ColorFromHSV': ('static', 'Color', 'from_hsv'),
    'ColorFromNormalized': ('static', 'Color', 'from_normalized'),
    'ImageFormat': ('method', 'Image', 'to_format'), 'ImageMipmaps': ('method', 'Image', 'gen_mipmaps'), 'WaveFormat': ('method', 'Wave', 'to_format'),
    'ToggleBorderlessWindowed': ('method', 'Window', 'toggle_borderless_windowed'), 'SetGesturesEnabled': ('static', 'Gesture', 'set_enabled'),
    'SetWindowMonitor': ('method', 'Window', 'set_monitor', 0), 'GetMonitorCount': ('static', 'Monitor', 'count'),
    'GetCurrentMonitor': ('static', 'Monitor', 'current'), 'DrawTextureNPatch': ('method', 'Texture', 'draw_npatch'),
    'GetGamepadButtonPressed': ('static', 'Gamepad', 'button_pressed'), 'SetGamepadMappings': ('static', 'Gamepad', 'set_mappings'),
    'GetKeyPressed': ('static', 'Keyboard', 'key_pressed'), 'GetCharPressed': ('static', 'Keyboard', 'char_pressed'),
    'GetKeyName': ('static', 'Keyboard', 'key_name'), 'SetExitKey': ('static', 'Keyboard', 'set_exit_key'),
}
for n in ['CheckCollisionCircles', 'CheckCollisionCircleLine', 'CheckCollisionPointCircle', 'CheckCollisionPointTriangle',
          'CheckCollisionPointLine', 'CheckCollisionPointPoly', 'CheckCollisionLines', 'CheckCollisionSpheres']:
    OVERRIDES[n] = ('module', None, None)
OVERRIDES.update({'CheckCollisionRecs': ('method', 'Rectangle', 'collides', 0), 'GetCollisionRec': ('method', 'Rectangle', 'overlap', 0),
                  'CheckCollisionPointRec': ('method', 'Rectangle', 'contains', 1), 'CheckCollisionCircleRec': ('method', 'Rectangle', 'collides_circle', 2),
                  'CheckCollisionBoxes': ('method', 'BoundingBox', 'collides', 0), 'CheckCollisionBoxSphere': ('method', 'BoundingBox', 'collides_sphere', 0)})


# fields each object shows (mirrored from the C struct): a method may not have one of these names
FIELDS = {'Image': 'width height mipmaps format', 'Texture': 'id width height mipmaps format', 'RenderTexture': 'id texture depth',
          'Wave': 'frame_count sample_rate sample_size channels', 'Sound': 'frame_count stream', 'Music': 'frame_count looping ctx_type stream',
          'AudioStream': 'sample_rate sample_size channels', 'Font': 'base_size glyph_count glyph_padding texture recs',
          'Mesh': 'vertex_count triangle_count bone_count vao_id', 'Shader': 'id locs', 'Material': 'shader maps params',
          'Model': 'transform mesh_count material_count meshes materials mesh_material bone_count bones',
          'ModelAnimation': 'name bone_count keyframe_count', 'Camera3D': 'position target up fovy projection',
          'Camera2D': 'offset target rotation zoom', 'Ray': 'position direction', 'Vector2': 'x y', 'Vector3': 'x y z',
          'Vector4': 'x y z w', 'Quaternion': 'x y z w', 'Color': 'r g b a', 'Rectangle': 'x y width height',
          'BoundingBox': 'min max', 'Gamepad': 'index', 'Monitor': 'index', 'AutomationEventList': 'capacity count events'}


def snake(n):
    n = re.sub(r'([A-Z]+)([A-Z][a-z])', r'\1_\2', n)
    n = re.sub(r'([a-z0-9])([A-Z])', r'\1_\2', n)
    n = n.replace('2_D', '2D').replace('3_D', '3D').replace('V_R', 'VR')
    return n.lower().strip('_')


def canon_type(t):
    t = t.replace('const ', '').replace('*', '').strip()
    return {'Texture2D': 'Texture', 'TextureCubemap': 'Texture', 'RenderTexture2D': 'RenderTexture', 'Camera': 'Camera3D'}.get(t, t)


def strip_token(name, typ):
    for tok in TYPES.get(typ, [typ]):
        if tok in name:
            return name.replace(tok, '', 1)
    return name


def drop_get(m):
    return m[4:] if m.startswith('get_') and len(m) > 4 else m


def target(name, params, ret, mod):
    t = target0(name, params, ret, mod)
    if t[0] in ('method', 'static') and t[2] and name not in OVERRIDES:
        t = (t[0], t[1], drop_get(t[2])) + tuple(t[3:])
    if t[0] == 'method' and len(t) == 3:  # where self sits among the C parameters (-1: no parameter, a Window method)
        own = t[1]
        idx = -1
        for i, p in enumerate(params):
            ct = canon_type(p['type'])
            if ct == own or (own in ('Gamepad', 'Monitor') and p['name'] == own.lower()) or (own == 'Quaternion' and p['type'].replace('const ', '').startswith('Quaternion')):
                idx = i
                break
        t = t + (idx,)
    return t


def target0(name, params, ret, mod):
    if name in OVERRIDES:
        o = OVERRIDES[name]
        return (o[0], o[1], o[2] if o[2] else snake(name)) + ((o[3],) if len(o) > 3 else ())
    if mod == 'rlgl' and name not in CTOR:
        return ('static', 'Rlgl', snake(name[2:]))
    if mod == 'raygui':
        return ('static', 'Gui', snake(name[3:]))
    if name in CTOR:
        return ('ctor', CTOR[name], None)
    first = canon_type(params[0]['type']) if params else None
    retc = canon_type(ret)
    # raymath: Vector2Add(v1, v2) -> v1.add(v2); Vector2Zero() -> Vector2.zero(); MatrixTranslate(x, y, z) -> Matrix.translate(...)
    for t in ('Vector2', 'Vector3', 'Vector4', 'Quaternion', 'Matrix'):
        if name.startswith(t):
            rest = snake(name[len(t):]) or 'value'
            if first == t or (t == 'Quaternion' and first == 'Vector4' and params[0]['type'].startswith('Quaternion')):
                return ('method', t, rest)
            return ('static', t, rest)
    if name.startswith('Color') and first == 'Color':
        return ('method', 'Color', snake(name[5:]))
    if mod == 'raymath':  # Clamp, Lerp, Normalize, Remap, Wrap, FloatEquals
        return ('module', None, snake(name))
    for tok, cls in INPUT:
        if tok in name and not name.startswith(('Draw', 'Load', 'Unload')):
            if cls == 'Gamepad' and params and params[0]['name'] == 'gamepad':
                    return ('method', 'Gamepad', snake(name.replace('Gamepad', '', 1)))
            if cls == 'Gamepad':
                return ('static', 'Gamepad', snake(name.replace('Gamepad', '', 1)))
            return ('static', cls, snake(name.replace(tok, '', 1) if tok != 'CharPressed' else name))
    if name.startswith('GetMonitor') and params and params[0]['name'] == 'monitor':
        return ('method', 'Monitor', drop_get(snake(name.replace('Monitor', '', 1))))
    if any(w in name for w in WINDOW) and not name.startswith(('Draw', 'Image', 'Load', 'Unload', 'Gen')):
        return ('method', 'Window', snake(name.replace('Window', '', 1)) if name not in ('SetWindowTitle',) else 'set_title')
    # a function whose first parameter is an object type becomes its method
    if first in TYPES and first not in ('Vector2', 'Vector3', 'Color', 'Rectangle'):
        m = snake(strip_token(name, first))
        if first == 'Ray' and m.startswith('get_'):
            m = m[4:]
        return ('method', first, m)
    # loaders and generators of a type are its static functions
    if retc in TYPES and name.startswith(('Load', 'Gen')):
        rest = strip_token(name[4:] if name.startswith('Load') else name[3:], retc)
        return ('static', retc, snake(rest) if name.startswith('Load') else 'gen_' + snake(rest) if rest else 'gen')
    if name.startswith('Image') and first == 'Image':
        return ('method', 'Image', snake(name[5:]))
    if name.startswith('Draw'):
        return ('canvas', None, snake(name))
    return ('module', None, snake(name))


def display(name, params, ret, mod):
    """the y-- name a user writes, for messages: Raylib.Texture, Image.resize, Window.draw_circle, Raylib.load_file_data"""
    t = target(name, params, ret, mod)
    kind, owner, meth = t[0], t[1], t[2]
    if kind == 'ctor':
        return 'Raylib.' + owner
    if kind in ('method', 'static'):
        return owner + '.' + meth
    if kind == 'canvas':
        return 'Window.' + meth
    return 'Raylib.' + meth
