#!/usr/bin/env python3
"""Generate the Raylib module's bindings from raylib's own API description (gen/api/*_api.json, written by raylib's
tools/rlparser from raylib.h, raymath.h, rlgl.h and raygui.h).

Writes src_gen/structs.cpp (value structs), src_gen/constants.cpp, src_gen/functions_<n>.cpp and
src_gen/coverage.txt. Functions the rules cannot bind are written by hand in src/special.cpp (SPECIAL) or left out
on purpose (SKIP, with the reason). Do not edit src_gen/ by hand: change this file and run it again.

usage: python3 gen/generate.py          (from the library folder)
"""
import json, os, re, sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
OUT = os.path.join(ROOT, 'src_gen')
MODULES = ['raylib', 'raymath', 'rlgl', 'raygui']
API = {m: json.load(open(os.path.join(HERE, 'api', f'{m}_api.json'))) for m in MODULES}

# ------------------------------------------------------------------------------------------------ types
ALIASES = {'Quaternion': 'Vector4', 'Texture2D': 'Texture', 'TextureCubemap': 'Texture', 'RenderTexture2D': 'RenderTexture',
           'Camera': 'Camera3D', 'const Vector3': 'Vector3'}
VALUES = ['Vector2', 'Vector3', 'Vector4', 'Matrix', 'Color', 'Rectangle', 'NPatchInfo', 'Camera3D', 'Camera2D', 'Ray',
          'RayCollision', 'BoundingBox', 'Transform', 'BoneInfo', 'VrDeviceInfo', 'VrStereoConfig', 'AutomationEvent']
RESOURCES = ['Image', 'Texture', 'RenderTexture', 'Font', 'Mesh', 'Shader', 'Material', 'Model', 'ModelAnimation', 'Wave',
             'Sound', 'Music', 'AudioStream', 'AutomationEventList', 'rlRenderBatch']
AUDIO_RES = {'Sound', 'Music', 'AudioStream'}
STRUCTS = {}
for m in MODULES:
    for s in API[m]['structs']:
        STRUCTS.setdefault(s['name'], s)


def canon(t):
    t = t.strip()
    return ALIASES.get(t, t)


# ----------------------------------------------------------------------------------- functions written by hand
SPECIAL = set('''
SetShaderValue SetShaderValueV LoadRandomSequence TraceLog SetTraceLogCallback LoadFileData SaveFileData
LoadFileText SetLoadFileDataCallback SetSaveFileDataCallback SetLoadFileTextCallback SetSaveFileTextCallback CompressData
DecompressData EncodeDataBase64 DecodeDataBase64 ComputeMD5 ComputeSHA1 ComputeSHA256 SetAutomationEventList
LoadImageAnim LoadImageAnimFromMemory ExportImageToMemory LoadImageColors LoadImagePalette UpdateTexture
UpdateTextureRec GetPixelColor SetPixelColor LoadFontEx LoadFontFromMemory LoadFontData GenImageFontAtlas
LoadUTF8 LoadCodepoints GetCodepoint GetCodepointNext GetCodepointPrevious CodepointToUTF8 LoadTextLines
TextFormat TextJoin TextSplit UpdateMeshBuffer LoadMaterials SetMaterialTexture LoadModelAnimations
UpdateSound LoadWaveSamples LoadMusicStreamFromMemory UpdateAudioStream LoadDirectoryFiles
LoadDirectoryFilesEx LoadDroppedFiles GetGlyphInfo LoadModelFromMesh LoadSoundAlias GetFontDefault SetShapesTexture
GetShapesTexture LoadMaterialDefault
Vector3ToFloatV MatrixToFloatV QuaternionToAxisAngle
rlMultMatrixf rlGetShaderLocsDefault rlDrawRenderBatch rlSetRenderBatchActive rlLoadVertexBuffer rlLoadVertexBufferElement
rlUpdateVertexBuffer rlUpdateVertexBufferElements rlSetVertexAttributeDefault rlDrawVertexArrayElements
rlDrawVertexArrayElementsInstanced rlLoadTexture rlLoadTextureCubemap rlUpdateTexture rlGetGlTextureFormats
rlGenTextureMipmaps rlReadTexturePixels rlReadScreenPixels rlCopyFramebuffer rlSetUniform rlSetShader
rlLoadShaderBuffer rlUpdateShaderBuffer rlReadShaderBuffer rlLoadRenderBatch rlLoadShaderCode
rlLoadComputeShaderProgram rlCompileShader
GuiGetIcons GuiLoadIcons GuiLoadIconsFromMemory GuiListViewEx GuiTabBarEx GuiTextBox
GuiTextInputBox GuiValueBoxFloat GuiSetFont GuiGetFont StopAutomationEventRecording
'''.split())

