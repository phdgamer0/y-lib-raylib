// Value helpers, global state (window, audio device) and the resource kinds.
#include "rt.hpp"
#include <cstring>

namespace yray {
// ------------------------------------------------------------------------------------------------- values
static std::string where(const char *what, const char *field) {
	return field && *field ? std::string(what) + "." + field : std::string(what);
}
double num(const Value &v, const char *what, const char *field, int l, int c) {
	switch (v.type) {
	case ValueType::INT: return (double)v.asInt();
	case ValueType::FLOAT: return v.asFloat();
	case ValueType::BOOL: return v.asBool() ? 1 : 0;
	default: throw TypeError(where(what, field) + " must be a number", l, c);
	}
}
unsigned char byteOf(const Value &v, const char *what, const char *field, int l, int c) {
	double n = num(v, what, field, l, c);
	if (n < 0 || n > 255)
		throw ValueError(where(what, field) + " must be from 0 to 255", l, c);
	return (unsigned char)n;
}
bool truth(const Value &v, const char *what, const char *field, int l, int c) {
	return v.type == ValueType::BOOL ? v.asBool() : num(v, what, field, l, c) != 0;
}
void textInto(char *dst, int n, const Value &v, const char *what, const char *field, int l, int c) {
	if (v.type != ValueType::STRING)
		throw TypeError(where(what, field) + " must be a str", l, c);
	std::string t = v.asString();
	if ((int)t.size() >= n)
		throw ValueError(where(what, field) + " is longer than " + std::to_string(n - 1) + " bytes", l, c);
	memset(dst, 0, n);
	memcpy(dst, t.data(), t.size());
}
template <class T> static void numsIntoT(T *dst, int n, const Value &v, const char *what, const char *field, int l, int c) {
	const auto &xs = listOf(v, what, l, c);
	if ((int)xs.size() != n)
		throw ValueError(where(what, field) + " needs " + std::to_string(n) + " numbers", l, c);
	for (int i = 0; i < n; i++)
		dst[i] = (T)num(xs[i], what, field, l, c);
}
void numsInto(float *dst, int n, const Value &v, const char *what, const char *field, int l, int c) { numsIntoT(dst, n, v, what, field, l, c); }
void numsInto(int *dst, int n, const Value &v, const char *what, const char *field, int l, int c) { numsIntoT(dst, n, v, what, field, l, c); }

Value fieldOf(const Value &inst, const char *name) {
	auto *o = static_cast<InstanceObject *>(inst.ref.get());
	auto it = o->fields.find(name);
	return it == o->fields.end() ? Value::None() : it->second;
}
void setField(const Value &inst, const char *name, const Value &v) { static_cast<InstanceObject *>(inst.ref.get())->fields[name] = v; }
Value newObject(Class *cls) { return cls->make(nullptr); }
bool isA(const Value &v, Class *cls) {
	if (v.type != ValueType::INSTANCE)
		return false;
	for (auto *k : static_cast<InstanceObject *>(v.ref.get())->klass->mro)
		if (k == cls->klass.get())
			return true;
	return false;
}
const std::vector<Value> &listOf(const Value &v, const char *what, int l, int c) {
	if (v.type == ValueType::LIST)
		return static_cast<ListObject *>(v.ref.get())->elements;
	if (v.type == ValueType::TUPLE)
		return static_cast<TupleObject *>(v.ref.get())->elements;
	if (v.type == ValueType::VECTOR)
		return static_cast<VectorObject *>(v.ref.get())->elements;
	throw TypeError(std::string(what) + " must be a list", l, c);
}
Value floats(const float *p, size_t n) {
	std::vector<Value> v;
	v.reserve(n);
	for (size_t i = 0; i < n; i++)
		v.push_back(Value::Float(p[i]));
	return Value::List(v);
}
Value ints(const int *p, size_t n) {
	std::vector<Value> v;
	v.reserve(n);
	for (size_t i = 0; i < n; i++)
		v.push_back(Value::Int(p[i]));
	return Value::List(v);
}
std::vector<float> floatsOf(const Value &v, const char *what, int l, int c) {
	std::vector<float> out;
	for (const auto &e : listOf(v, what, l, c))
		out.push_back((float)num(e, what, "", l, c));
	return out;
}
std::vector<int> intsOf(const Value &v, const char *what, int l, int c) {
	std::vector<int> out;
	for (const auto &e : listOf(v, what, l, c)) {
		if (e.type != ValueType::INT)
			throw TypeError(std::string(what) + " must be a list of ints", l, c);
		out.push_back((int)e.asInt());
	}
	return out;
}
std::string bytesArg(const Value &v, const char *what, int l, int c) {
	if (v.type == ValueType::STRING)
		return v.asString();
	return bytesOf(v, what, l, c);
}
Value strings(char **p, int n) {
	std::vector<Value> v;
	for (int i = 0; i < n; i++)
		v.push_back(Value::String(p[i] ? p[i] : ""));
	return Value::List(v);
}
Value deref(const Value &v) {
	Value x = v;
	while (x.type == ValueType::REFERENCE && x.get_ptr_safe())
		x = *x.get_ptr_safe();
	return x;
}
void writeBack(const Value &v, const Value &result) {
	if (v.type != ValueType::REFERENCE)
		return;
	Value *p = v.get_ptr_safe();
	while (p && p->type == ValueType::REFERENCE && p->get_ptr_safe())
		p = p->get_ptr_safe();
	if (p)
		*p = result;
}

// -------------------------------------------------------------------------------------------- global state
static std::weak_ptr<WindowToken> gWindow;
static std::weak_ptr<AudioToken> gAudio;
WindowToken::~WindowToken() { CloseWindow(); }
AudioToken::AudioToken() { InitAudioDevice(); }
AudioToken::~AudioToken() { CloseAudioDevice(); }
std::shared_ptr<WindowToken> window() { return gWindow.lock(); }
std::shared_ptr<WindowToken> needWindow(const std::string &fn, int l, int c) {
	auto w = gWindow.lock();
	if (!w)
		throw ValueError(fn + ": no window is open; create a Raylib.Window first", l, c);
	return w;
}
std::shared_ptr<AudioToken> audioIfOpen() { return gAudio.lock(); }
std::shared_ptr<AudioToken> audio(const std::string &fn, int l, int c) {
	auto a = gAudio.lock();
	if (a)
		return a;
	a = std::make_shared<AudioToken>();
	if (!IsAudioDeviceReady())
		throw IOError(fn + ": the audio device could not be opened", l, c);
	gAudio = a;
	return a;
}
static std::map<std::string, std::shared_ptr<void>> &holds() {
	static auto *h = new std::map<std::string, std::shared_ptr<void>>(); // never destroyed: raylib may be gone at exit
	return *h;
}
void hold(const std::string &slot, std::shared_ptr<void> p) {
	if (p)
		holds()[slot] = std::move(p);
	else
		holds().erase(slot);
}

// ------------------------------------------------------------------------------------------------ resources
void fileMustExist(const std::string &fn, const std::string &path, int l, int c) {
	if (!FileExists(path.c_str()))
		throw FileNotFoundError(fn + ": no file '" + path + "'", l, c);
}
ResP resOf(const Value &v, Class *cls, int l, int c) {
	if (!isA(v, cls))
		throw TypeError("Raylib: expected a " + cls->name(), l, c);
	return *static_cast<ResP *>(cls->handleOf(v, l, c));
}
ResP resHandle(const Value &v, Class *cls, int l, int c) { return resOf(v, cls, l, c); }
Value wrap(Class *cls, ResP r) { return cls->make(new ResP(std::move(r))); }

template <class T> static ObjP<T> owned(const T &x, void (*fin)(T &)) {
	auto o = std::make_shared<Obj<T>>();
	o->own = x;
	o->owned = true;
	o->fin = fin;
	return o;
}
template <class T> static ObjP<T> borrowed(T *p, ResP parent) {
	auto o = std::make_shared<Obj<T>>();
	if (p)
		o->p = p;
	if (parent) {
		o->deps.push_back(parent);
		o->holder = parent->holder ? parent->holder : parent.get();
	}
	return o;
}
static void addWindow(Res &r) {
	if (auto w = window())
		r.deps.push_back(w);
}
static void ensureWindow(Res &r) {
	auto w = window();
	if (!w)
		return;
	for (auto &d : r.deps)
		if (d == w)
			return;
	r.deps.push_back(w);
}
static void fail(const std::string &fn, const char *what, int l, int c) {
	throw IOError(fn + ": raylib could not make the " + what + " (see raylib's log above)", l, c);
}

Class *Image_cls, *Texture_cls, *RenderTexture_cls, *Font_cls, *Mesh_cls, *Shader_cls, *Material_cls, *Model_cls, *ModelAnimation_cls,
	*Wave_cls, *Sound_cls, *Music_cls, *AudioStream_cls, *AutomationEventList_cls, *rlRenderBatch_cls, *GlyphInfo_cls, *MaterialMap_cls,
	*Window_cls, *AudioDevice_cls;

#define I(x) Value::Int((long long)(x))
#define F(x) Value::Float((double)(x))

// ---- Image
static void unloadImage(Image &x) { UnloadImage(x); }
Image *Image_ptr(const Value &v, int l, int c) { return objOf<Image>(v, Image_cls, l, c)->p; }
void Image_out(const Value &inst) {
	Image &x = *objOf<Image>(inst, Image_cls, 0, 0)->p;
	setField(inst, "width", I(x.width));
	setField(inst, "height", I(x.height));
	setField(inst, "mipmaps", I(x.mipmaps));
	setField(inst, "format", I(x.format));
}
Value Image_new(const Image &x, const std::string &fn, int l, int c) {
	if (!x.data || x.width <= 0 || x.height <= 0) {
		if (x.data)
			UnloadImage(x);
		fail(fn, "Image", l, c);
	}
	Value v = wrap(Image_cls, owned(x, unloadImage));
	Image_out(v);
	return v;
}
Value Image_view(Image *p, ResP parent) {
	Value v = wrap(Image_cls, borrowed(p, parent));
	Image_out(v);
	return v;
}

// ---- Texture
static void unloadTexture(Texture &x) { UnloadTexture(x); }
Texture *Texture_ptr(const Value &v, int l, int c) { return objOf<Texture>(v, Texture_cls, l, c)->p; }
void Texture_out(const Value &inst) {
	Texture &x = *objOf<Texture>(inst, Texture_cls, 0, 0)->p;
	setField(inst, "id", I(x.id));
	setField(inst, "width", I(x.width));
	setField(inst, "height", I(x.height));
	setField(inst, "mipmaps", I(x.mipmaps));
	setField(inst, "format", I(x.format));
}
Value Texture_new(const Texture &x, const std::string &fn, int l, int c) {
	if (x.id == 0)
		fail(fn, "Texture", l, c);
	auto o = owned(x, unloadTexture);
	addWindow(*o);
	Value v = wrap(Texture_cls, o);
	Texture_out(v);
	return v;
}
Value Texture_view(Texture *p, ResP parent) {
	auto o = borrowed(p, parent);
	addWindow(*o);
	Value v = wrap(Texture_cls, o);
	Texture_out(v);
	return v;
}
Value Texture_borrow(const Texture &t) { // raylib's default texture: never unloaded by us
	auto o = std::make_shared<Obj<Texture>>();
	o->own = t;
	addWindow(*o);
	Value v = wrap(Texture_cls, o);
	Texture_out(v);
	return v;
}

// ---- RenderTexture
static void unloadRenderTexture(RenderTexture &x) { UnloadRenderTexture(x); }
RenderTexture *RenderTexture_ptr(const Value &v, int l, int c) { return objOf<RenderTexture>(v, RenderTexture_cls, l, c)->p; }
void RenderTexture_out(const Value &inst) {
	auto o = objOf<RenderTexture>(inst, RenderTexture_cls, 0, 0);
	setField(inst, "id", I(o->p->id));
	setField(inst, "texture", Texture_view(&o->p->texture, o));
	setField(inst, "depth", Texture_view(&o->p->depth, o));
}
Value RenderTexture_new(const RenderTexture &x, const std::string &fn, int l, int c) {
	if (x.id == 0)
		fail(fn, "RenderTexture", l, c);
	auto o = owned(x, unloadRenderTexture);
	addWindow(*o);
	Value v = wrap(RenderTexture_cls, o);
	RenderTexture_out(v);
	return v;
}
Value RenderTexture_view(RenderTexture *p, ResP parent) {
	Value v = wrap(RenderTexture_cls, borrowed(p, parent));
	RenderTexture_out(v);
	return v;
}

// ---- Font
static void unloadFont(Font &x) { UnloadFont(x); }
Font *Font_ptr(const Value &v, int l, int c) { return objOf<Font>(v, Font_cls, l, c)->p; }
void Font_out(const Value &inst) {
	auto o = objOf<Font>(inst, Font_cls, 0, 0);
	Font &x = *o->p;
	setField(inst, "base_size", I(x.baseSize));
	setField(inst, "glyph_count", I(x.glyphCount));
	setField(inst, "glyph_padding", I(x.glyphPadding));
	setField(inst, "texture", Texture_view(&x.texture, o));
	std::vector<Value> recs;
	for (int i = 0; x.recs && i < x.glyphCount; i++)
		recs.push_back(Rectangle_out(x.recs[i]));
	setField(inst, "recs", Value::List(recs));
}
Value Font_new(const Font &x, const std::string &fn, int l, int c) {
	if (x.texture.id == 0)
		fail(fn, "Font", l, c);
	auto o = owned(x, unloadFont); // UnloadFont leaves raylib's default font alone
	addWindow(*o);
	Value v = wrap(Font_cls, o);
	Font_out(v);
	return v;
}
Value Font_view(Font *p, ResP parent) {
	auto o = borrowed(p, parent);
	addWindow(*o);
	Value v = wrap(Font_cls, o);
	Font_out(v);
	return v;
}
Value Font_default() {
	auto o = std::make_shared<Obj<Font>>();
	o->own = GetFontDefault();
	addWindow(*o);
	Value v = wrap(Font_cls, o);
	Font_out(v);
	return v;
}

// ---- Mesh
static void unloadMesh(Mesh &x) {
	if (x.vaoId || x.vboId) {
		UnloadMesh(x); // on the GPU: the mesh keeps the window open, so the context is still there
		return;
	}
	// CPU only: free the arrays without touching OpenGL (there may be no context, or a closed one)
	void *arrays[] = {x.vertices, x.texcoords, x.texcoords2, x.normals, x.tangents, x.colors, x.indices, x.boneIndices, x.boneWeights, x.animVertices, x.animNormals};
	for (void *p : arrays)
		MemFree(p);
}
Mesh *Mesh_ptr(const Value &v, int l, int c) { return objOf<Mesh>(v, Mesh_cls, l, c)->p; }
void Mesh_out(const Value &inst) {
	auto o = objOf<Mesh>(inst, Mesh_cls, 0, 0);
	Mesh &x = *o->p;
	if (x.vaoId || x.vboId)
		ensureWindow(*o); // on the GPU now: unload before the window closes
	setField(inst, "vertex_count", I(x.vertexCount));
	setField(inst, "triangle_count", I(x.triangleCount));
	setField(inst, "bone_count", I(x.boneCount));
	setField(inst, "vao_id", I(x.vaoId));
}
Value Mesh_new(const Mesh &x, const std::string &fn, int l, int c) {
	if (x.vertexCount <= 0) {
		UnloadMesh(x);
		throw ValueError(fn + ": the arguments make an empty mesh", l, c);
	}
	Value v = wrap(Mesh_cls, owned(x, unloadMesh));
	Mesh_out(v);
	return v;
}
Value Mesh_view(Mesh *p, ResP parent) {
	Value v = wrap(Mesh_cls, borrowed(p, parent));
	Mesh_out(v);
	return v;
}

// ---- Shader
static void unloadShader(Shader &x) { UnloadShader(x); } // leaves raylib's default shader alone
static void shaderIn(const Value &inst, Shader &x, int l, int c) {
	Value locs = fieldOf(inst, "locs");
	if (x.locs && (locs.type == ValueType::LIST)) {
		const auto &e = listOf(locs, "Shader.locs", l, c);
		for (size_t i = 0; i < e.size() && i < RL_MAX_SHADER_LOCATIONS; i++)
			x.locs[i] = (int)num(e[i], "Shader.locs", "", l, c);
	}
}
Shader *Shader_ptr(const Value &v, int l, int c) {
	auto o = objOf<Shader>(v, Shader_cls, l, c);
	shaderIn(v, *o->p, l, c);
	return o->p;
}
void Shader_out(const Value &inst) {
	Shader &x = *objOf<Shader>(inst, Shader_cls, 0, 0)->p;
	setField(inst, "id", I(x.id));
	setField(inst, "locs", x.locs ? ints(x.locs, RL_MAX_SHADER_LOCATIONS) : Value::List());
}
Value Shader_new(const Shader &x, const std::string &fn, int l, int c) {
	if (x.id == 0)
		fail(fn, "Shader", l, c);
	auto o = owned(x, unloadShader);
	addWindow(*o);
	Value v = wrap(Shader_cls, o);
	Shader_out(v);
	return v;
}
Value Shader_view(Shader *p, ResP parent) {
	auto o = borrowed(p, parent);
	addWindow(*o);
	Value v = wrap(Shader_cls, o);
	Shader_out(v);
	return v;
}
static Value shaderCopyView(const Shader &s) {
	auto o = std::make_shared<Obj<Shader>>();
	o->own = s;
	addWindow(*o);
	Value v = wrap(Shader_cls, o);
	Shader_out(v);
	return v;
}

// ---- Material and MaterialMap
// A material points at a shader and up to 12 textures. The objects of those stay alive while the material (or the
// model that holds it) does: they are kept in `held` of the owner. Textures and shaders a model or material loaded
// from a file become objects of their own the first time the material is built.
static Res *holderOf(Res &r, ResP self) { return r.holder ? r.holder : self.get(); }
static Value mapValue(MaterialMap &mm, std::map<unsigned int, Value> &made) {
	Value r = newObject(MaterialMap_cls);
	unsigned int id = mm.texture.id;
	Value tex;
	auto it = made.find(id);
	if (it != made.end())
		tex = it->second;
	else if (id == 0 || id == rlGetTextureIdDefault())
		tex = Texture_borrow(mm.texture);
	else
		tex = made[id] = Texture_new(mm.texture, "Raylib", 0, 0); // loaded with the model: owned by its object now
	setField(r, "texture", tex);
	setField(r, "color", Color_out(mm.color));
	setField(r, "value", F(mm.value));
	return r;
}
static void materialFields(const Value &inst, Material &m, std::map<unsigned int, Value> &madeTex, std::map<unsigned int, Value> &madeShader) {
	unsigned int sid = m.shader.id;
	Value sh;
	if (madeShader.count(sid))
		sh = madeShader[sid];
	else if (sid == 0 || sid == rlGetShaderIdDefault())
		sh = shaderCopyView(m.shader);
	else
		sh = madeShader[sid] = Shader_new(m.shader, "Raylib", 0, 0);
	setField(inst, "shader", sh);
	std::vector<Value> maps;
	for (int i = 0; m.maps && i < MAX_MATERIAL_MAPS; i++)
		maps.push_back(mapValue(m.maps[i], madeTex));
	setField(inst, "maps", Value::List(maps));
	setField(inst, "params", floats(m.params, 4));
}
static void materialIn(const Value &inst, Obj<Material> &o, Res &holder, int l, int c) {
	Material &m = *o.p;
	Value sh = fieldOf(inst, "shader");
	if (isA(sh, Shader_cls)) {
		auto so = objOf<Shader>(sh, Shader_cls, l, c);
		shaderIn(sh, *so->p, l, c);
		m.shader = *so->p;
		holder.held["shader:" + std::to_string((uintptr_t)&m)] = so;
	}
	Value maps = fieldOf(inst, "maps");
	if (maps.type == ValueType::LIST && m.maps) {
		const auto &e = listOf(maps, "Material.maps", l, c);
		for (size_t i = 0; i < e.size() && i < MAX_MATERIAL_MAPS; i++) {
			if (!isA(e[i], MaterialMap_cls))
				throw TypeError("Material.maps holds MaterialMap objects", l, c);
			Value t = fieldOf(e[i], "texture");
			if (isA(t, Texture_cls)) {
				auto to = objOf<Texture>(t, Texture_cls, l, c);
				m.maps[i].texture = *to->p;
				holder.held["map:" + std::to_string((uintptr_t)&m) + ":" + std::to_string(i)] = to;
			}
			Value col = fieldOf(e[i], "color");
			if (col.type != ValueType::NONE)
				m.maps[i].color = Color_in(col, "MaterialMap.color", l, c);
			Value val = fieldOf(e[i], "value");
			if (val.type != ValueType::NONE)
				m.maps[i].value = (float)num(val, "MaterialMap", "value", l, c);
		}
	}
	Value params = fieldOf(inst, "params");
	if (params.type == ValueType::LIST)
		numsInto(m.params, 4, params, "Material", "params", l, c);
}
static void freeMaterial(Material &m) { MemFree(m.maps); } // the shader and textures are objects of their own
Material *Material_ptr(const Value &v, int l, int c) {
	auto o = objOf<Material>(v, Material_cls, l, c);
	materialIn(v, *o, *holderOf(*o, o), l, c);
	return o->p;
}
void Material_out(const Value &inst) {
	auto o = objOf<Material>(inst, Material_cls, 0, 0);
	std::map<unsigned int, Value> t, s;
	// keep the objects the fields point at: only refresh plain values
	Material &m = *o->p;
	setField(inst, "params", floats(m.params, 4));
	Value maps = fieldOf(inst, "maps");
	if (maps.type != ValueType::LIST)
		materialFields(inst, m, t, s);
}
static Value materialObject(ObjP<Material> o, std::map<unsigned int, Value> &t, std::map<unsigned int, Value> &s) {
	Value v = wrap(Material_cls, o);
	materialFields(v, *o->p, t, s);
	materialIn(v, *o, *holderOf(*o, o), 0, 0); // records the held objects
	return v;
}
Value Material_new(const Material &x, const std::string &fn, int l, int c) {
	if (!x.maps)
		fail(fn, "Material", l, c);
	auto o = owned(x, freeMaterial);
	addWindow(*o);
	std::map<unsigned int, Value> t, s;
	return materialObject(o, t, s);
}
Value Material_default(const Material &x, int l, int c) { return Material_new(x, "LoadMaterialDefault", l, c); }
Value Material_view(Material *p, ResP parent) {
	auto o = borrowed(p, parent);
	std::map<unsigned int, Value> t, s;
	return materialObject(o, t, s);
}
Value Materials_new(Material *ms, int count, int, int) {
	std::vector<Value> out;
	std::map<unsigned int, Value> t, s;
	for (int i = 0; i < count; i++) {
		auto o = owned(ms[i], freeMaterial);
		addWindow(*o);
		out.push_back(materialObject(o, t, s));
	}
	MemFree(ms);
	return Value::List(out);
}

// ---- Model
static void unloadModel(Model &x) { UnloadModel(x); } // frees meshes and material maps, not shaders or textures
Model *Model_ptr(const Value &v, int l, int c) {
	auto o = objOf<Model>(v, Model_cls, l, c);
	Model &m = *o->p;
	Value t = fieldOf(v, "transform");
	if (t.type != ValueType::NONE)
		m.transform = Matrix_in(t, "Model.transform", l, c);
	Value mm = fieldOf(v, "mesh_material");
	if (mm.type == ValueType::LIST) {
		const auto &e = listOf(mm, "Model.meshMaterial", l, c);
		for (int i = 0; i < m.meshCount && i < (int)e.size(); i++) {
			int k = (int)num(e[i], "Model.meshMaterial", "", l, c);
			if (k < 0 || k >= m.materialCount)
				throw ValueError("Model.meshMaterial: material " + std::to_string(k) + " does not exist", l, c);
			m.meshMaterial[i] = k;
		}
	}
	Value mats = fieldOf(v, "materials");
	if (mats.type == ValueType::LIST)
		for (const auto &e : listOf(mats, "Model.materials", l, c))
			if (isA(e, Material_cls)) {
				auto mo = objOf<Material>(e, Material_cls, l, c);
				materialIn(e, *mo, *o, l, c);
			}
	return o->p;
}
void Model_out(const Value &inst) {
	auto o = objOf<Model>(inst, Model_cls, 0, 0);
	Model &m = *o->p;
	setField(inst, "transform", Matrix_out(m.transform));
	setField(inst, "mesh_count", I(m.meshCount));
	setField(inst, "material_count", I(m.materialCount));
	setField(inst, "mesh_material", m.meshMaterial ? ints(m.meshMaterial, m.meshCount) : Value::List());
	setField(inst, "bone_count", I(m.skeleton.boneCount));
	std::vector<Value> bones;
	for (unsigned int i = 0; m.skeleton.bones && i < m.skeleton.boneCount; i++)
		bones.push_back(BoneInfo_out(m.skeleton.bones[i]));
	setField(inst, "bones", Value::List(bones));
	// meshes and materials: rebuilt only when their number changed, so objects a program holds stay the same
	Value meshes = fieldOf(inst, "meshes");
	if (meshes.type != ValueType::LIST || (int)listOf(meshes, "", 0, 0).size() != m.meshCount) {
		std::vector<Value> xs;
		for (int i = 0; i < m.meshCount; i++)
			xs.push_back(Mesh_view(&m.meshes[i], o));
		setField(inst, "meshes", Value::List(xs));
	}
	Value mats = fieldOf(inst, "materials");
	if (mats.type != ValueType::LIST || (int)listOf(mats, "", 0, 0).size() != m.materialCount) {
		std::vector<Value> xs;
		std::map<unsigned int, Value> t, s;
		for (int i = 0; i < m.materialCount; i++) {
			auto mo = borrowed(&m.materials[i], o);
			xs.push_back(materialObject(mo, t, s));
		}
		setField(inst, "materials", Value::List(xs));
	}
}
Value Model_new(const Model &x, const std::string &fn, int l, int c) {
	if (x.meshCount <= 0 || !x.meshes) {
		if (x.meshes || x.materials)
			UnloadModel(x);
		fail(fn, "Model", l, c);
	}
	auto o = owned(x, unloadModel);
	addWindow(*o);
	Value v = wrap(Model_cls, o);
	Model_out(v);
	return v;
}
Value Model_view(Model *p, ResP parent) {
	Value v = wrap(Model_cls, borrowed(p, parent));
	Model_out(v);
	return v;
}
Value Model_newShared(const Model &m, const Value &meshArg, int l, int c) {
	auto mesh = objOf<Mesh>(meshArg, Mesh_cls, l, c);
	Value v = Model_new(m, "LoadModelFromMesh", l, c);
	auto mo = objOf<Model>(v, Model_cls, l, c);
	// the model owns the mesh data now: the Mesh object becomes a view of the model's mesh
	mesh->owned = false;
	mesh->p = &mo->p->meshes[0];
	mesh->deps.push_back(mo);
	return v;
}

// ---- ModelAnimation
struct AnimArray : Res {
	ModelAnimation *p;
	int n;
	~AnimArray() override { UnloadModelAnimations(p, n); }
};
ModelAnimation *ModelAnimation_ptr(const Value &v, int l, int c) { return objOf<ModelAnimation>(v, ModelAnimation_cls, l, c)->p; }
void ModelAnimation_out(const Value &inst) {
	ModelAnimation &a = *objOf<ModelAnimation>(inst, ModelAnimation_cls, 0, 0)->p;
	setField(inst, "name", Value::String(std::string(a.name, strnlen(a.name, sizeof a.name))));
	setField(inst, "bone_count", I(a.boneCount));
	setField(inst, "keyframe_count", I(a.keyframeCount));
}
Value ModelAnimation_new(const ModelAnimation &, const std::string &fn, int l, int c) { throw ValueError(fn + ": use LoadModelAnimations", l, c); }
Value ModelAnimation_view(ModelAnimation *p, ResP parent) {
	Value v = wrap(ModelAnimation_cls, borrowed(p, parent));
	ModelAnimation_out(v);
	return v;
}
Value Animations_new(ModelAnimation *as, int count, int, int) {
	auto arr = std::make_shared<AnimArray>();
	arr->p = as;
	arr->n = count;
	std::vector<Value> out;
	for (int i = 0; i < count; i++)
		out.push_back(ModelAnimation_view(&as[i], arr));
	return Value::List(out);
}

// ---- Wave
static void unloadWave(Wave &x) { UnloadWave(x); }
Wave *Wave_ptr(const Value &v, int l, int c) { return objOf<Wave>(v, Wave_cls, l, c)->p; }
void Wave_out(const Value &inst) {
	Wave &x = *objOf<Wave>(inst, Wave_cls, 0, 0)->p;
	setField(inst, "frame_count", I(x.frameCount));
	setField(inst, "sample_rate", I(x.sampleRate));
	setField(inst, "sample_size", I(x.sampleSize));
	setField(inst, "channels", I(x.channels));
}
Value Wave_new(const Wave &x, const std::string &fn, int l, int c) {
	if (!x.data)
		fail(fn, "Wave", l, c);
	Value v = wrap(Wave_cls, owned(x, unloadWave));
	Wave_out(v);
	return v;
}
Value Wave_view(Wave *p, ResP parent) {
	Value v = wrap(Wave_cls, borrowed(p, parent));
	Wave_out(v);
	return v;
}

// ---- AudioStream, Sound, Music
static void unloadStream(AudioStream &x) { UnloadAudioStream(x); }
AudioStream *AudioStream_ptr(const Value &v, int l, int c) { return objOf<AudioStream>(v, AudioStream_cls, l, c)->p; }
void AudioStream_out(const Value &inst) {
	AudioStream &x = *objOf<AudioStream>(inst, AudioStream_cls, 0, 0)->p;
	setField(inst, "sample_rate", I(x.sampleRate));
	setField(inst, "sample_size", I(x.sampleSize));
	setField(inst, "channels", I(x.channels));
}
Value AudioStream_new(const AudioStream &x, const std::string &fn, int l, int c) {
	if (!x.buffer)
		fail(fn, "AudioStream", l, c);
	auto o = owned(x, unloadStream);
	o->deps.push_back(audio(fn, l, c));
	Value v = wrap(AudioStream_cls, o);
	AudioStream_out(v);
	return v;
}
Value AudioStream_view(AudioStream *p, ResP parent) {
	Value v = wrap(AudioStream_cls, borrowed(p, parent));
	AudioStream_out(v);
	return v;
}
static void unloadSound(Sound &x) { UnloadSound(x); }
static void unloadAlias(Sound &x) { UnloadSoundAlias(x); }
Sound *Sound_ptr(const Value &v, int l, int c) { return objOf<Sound>(v, Sound_cls, l, c)->p; }
void Sound_out(const Value &inst) {
	auto o = objOf<Sound>(inst, Sound_cls, 0, 0);
	setField(inst, "frame_count", I(o->p->frameCount));
	if (fieldOf(inst, "stream").type == ValueType::NONE)
		setField(inst, "stream", AudioStream_view(&o->p->stream, o));
}
Value Sound_new(const Sound &x, const std::string &fn, int l, int c) {
	if (!x.stream.buffer)
		fail(fn, "Sound", l, c);
	auto o = owned(x, unloadSound);
	o->deps.push_back(audio(fn, l, c));
	Value v = wrap(Sound_cls, o);
	Sound_out(v);
	return v;
}
Value Sound_view(Sound *p, ResP parent) {
	Value v = wrap(Sound_cls, borrowed(p, parent));
	Sound_out(v);
	return v;
}
Value Sound_alias(const Sound &x, const Value &source, int l, int c) {
	if (!x.stream.buffer)
		fail("LoadSoundAlias", "Sound", l, c);
	auto o = owned(x, unloadAlias);
	o->deps.push_back(resOf(source, Sound_cls, l, c)); // the alias plays the source's data
	o->deps.push_back(audio("LoadSoundAlias", l, c));
	Value v = wrap(Sound_cls, o);
	Sound_out(v);
	return v;
}
static void unloadMusic(Music &x) { UnloadMusicStream(x); }
Music *Music_ptr(const Value &v, int l, int c) {
	auto o = objOf<Music>(v, Music_cls, l, c);
	Value lp = fieldOf(v, "looping");
	if (lp.type == ValueType::BOOL)
		o->p->looping = lp.asBool();
	return o->p;
}
void Music_out(const Value &inst) {
	auto o = objOf<Music>(inst, Music_cls, 0, 0);
	setField(inst, "frame_count", I(o->p->frameCount));
	setField(inst, "looping", Value::Bool(o->p->looping));
	setField(inst, "ctx_type", I(o->p->ctxType));
	if (fieldOf(inst, "stream").type == ValueType::NONE)
		setField(inst, "stream", AudioStream_view(&o->p->stream, o));
}
Value Music_new(const Music &x, const std::string &fn, int l, int c) {
	if (!x.ctxData)
		fail(fn, "Music", l, c);
	auto o = owned(x, unloadMusic);
	o->deps.push_back(audio(fn, l, c));
	Value v = wrap(Music_cls, o);
	Music_out(v);
	return v;
}
Value Music_view(Music *p, ResP parent) {
	Value v = wrap(Music_cls, borrowed(p, parent));
	Music_out(v);
	return v;
}

// ---- AutomationEventList
static void unloadEvents(AutomationEventList &x) { UnloadAutomationEventList(x); }
AutomationEventList *AutomationEventList_ptr(const Value &v, int l, int c) { return objOf<AutomationEventList>(v, AutomationEventList_cls, l, c)->p; }
void AutomationEventList_out(const Value &inst) {
	AutomationEventList &x = *objOf<AutomationEventList>(inst, AutomationEventList_cls, 0, 0)->p;
	setField(inst, "capacity", I(x.capacity));
	setField(inst, "count", I(x.count));
	std::vector<Value> ev;
	for (unsigned int i = 0; x.events && i < x.count; i++)
		ev.push_back(AutomationEvent_out(x.events[i]));
	setField(inst, "events", Value::List(ev));
}
Value AutomationEventList_new(const AutomationEventList &x, const std::string &fn, int l, int c) {
	if (!x.events)
		fail(fn, "AutomationEventList", l, c);
	Value v = wrap(AutomationEventList_cls, owned(x, unloadEvents));
	AutomationEventList_out(v);
	return v;
}
Value AutomationEventList_view(AutomationEventList *p, ResP parent) {
	Value v = wrap(AutomationEventList_cls, borrowed(p, parent));
	AutomationEventList_out(v);
	return v;
}

// ---- rlRenderBatch
static void unloadBatch(rlRenderBatch &x) { rlUnloadRenderBatch(x); }
rlRenderBatch *rlRenderBatch_ptr(const Value &v, int l, int c) { return objOf<rlRenderBatch>(v, rlRenderBatch_cls, l, c)->p; }
void rlRenderBatch_out(const Value &inst) {
	rlRenderBatch &x = *objOf<rlRenderBatch>(inst, rlRenderBatch_cls, 0, 0)->p;
	setField(inst, "buffer_count", I(x.bufferCount));
	setField(inst, "current_buffer", I(x.currentBuffer));
	setField(inst, "draw_counter", I(x.drawCounter));
	setField(inst, "current_depth", F(x.currentDepth));
}
Value rlRenderBatch_new(const rlRenderBatch &x, const std::string &fn, int l, int c) {
	if (!x.vertexBuffer)
		fail(fn, "rlRenderBatch", l, c);
	auto o = owned(x, unloadBatch);
	addWindow(*o);
	Value v = wrap(rlRenderBatch_cls, o);
	rlRenderBatch_out(v);
	return v;
}
Value rlRenderBatch_view(rlRenderBatch *p, ResP parent) {
	Value v = wrap(rlRenderBatch_cls, borrowed(p, parent));
	rlRenderBatch_out(v);
	return v;
}

// ---- GlyphInfo: a value whose image is an Image object
Value GlyphInfo_out(const GlyphInfo &g) {
	Value r = newObject(GlyphInfo_cls);
	setField(r, "value", I(g.value));
	setField(r, "offset_x", I(g.offsetX));
	setField(r, "offset_y", I(g.offsetY));
	setField(r, "advance_x", I(g.advanceX));
	setField(r, "image", g.image.data ? Image_new(ImageCopy(g.image), "GlyphInfo", 0, 0) : Value::None());
	return r;
}
GlyphInfo GlyphInfo_in(const Value &v, int l, int c) {
	if (!isA(v, GlyphInfo_cls))
		throw TypeError("Raylib: expected a GlyphInfo", l, c);
	GlyphInfo g;
	memset(&g, 0, sizeof g);
	g.value = (int)num(fieldOf(v, "value"), "GlyphInfo", "value", l, c);
	g.offsetX = (int)num(fieldOf(v, "offset_x"), "GlyphInfo", "offset_x", l, c);
	g.offsetY = (int)num(fieldOf(v, "offset_y"), "GlyphInfo", "offset_y", l, c);
	g.advanceX = (int)num(fieldOf(v, "advance_x"), "GlyphInfo", "advance_x", l, c);
	Value im = fieldOf(v, "image");
	if (isA(im, Image_cls))
		g.image = *Image_ptr(im, l, c);
	return g;
}

// ------------------------------------------------------------------------------------------- the classes
void registerResources(Module &m) {
	auto res = [&](Class *&slot, const char *name, const std::string &doc) -> Class & {
		Class &C = m.cls(name, doc);
		C.resource(releaseRes);
		slot = &C;
		addClass(&C);
		return C;
	};
	// the fields that always hold one type: the strict checker and native programs know it then (enum fields and objects are left out)
	auto fields = [](Class *C, const char *type, std::initializer_list<const char *> names) {
		for (const char *n : names) C->property(n, type, "");
	};
	res(Image_cls, "Image", "An image in CPU memory (fields width, height, mipmaps, format). Made by LoadImage, GenImage*, ImageCopy and the like; freed when the last reference goes.");
	fields(Image_cls, "int", {"width", "height", "mipmaps"});
	res(Texture_cls, "Texture", "An image in GPU memory (fields id, width, height, mipmaps, format). Needs a Window and keeps it open; unloaded when the last reference goes. Texture2D and TextureCubemap are the same class.");
	fields(Texture_cls, "int", {"id", "width", "height", "mipmaps"});
	res(RenderTexture_cls, "RenderTexture", "A framebuffer to draw into (fields id, texture, depth). RenderTexture2D is the same class.");
	fields(RenderTexture_cls, "int", {"id"});
	res(Font_cls, "Font", "A font (fields base_size, glyph_count, glyph_padding, texture, recs).");
	fields(Font_cls, "int", {"base_size", "glyph_count", "glyph_padding"});
	Class &ME = res(Mesh_cls, "Mesh", "Vertex data (fields vertex_count, triangle_count, bone_count, vao_id). Made by GenMesh* or Mesh({...}); read and change the arrays with get_array and set_array.");
	fields(Mesh_cls, "int", {"vertex_count", "triangle_count", "bone_count", "vao_id"});
	// a mesh built from y-- lists: raylib's arrays, allocated the way UnloadMesh frees them
	struct MeshArray {
		const char *name;
		int per;     // numbers per vertex (0: indices)
		int kind;    // 0 float, 1 byte, 2 unsigned short
	};
	static const MeshArray ARRAYS[] = {{"vertices", 3, 0}, {"texcoords", 2, 0}, {"texcoords2", 2, 0}, {"normals", 3, 0}, {"tangents", 4, 0},
	                                   {"colors", 4, 1}, {"indices", 0, 2}, {"bone_indices", 4, 1}, {"bone_weights", 4, 0}};
	auto slot = [](Mesh &me, int i) -> void ** {
		switch (i) {
		case 0: return (void **)&me.vertices;
		case 1: return (void **)&me.texcoords;
		case 2: return (void **)&me.texcoords2;
		case 3: return (void **)&me.normals;
		case 4: return (void **)&me.tangents;
		case 5: return (void **)&me.colors;
		case 6: return (void **)&me.indices;
		case 7: return (void **)&me.boneIndices;
		default: return (void **)&me.boneWeights;
		}
	};
	auto arrayIndex = [](const std::string &n, int l, int c) {
		for (int i = 0; i < 9; i++)
			if (n == ARRAYS[i].name)
				return i;
		throw ValueError("Mesh: unknown array '" + n + "' (vertices, texcoords, texcoords2, normals, tangents, colors, indices, bone_indices, bone_weights)", l, c);
	};
	auto count = [](const Mesh &me, int i) -> size_t { return ARRAYS[i].per ? (size_t)me.vertexCount * ARRAYS[i].per : (size_t)me.triangleCount * 3; };
	// writes list v into array i of me (allocating it when missing)
	auto fill = [slot, count](Mesh &me, int i, const Value &v, int l, int c) {
		const auto &e = listOf(v, ARRAYS[i].name, l, c);
		size_t n = count(me, i);
		if (e.size() != n)
			throw ValueError(std::string("Mesh.") + ARRAYS[i].name + " needs " + std::to_string(n) + " numbers, " + std::to_string(e.size()) + " given", l, c);
		size_t size = ARRAYS[i].kind == 0 ? 4 : ARRAYS[i].kind == 1 ? 1 : 2;
		void **p = slot(me, i);
		if (!*p)
			*p = MemAlloc((unsigned int)(n * size));
		for (size_t k = 0; k < n; k++) {
			double x = num(e[k], "Mesh", ARRAYS[i].name, l, c);
			if (ARRAYS[i].kind == 0)
				((float *)*p)[k] = (float)x;
			else if (ARRAYS[i].kind == 1) {
				if (x < 0 || x > 255)
					throw ValueError(std::string("Mesh.") + ARRAYS[i].name + " holds ints from 0 to 255", l, c);
				((unsigned char *)*p)[k] = (unsigned char)x;
			} else {
				if (x < 0 || x >= me.vertexCount)
					throw ValueError("Mesh.indices: an index is not a vertex", l, c);
				((unsigned short *)*p)[k] = (unsigned short)x;
			}
		}
	};
	ME.ctor({{"arrays", "dict"}}, "A mesh in CPU memory from lists: \"vertices\" (3 floats per vertex, required), \"texcoords\", \"texcoords2\" (2), \"normals\" (3), \"tangents\" (4), \"colors\" (4 bytes), \"indices\" (3 vertex numbers per triangle), \"bone_indices\" (4 bytes), \"bone_weights\" (4 floats). Call UploadMesh to draw it.", [fill, arrayIndex](Args &a) -> void * {
		std::map<std::string, Value> kv;
		for (const auto &e : static_cast<DictObject *>(a.v(0).ref.get())->items)
			kv[e.first.type == ValueType::STRING ? e.first.asString() : ""] = e.second;
		if (!kv.count("vertices"))
			throw ValueError("Mesh: \"vertices\" is required", a.line, a.col);
		size_t nv = listOf(kv["vertices"], "vertices", a.line, a.col).size();
		if (nv == 0 || nv % 3 || nv / 3 > 65535)
			throw ValueError("Mesh: \"vertices\" needs 3 floats per vertex (at most 65535 vertices)", a.line, a.col);
		Mesh me;
		memset(&me, 0, sizeof me);
		me.vertexCount = (int)(nv / 3);
		if (kv.count("indices")) {
			size_t ni = listOf(kv["indices"], "indices", a.line, a.col).size();
			if (ni == 0 || ni % 3)
				throw ValueError("Mesh: \"indices\" needs 3 per triangle", a.line, a.col);
			me.triangleCount = (int)(ni / 3);
		} else
			me.triangleCount = me.vertexCount / 3;
		auto o = std::make_shared<Obj<Mesh>>();
		o->owned = true;
		o->fin = unloadMesh;
		o->own = me;
		for (auto &p : kv)
			fill(o->own, arrayIndex(p.first, a.line, a.col), p.second, a.line, a.col); // o frees what was filled on an error
		setField(a.all[0], "vertex_count", Value::Int(me.vertexCount));
		setField(a.all[0], "triangle_count", Value::Int(me.triangleCount));
		setField(a.all[0], "bone_count", Value::Int(0));
		setField(a.all[0], "vao_id", Value::Int(0));
		return new ResP(o);
	});
	ME.method("get_array", {{"name", "str"}}, "list", "A copy of one array of the mesh (CPU side): floats, or ints for colors, indices and bone_indices; an empty list when the mesh has none.", [slot, count, arrayIndex](Args &a) {
		Mesh &me = *Mesh_ptr(a.all[0], a.line, a.col);
		int i = arrayIndex(a.s(0), a.line, a.col);
		void *p = *slot(me, i);
		std::vector<Value> out;
		size_t n = p ? count(me, i) : 0;
		for (size_t k = 0; k < n; k++) {
			if (ARRAYS[i].kind == 0)
				out.push_back(Value::Float(((float *)p)[k]));
			else if (ARRAYS[i].kind == 1)
				out.push_back(Value::Int(((unsigned char *)p)[k]));
			else
				out.push_back(Value::Int(((unsigned short *)p)[k]));
		}
		return Value::List(out);
	});
	ME.method("set_array", {{"name", "str"}, {"values", "list"}}, "None", "Replace one array (CPU side), same length as the mesh needs. For a mesh on the GPU, send it with UpdateMeshBuffer too.", [fill, arrayIndex](Args &a) {
		Mesh &me = *Mesh_ptr(a.all[0], a.line, a.col);
		fill(me, arrayIndex(a.s(0), a.line, a.col), a.v(1), a.line, a.col);
		return Value::None();
	});
	res(Shader_cls, "Shader", "A shader program (fields id, locs). Setting an element of locs takes effect at the next call that uses the shader.");
	fields(Shader_cls, "int", {"id"});
	res(Material_cls, "Material", "A shader with texture maps (fields shader, maps: a list of MaterialMap, params). Changes to the fields take effect at the next call that uses the material or its model.");
	res(Model_cls, "Model", "Meshes with materials (fields transform, mesh_count, material_count, meshes, materials, mesh_material, bone_count, bones). Set transform, meshMaterial or a material's shader and maps directly; textures and shaders stay alive while the model uses them.");
	fields(Model_cls, "int", {"mesh_count", "material_count", "bone_count"});
	res(ModelAnimation_cls, "ModelAnimation", "One animation of a model file (fields name, bone_count, keyframe_count), from LoadModelAnimations.");
	fields(ModelAnimation_cls, "int", {"bone_count", "keyframe_count"});
	fields(ModelAnimation_cls, "str", {"name"});
	res(Wave_cls, "Wave", "Audio samples in CPU memory (fields frame_count, sample_rate, sample_size, channels).");
	fields(Wave_cls, "int", {"frame_count", "sample_rate", "sample_size", "channels"});
	res(Sound_cls, "Sound", "A sound loaded into the audio device (fields frame_count, stream). Opens the audio device and keeps it open.");
	fields(Sound_cls, "int", {"frame_count"});
	res(Music_cls, "Music", "Streamed music (fields frame_count, looping, ctx_type, stream). Set looping directly. Opens the audio device and keeps it open.");
	fields(Music_cls, "int", {"frame_count", "ctx_type"});
	fields(Music_cls, "bool", {"looping"});
	res(AudioStream_cls, "AudioStream", "A raw stream fed with UpdateAudioStream (fields sample_rate, sample_size, channels). Opens the audio device and keeps it open.");
	fields(AudioStream_cls, "int", {"sample_rate", "sample_size", "channels"});
	res(AutomationEventList_cls, "AutomationEventList", "Recorded input events (fields capacity, count, events), refreshed whenever the list is passed to a function.");
	fields(AutomationEventList_cls, "int", {"capacity", "count"});
	res(rlRenderBatch_cls, "rlRenderBatch", "An rlgl render batch (fields buffer_count, current_buffer, draw_counter, current_depth).");
	fields(rlRenderBatch_cls, "int", {"buffer_count", "current_buffer", "draw_counter"});
	fields(rlRenderBatch_cls, "float", {"current_depth"});

	Class &W = res(Window_cls, "Window", "The window and its OpenGL context. Create one before drawing or loading anything for the GPU; it closes when this object and every GPU object (texture, shader, model, ...) are gone. Set flags with SetConfigFlags before creating it.");
	W.ctor({{"width", "int"}, {"height", "int"}, {"title", "str"}}, "Open the window (InitWindow). Only one window can be open.", [](Args &a) -> void * {
		if (window())
			throw ValueError("Raylib.Window: a window is open already", a.line, a.col);
		InitWindow((int)a.i(0), (int)a.i(1), a.s(2).c_str());
		if (!IsWindowReady()) {
			throw IOError("Raylib.Window: the window could not be opened (is there a display?)", a.line, a.col);
		}
		auto w = std::make_shared<WindowToken>();
		gWindow = w;
		auto r = std::make_shared<Res>();
		r->deps.push_back(w);
		return new ResP(r);
	});
	Class &A = res(AudioDevice_cls, "AudioDevice", "Keeps the audio device open while it lives. Optional: every Sound, Music and AudioStream opens the device itself.");
	A.ctor({}, "Open the audio device (InitAudioDevice) if it is not open.", [](Args &a) -> void * {
		auto r = std::make_shared<Res>();
		r->deps.push_back(audio("Raylib.AudioDevice", a.line, a.col));
		return new ResP(r);
	});

	Class &G = m.cls("GlyphInfo", "A glyph: value (codepoint), offsetX, offsetY, advanceX, image (an Image or None).");
	GlyphInfo_cls = &G;
	fields(&G, "int", {"value", "offset_x", "offset_y", "advance_x"});
	addClass(&G);
	G.ctor({{"value?", "int"}, {"offsetX?", "int"}, {"offsetY?", "int"}, {"advanceX?", "int"}, {"image?", "Image"}}, "Every field is optional.", [](Args &a) -> void * {
		const char *names[] = {"value", "offset_x", "offset_y", "advance_x"};
		for (int i = 0; i < 4; i++)
			setField(a.all[0], names[i], Value::Int(a.has(i) ? a.i(i) : 0));
		setField(a.all[0], "image", a.has(4) ? a.v(4) : Value::None());
		return nullptr;
	});
	Class &MM = m.cls("MaterialMap", "One map of a Material: texture (a Texture), color (a Color), value (a float).");
	MaterialMap_cls = &MM;
	fields(&MM, "float", {"value"});
	addClass(&MM);
	MM.ctor({{"texture?", "Texture"}, {"color?", "Color | list"}, {"value?", "float"}}, "Every field is optional.", [](Args &a) -> void * {
		setField(a.all[0], "texture", a.has(0) ? a.v(0) : Value::None());
		setField(a.all[0], "color", a.has(1) ? Color_out(Color_in(a.v(1), "color", a.line, a.col)) : Color_out(WHITE));
		setField(a.all[0], "value", Value::Float(a.has(2) ? a.f(2) : 0.0));
		return nullptr;
	});
}
} // namespace yray