SKIP = {
    'InitWindow': 'a Window object opens the window', 'CloseWindow': 'the window closes when the last Window and GPU object go',
    'InitAudioDevice': 'the audio device opens with the first audio object', 'CloseAudioDevice': 'the device closes after the last audio object',
    'GetWindowHandle': 'a native pointer', 'MemAlloc': 'memory is managed by the objects', 'MemRealloc': 'memory is managed by the objects',
    'MemFree': 'memory is managed by the objects', 'UnloadRandomSequence': 'the list is a y-- list', 'UnloadFileData': 'bytes are a y-- list',
    'UnloadFileText': 'text is a y-- str', 'UnloadImageColors': 'colors are a y-- list', 'UnloadImagePalette': 'colors are a y-- list',
    'UnloadFontData': 'glyphs are y-- objects', 'UnloadUTF8': 'text is a y-- str', 'UnloadCodepoints': 'codepoints are a y-- list',
    'UnloadTextLines': 'lines are a y-- list', 'UnloadWaveSamples': 'samples are a y-- list', 'UnloadDirectoryFiles': 'paths are a y-- list',
    'UnloadDroppedFiles': 'paths are a y-- list', 'UnloadModelAnimations': 'each animation goes with its object',
    'TextCopy': 'C buffer helper: y-- strings are copied by assignment', 'TextAppend': 'C buffer helper: use + on strings',
    'SetAudioStreamCallback': 'runs on the audio thread; y-- code never runs there (feed the stream with UpdateAudioStream)',
    'AttachAudioStreamProcessor': 'runs on the audio thread', 'DetachAudioStreamProcessor': 'runs on the audio thread',
    'AttachAudioMixedProcessor': 'runs on the audio thread', 'DetachAudioMixedProcessor': 'runs on the audio thread',
    'rlLoadExtensions': 'a native loader pointer', 'rlGetProcAddress': 'a native pointer', 'rlEnableStatePointer': 'a native pointer (OpenGL 1.1 only)',
    'rlUnloadRenderBatch': 'a RenderBatch goes with its object', 'rlglInit': 'the Window opens rlgl', 'rlglClose': 'the Window closes rlgl',
    'UnloadVrStereoConfig': 'VrStereoConfig is a value', 'UnloadAutomationEventList': 'goes with its object',
    'TextReplaceAlloc': 'TextReplace returns a new str already', 'TextReplaceBetweenAlloc': 'TextReplaceBetween returns a new str already',
    'TextInsertAlloc': 'TextInsert returns a new str already', 'TextIsEqual': 'use === on strings',
}
for r in RESOURCES:
    SKIP.setdefault(f'Unload{r}', 'the object unloads itself when it goes')
for n in ['UnloadTexture', 'UnloadRenderTexture', 'UnloadShader', 'UnloadSoundAlias', 'UnloadMusicStream', 'UnloadAudioStream',
          'UnloadImage', 'UnloadFont', 'UnloadMesh', 'UnloadMaterial', 'UnloadModel', 'UnloadWave', 'UnloadSound']:
    SKIP[n] = 'the object unloads itself when it goes'

# ----------------------------------------------------------------------------------------- window rules
CPU_PREFIX = ('Image', 'GenImage', 'LoadImage', 'ExportImage', 'Color', 'Fade', 'GetColor', 'GetPixel', 'SetPixel', 'CheckCollision',
              'GetCollisionRec', 'GetRayCollision', 'Wave', 'LoadWave', 'ExportWave', 'IsWave', 'File', 'Directory', 'IsPath',
              'IsFile', 'GetFile', 'GetDirectory', 'GetPrevDirectory', 'GetWorkingDirectory', 'GetApplicationDirectory',
              'MakeDirectory', 'ChangeDirectory', 'LoadDirectory', 'LoadFile', 'SaveFile', 'ExportDataAsCode', 'Compress',
              'Decompress', 'EncodeData', 'DecodeData', 'Compute', 'Text', 'GetTextBetween', 'GetCodepoint', 'CodepointToUTF8',
              'LoadCodepoints', 'LoadUTF8', 'LoadTextLines', 'GetRandomValue', 'SetRandomSeed', 'LoadRandomSequence',
              'SetTraceLogLevel', 'TraceLog', 'SetConfigFlags', 'SetTraceLogCallback', 'SetLoadFile', 'SetSaveFile',
              'IsImage', 'GetSpline', 'GenImageFontAtlas', 'LoadFontData', 'ExportMesh', 'GetMeshBoundingBox', 'IsAudioDeviceReady',
              'SetAudioStreamBufferSizeDefault', 'LoadAutomationEventList', 'ExportAutomationEventList', 'GetGlyph',
              'IsModelAnimationValid', 'GetModelBoundingBox', 'LoadVrStereoConfig', 'GetTime', 'WaitTime', 'OpenURL',
              'GetPixelDataSize', 'IsKey', 'GetKey', 'IsMouse', 'IsGamepad', 'GetGamepad', 'GetCharPressed', 'GetMouse',
              'GetTouch', 'IsGesture', 'GetGesture', 'SetGestures', 'IsCursor', 'GetFPS', 'GetFrameTime', 'SetTargetFPS',
              'SetExitKey', 'TakeScreenshot', 'SetMouse', 'SetGamepad', 'PollInputEvents', 'IsWindowReady', 'IsSoundValid',
              'IsMusicValid', 'IsAudioStreamValid', 'IsTextureValid', 'IsRenderTextureValid', 'IsShaderValid', 'IsFontValid',
              'IsModelValid', 'IsMaterialValid', 'GetImage', 'GetCameraMatrix', 'SetModelMeshMaterial')
CPU_EXCEPT = {'ImageText', 'ImageTextEx', 'ImageDrawText', 'ImageDrawTextEx', 'LoadImageFromTexture', 'LoadImageFromScreen',
              'TakeScreenshot', 'GetMouseRay', 'GetMouseX', 'GetMouseY', 'GetMousePosition', 'SetMousePosition', 'GetTouchX',
              'GetTouchY', 'GetTouchPosition', 'GetTouchPointId', 'GetTouchPointCount', 'SetMouseCursor', 'SetGamepadMappings'}
AUDIO_GLOBAL = {'SetMasterVolume', 'GetMasterVolume'}


def needs_window(name, mod):
    if mod == 'raymath':
        return False
    if mod in ('rlgl', 'raygui'):
        return True
    if name in CPU_EXCEPT:
        return True
    if name in AUDIO_GLOBAL or 'Sound' in name or 'Music' in name or 'AudioStream' in name:
        return False
    return not name.startswith(CPU_PREFIX)


# ---------------------------------------------------------------------------------------- value structs
def field_kind(t):
    t = canon(t)
    m = re.match(r'^(.*)\[(\d+)\]$', t)
    if m:
        return ('array', canon(m.group(1)), int(m.group(2)))
    if t in ('float', 'double'):
        return ('float',)
    if t in ('int', 'unsigned int', 'unsigned short', 'short'):
        return ('int', t)
    if t == 'unsigned char':
        return ('byte',)
    if t == 'bool':
        return ('bool',)
    if t in VALUES:
        return ('value', t)
    raise SystemExit(f'field type {t}')


def ctype(t):
    return {'Camera3D': 'Camera3D'}.get(t, t)


def gen_structs():
    o = ['// generated by gen/generate.py from gen/api/*_api.json: do not edit', '#include "../src/rt.hpp"', '',
         'namespace yray {']
    for v in VALUES:
        o.append(f'Class *{v}_cls = nullptr;')
    o.append('')
    for v in VALUES:
        s = STRUCTS[v]
        fs = s['fields']
        # out
        o.append(f'Value {v}_out(const {v} &x) {{')
        o.append(f'\tValue r = newObject({v}_cls);')
        for f in fs:
            o.append(f'\tsetField(r, "{f["name"]}", {out_expr(field_kind(f["type"]), "x." + f["name"])});')
        o.append('\treturn r;\n}')
        # back
        o.append(f'void {v}_back(const Value &r, const {v} &x) {{')
        for f in fs:
            k = field_kind(f['type'])
            if k[0] == 'value':
                o.append(f'\t{{ Value cur = fieldOf(r, "{f["name"]}"); if (isA(cur, {k[1]}_cls)) {k[1]}_back(cur, x.{f["name"]}); else setField(r, "{f["name"]}", {k[1]}_out(x.{f["name"]})); }}')
            else:
                o.append(f'\tsetField(r, "{f["name"]}", {out_expr(k, "x." + f["name"])});')
        o.append('}')
        # in
        names = ', '.join(f['name'] for f in fs)
        o.append(f'{v} {v}_in(const Value &v, const char *what, int l, int c) {{')
        o.append(f'\t{v} x;\n\tmemset(&x, 0, sizeof x);')
        o.append(f'\tif (isA(v, {v}_cls)) {{')
        for f in fs:
            o.append('\t\t' + in_stmt(field_kind(f['type']), f'x.{f["name"]}', f'fieldOf(v, "{f["name"]}")', 'what', f["name"]))
        o.append('\t\treturn x;\n\t}')
        o.append(f'\tif (v.type == ValueType::LIST || v.type == ValueType::TUPLE) {{')
        o.append(f'\t\tconst auto &e = listOf(v, what, l, c);')
        o.append(f'\t\tif (e.size() != {len(fs)})')
        o.append(f'\t\t\tthrow ValueError(std::string(what) + ": a {v} as a list has {len(fs)} elements ({names})", l, c);')
        for i, f in enumerate(fs):
            o.append('\t\t' + in_stmt(field_kind(f['type']), f'x.{f["name"]}', f'e[{i}]', 'what', f["name"]))
        o.append('\t\treturn x;\n\t}')
        o.append(f'\tthrow TypeError(std::string(what) + ": expected a {v} (or a list of {names})", l, c);\n}}')
        o.append('')
    # classes
    o.append('void registerStructs(Module &m) {')
    for v in VALUES:
        s = STRUCTS[v]
        fs = s['fields']
        desc = s.get('description', '')
        params = ', '.join('{"%s?", "%s"}' % (f['name'], ytype_field(field_kind(f['type']))) for f in fs)
        o.append(f'\t{{\n\t\tClass &C = m.cls("{v}", {json.dumps(desc + ". A value: fields " + ", ".join(f["name"] for f in fs) + "; a list in this order is accepted wherever a " + v + " is asked.")});')
        o.append(f'\t\t{v}_cls = &C;')
        o.append(f'\t\tC.ctor({{{params}}}, "Every field is optional and starts at zero.", [](Args &a) -> void * {{')
        o.append(f'\t\t\t{v} x;\n\t\t\tmemset(&x, 0, sizeof x);')
        for i, f in enumerate(fs):
            o.append(f'\t\t\tif (a.has({i})) ' + in_stmt(field_kind(f['type']), f'x.{f["name"]}', f'a.v({i})', f'"{v}"', f["name"], 'a.line', 'a.col'))
        o.append(f'\t\t\t{v}_back(a.all[0], x);\n\t\t\treturn nullptr;\n\t\t}});')
        o.append('\t}')
    o.append('}\n} // namespace yray')
    return '\n'.join(o) + '\n'


def ytype_field(k):
    return {'float': 'float', 'int': 'int', 'byte': 'int', 'bool': 'bool'}.get(k[0]) or (k[1] + ' | list' if k[0] == 'value' else ('str' if k[1] == 'char' else 'list'))


def out_expr(k, e):
    if k[0] == 'float':
        return f'Value::Float({e})'
    if k[0] in ('int', 'byte'):
        return f'Value::Int((long long){e})'
    if k[0] == 'bool':
        return f'Value::Bool({e})'
    if k[0] == 'value':
        return f'{k[1]}_out({e})'
    _, et, n = k
    if et == 'char':
        return f'Value::String(std::string({e}, strnlen({e}, {n})))'
    if et == 'float':
        return f'floats({e}, {n})'
    if et == 'int':
        return f'ints({e}, {n})'
    return f'[&]{{ std::vector<Value> xs; for (int i = 0; i < {n}; i++) xs.push_back({et}_out({e}[i])); return Value::List(xs); }}()'


def in_stmt(k, dst, src, what, field, l='l', c='c'):
    W = f'{what}, "{field}"'
    if k[0] == 'float':
        return f'{dst} = (float)num({src}, {W}, {l}, {c});'
    if k[0] == 'int':
        return f'{dst} = ({k[1]})num({src}, {W}, {l}, {c});'
    if k[0] == 'byte':
        return f'{dst} = byteOf({src}, {W}, {l}, {c});'
    if k[0] == 'bool':
        return f'{dst} = truth({src}, {W}, {l}, {c});'
    if k[0] == 'value':
        return f'{dst} = {k[1]}_in({src}, {what}, {l}, {c});'
    _, et, n = k
    if et == 'char':
        return f'textInto({dst}, {n}, {src}, {W}, {l}, {c});'
    if et in ('float', 'int'):
        return f'numsInto({dst}, {n}, {src}, {W}, {l}, {c});'
    return f'{{ const auto &xs = listOf({src}, {what}, {l}, {c}); if (xs.size() != {n}) throw ValueError(std::string({what}) + ".{field} needs {n} elements", {l}, {c}); for (int i = 0; i < {n}; i++) {dst}[i] = {et}_in(xs[i], {what}, {l}, {c}); }}'


# --------------------------------------------------------------------------------------------- constants
def gen_constants():
    o = ['// generated by gen/generate.py from gen/api/*_api.json: do not edit', '#include "../src/rt.hpp"', '',
         'namespace yray {', 'void registerConstants(Module &m) {']
    known = {}
    seen = set()
    for mod in MODULES:
        for e in API[mod]['enums']:
            for v in e['values']:
                if v['name'] in seen:
                    continue
                seen.add(v['name'])
                known[v['name']] = v['value']
                o.append(f'\tm.value("{v["name"]}", Value::Int({v["value"]}), "int", {json.dumps(e["name"] + ": " + v.get("description", ""))});')
    for mod in MODULES:
        for d in API[mod]['defines']:
            n, t, v = d['name'], d['type'], d['value']
            if n in seen or '(' in n:
                continue
            desc = json.dumps(d.get('description', '') or n)
            if t == 'INT':
                o.append(f'\tm.value("{n}", Value::Int({int(v)}), "int", {desc});')
            elif t in ('FLOAT', 'DOUBLE'):
                o.append(f'\tm.value("{n}", Value::Float({float(v)!r}), "float", {desc});')
            elif t == 'FLOAT_MATH':
                o.append(f'\tm.value("{n}", Value::Float({"0.017453292519943295" if n == "DEG2RAD" else "57.29577951308232"}), "float", {desc});')
            elif t == 'STRING':
                o.append(f'\tm.value("{n}", Value::String({json.dumps(v)}), "str", {desc});')
            elif t == 'COLOR':
                r, g, b, a = re.findall(r'\d+', v)
                o.append(f'\tm.value("{n}", Color_out(Color{{{r}, {g}, {b}, {a}}}), "Color", {desc});')
            elif t == 'UNKNOWN' and isinstance(v, str) and v in known:
                o.append(f'\tm.value("{n}", Value::Int({known[v]}), "int", {json.dumps("same as " + v)});')
            else:
                continue
            seen.add(n)
    o.append('}\n} // namespace yray')
    return '\n'.join(o) + '\n'


# --------------------------------------------------------------------------------------------- functions
SCALAR_REF = {'int *': ('int', 'Value::Int'), 'bool *': ('bool', 'Value::Bool'), 'float *': ('float', 'Value::Float')}
COUNT_NAMES = re.compile(r'(Count|count|length|Size|size|instances)$')
# raylib's TextReplace, TextReplaceBetween and TextInsert write into a 1024-byte static buffer; the Alloc versions have
# no limit, so the y-- names call those and free the result
CALL_AS = {'TextReplace': 'TextReplaceAlloc', 'TextReplaceBetween': 'TextReplaceBetweenAlloc', 'TextInsert': 'TextInsertAlloc'}
FREE_RET = set(CALL_AS)
NULL_TEXT = lambda fn: fn.startswith('Gui') or fn in ('LoadShader', 'LoadShaderFromMemory', 'rlLoadShaderProgram', 'LoadDirectoryFilesEx')


class Unhandled(Exception):
    pass


def bind(f, mod):
    name = f['name']
    params = f.get('params', [])
    ps, pre, call, post = [], [], [], []
    loc = 'a.line, a.col'
    i = 0
    ai = 0  # y-- argument index
    while i < len(params):
        p = params[i]
        t, pn = p['type'].strip(), p['name']
        ct = canon(t)
        nxt = params[i + 1] if i + 1 < len(params) else None
        arr = re.match(r'^const (\w[\w ]*?) \*$', t)
        if arr and arr.group(1) != 'char' and nxt and nxt['type'] == 'int' and COUNT_NAMES.search(nxt['name']):
            et = canon(arr.group(1))
            if et in VALUES:
                ps.append((pn, f'list[{et}] | list'))
                pre.append(f'std::vector<{et}> p{i}; for (const auto &e : listOf(a.v({ai}), "{pn}", {loc})) p{i}.push_back({et}_in(e, "{pn}", {loc}));')
                call += [f'p{i}.data()', f'(int)p{i}.size()']
            elif et in ('int', 'float'):
                ps.append((pn, f'list[{et}]'))
                fn = 'intsOf' if et == 'int' else 'floatsOf'
                pre.append(f'auto p{i} = {fn}(a.v({ai}), "{pn}", {loc});')
                call += [f'p{i}.data()', f'(int)p{i}.size()']
            elif et == 'unsigned char':
                ps.append((pn, 'list[int] | str'))
                pre.append(f'std::string p{i} = bytesArg(a.v({ai}), "{pn}", {loc});')
                call += [f'(const unsigned char *)p{i}.data()', f'(int)p{i}.size()']
            else:
                raise Unhandled(t)
            i += 2
            ai += 1
            continue
        if ct == 'int':
            ps.append((pn, 'int')); call.append(f'(int)a.i({ai})')
        elif ct in ('unsigned int', 'unsigned char'):
            mx = '255' if ct == 'unsigned char' else '4294967295LL'
            ps.append((pn, 'int'))
            pre.append(f'if (a.i({ai}) < 0 || a.i({ai}) > {mx}) throw ValueError("{name}: {pn} must be from 0 to " + std::string("{mx}").substr(0, std::string("{mx}").find("L")), {loc});')
            call.append(f'({ct})a.i({ai})')
        elif ct in ('float', 'double'):
            ps.append((pn, 'float')); call.append(f'({ct})a.f({ai})')
        elif ct == 'bool':
            ps.append((pn, 'bool')); call.append(f'a.b({ai})')
        elif ct == 'const char *':
            if NULL_TEXT(name):
                ps.append((pn, 'str | None'))
                pre.append(f'std::string s{i} = a.has({ai}) ? a.s({ai}) : std::string();')
                call.append(f'(a.has({ai}) ? s{i}.c_str() : nullptr)')
            else:
                ps.append((pn, 'str'))
                pre.append(f'std::string s{i} = a.s({ai});')
                call.append(f's{i}.c_str()')
        elif ct in VALUES:
            ps.append((pn, f'{ct} | list'))
            pre.append(f'{ct} p{i} = {ct}_in(a.v({ai}), "{pn}", {loc});')
            call.append(f'p{i}')
        elif ct.endswith(' *') and canon(ct[:-2]) in VALUES:
            vt = canon(ct[:-2])
            ps.append((pn, vt))
            pre.append(f'{vt} p{i} = {vt}_in(a.v({ai}), "{pn}", {loc});')
            call.append(f'&p{i}')
            post.append(f'{vt}_back(a.v({ai}), p{i});')
        elif ct in RESOURCES:
            ps.append((pn, ct))
            pre.append(f'{ct} p{i} = *{ct}_ptr(a.v({ai}), {loc});')
            call.append(f'p{i}')
        elif ct.endswith(' *') and canon(ct[:-2]) in RESOURCES:
            rt = canon(ct[:-2])
            ps.append((pn, rt))
            pre.append(f'{rt} *p{i} = {rt}_ptr(a.v({ai}), {loc});')
            call.append(f'p{i}')
            post.append(f'{rt}_out(a.v({ai}));')
        elif ct in SCALAR_REF:
            yt, mk = SCALAR_REF[ct]
            ps.append((pn, 'any'))
            cty = ct[:-2]
            if yt == 'bool':
                pre.append(f'Value r{i} = deref(a.v({ai})); bool p{i} = r{i}.type == ValueType::BOOL ? r{i}.asBool() : num(r{i}, "{pn}", "", {loc}) != 0;')
            else:
                pre.append(f'{cty} p{i} = ({cty})num(deref(a.v({ai})), "{pn}", "", {loc});')
            call.append(f'&p{i}')
            post.append(f'writeBack(a.v({ai}), {mk}(p{i}));')
        else:
            raise Unhandled(t)
        i += 1
        ai += 1
    rt = canon(f['returnType'])
    c = f'::{CALL_AS.get(name, name)}({", ".join(call)})'
    if rt == 'void':
        ret, body = 'None', [c + ';', *post, 'return Value::None();']
    elif rt in ('int', 'unsigned int', 'long'):
        ret, body = 'int', [f'long long r = (long long){c};', *post, 'return Value::Int(r);']
    elif rt in ('float', 'double'):
        ret, body = 'float', [f'double r = {c};', *post, 'return Value::Float(r);']
    elif rt == 'bool':
        ret, body = 'bool', [f'bool r = {c};', *post, 'return Value::Bool(r);']
    elif rt in ('const char *', 'char *'):
        ret = 'str'
        body = [f'const char *r = {c};', 'std::string s = r ? r : "";']
        if name in FREE_RET:
            body.append('MemFree((void *)r);')
        body += [*post, 'return Value::String(s);']
    elif rt in VALUES:
        ret, body = rt, [f'{rt} r = {c};', *post, f'return {rt}_out(r);']
    elif rt in RESOURCES:
        ret = rt
        body = []
        if rt in AUDIO_RES:
            body.append(f'auto tok = audio("{name}", {loc});')
        body += [f'{rt} r = {c};', *post, f'return {rt}_new(r, "{name}", {loc});']
    else:
        raise Unhandled('return ' + rt)
    head = []
    if needs_window(name, mod):
        head.append(f'needWindow("{name}", {loc});')
    if name in AUDIO_GLOBAL:
        head.append(f'if (!audioIfOpen()) throw ValueError("{name}: no audio device is open (an AudioDevice, Sound, Music or AudioStream opens it)", {loc});')
    for k, p in enumerate(params):
        if name.startswith('Load') and p['name'] == 'fileName':
            head.append(f'fileMustExist("{name}", a.s({k}), {loc});')
        if name == 'LoadShader':
            head.append(f'if (a.has({k})) fileMustExist("{name}", a.s({k}), {loc});')
    lines = head + pre + body
    return ps, ret, lines


def doc_of(f):
    d = f.get('description', '').strip()
    return d[0].upper() + d[1:] if d else ''


def gen_functions():
    entries, cover = [], []
    seen = set()
    for mod in MODULES:
        for f in API[mod]['functions']:
            n = f['name']
            if n in seen:
                continue
            seen.add(n)
            if n in SKIP:
                cover.append(f'{mod}\t{n}\tleft out: {SKIP[n]}')
                continue
            if n in SPECIAL:
                cover.append(f'{mod}\t{n}\thand-written (src/special.cpp)')
                continue
            try:
                ps, ret, lines = bind(f, mod)
            except Unhandled as e:
                cover.append(f'{mod}\t{n}\tUNHANDLED {e}')
                continue
            cover.append(f'{mod}\t{n}\tgenerated')
            pj = ', '.join('{"%s", "%s"}' % p for p in ps)
            body = '\n'.join('\t\t' + l for l in lines)
            entries.append(f'\tm.fn("{n}", {{{pj}}}, "{ret}", {json.dumps(doc_of(f))}, [](Args &a) -> Value {{\n{body}\n\t}});')
    files = []
    per = (len(entries) + 3) // 4
    for k in range(4):
        part = entries[k * per:(k + 1) * per]
        files.append('\n'.join(['// generated by gen/generate.py from gen/api/*_api.json: do not edit', '#include "../src/rt.hpp"',
                                '#include "../src/raygui_decl.h"', '', 'namespace yray {', f'void registerGenerated{k}(Module &m) {{', *part,
                                '}', '} // namespace yray']) + '\n')
    return files, cover


def main():
    os.makedirs(OUT, exist_ok=True)
    open(os.path.join(OUT, 'structs.cpp'), 'w').write(gen_structs())
    open(os.path.join(OUT, 'constants.cpp'), 'w').write(gen_constants())
    files, cover = gen_functions()
    for k, s in enumerate(files):
        open(os.path.join(OUT, f'functions_{k}.cpp'), 'w').write(s)
    gen = sum(1 for c in cover if c.endswith('generated'))
    hand = sum(1 for c in cover if 'hand-written' in c)
    left = sum(1 for c in cover if 'left out' in c)
    bad = [c for c in cover if 'UNHANDLED' in c]
    head = f'# {len(cover)} functions: {gen} generated, {hand} hand-written, {left} left out on purpose, {len(bad)} not bound\n'
    open(os.path.join(OUT, 'coverage.txt'), 'w').write(head + '\n'.join(cover) + '\n')
    print(head.strip())
    for b in bad:
        print(b)


if __name__ == '__main__':
    main()
