// Runtime shared by the generated bindings (src_gen/) and the hand-written parts (src/).
//
// Two kinds of raylib structs:
//  - value structs (Vector2, Color, Rectangle, Camera3D, ...) are y-- objects with plain fields. They are shared like
//    every y-- object, so a function that takes a pointer to one (UpdateCamera(&camera)) changes the object in place.
//  - resources (Image, Texture, Font, Mesh, Model, Sound, ...) are y-- objects that own the raylib struct. The struct
//    is unloaded when the last reference goes. Their public fields are mirrored as y-- fields: refreshed after every
//    call that may change them, and read back before a call for the fields a program may set (Model.transform,
//    Material.shader and maps, Shader.locs, Music.looping, ...).
//
// Global state follows the objects: a Window object opens the window; every GPU resource keeps the window open, so it
// closes after the last texture, shader or model. The audio device opens with the first Sound, Music or AudioStream
// (or an AudioDevice object) and closes after the last.
#pragma once
#include "ymmlib.hpp"
#include "raylib.h"
#include "raymath.h"
#include "rlgl.h"
#ifndef MAX_MATERIAL_MAPS
#define MAX_MATERIAL_MAPS 12 // raylib config.h; raylib.h does not export it
#endif
#include <map>
#include <memory>

namespace yray {
using namespace ymmlib;

// ------------------------------------------------------------------------------------------------- values
// what: the argument or struct, field: the field name or "" (messages are built only on error)
double num(const Value &v, const char *what, const char *field, int l, int c);
unsigned char byteOf(const Value &v, const char *what, const char *field, int l, int c);
bool truth(const Value &v, const char *what, const char *field, int l, int c);
void textInto(char *dst, int n, const Value &v, const char *what, const char *field, int l, int c);
void numsInto(float *dst, int n, const Value &v, const char *what, const char *field, int l, int c);
void numsInto(int *dst, int n, const Value &v, const char *what, const char *field, int l, int c);
Value fieldOf(const Value &inst, const char *name);
void setField(const Value &inst, const char *name, const Value &v);
Value newObject(Class *cls);
bool isA(const Value &v, Class *cls);
const std::vector<Value> &listOf(const Value &v, const char *what, int l, int c);
Value floats(const float *p, size_t n);
Value ints(const int *p, size_t n);
std::vector<float> floatsOf(const Value &v, const char *what, int l, int c);
std::vector<int> intsOf(const Value &v, const char *what, int l, int c);
std::string bytesArg(const Value &v, const char *what, int l, int c); // list[int] or str
Value strings(char **p, int n);
// a reference argument (@x) or a plain value: read it, and write the result back when it is a reference
Value deref(const Value &v);
void writeBack(const Value &v, const Value &result);

// ------------------------------------------------------------------------------------------- resources
struct Res {
	std::vector<std::shared_ptr<void>> deps;           // what must outlive this (the window, the parent)
	std::map<std::string, std::shared_ptr<void>> held; // resources this one points at, by slot (a material's shader)
	Res *holder = nullptr; // a view keeps its held objects in the owner of the data (a model's material: the model)
	virtual ~Res() {}
};
template <class T> struct Obj : Res {
	T own{};
	T *p = &own;           // a view points into its parent's struct
	bool owned = false;    // false for views and for raylib's defaults
	void (*fin)(T &) = nullptr;
	~Obj() override {
		if (owned && fin)
			fin(*p);
	}
};
using ResP = std::shared_ptr<Res>;
template <class T> using ObjP = std::shared_ptr<Obj<T>>;
inline void releaseRes(void *p) { delete static_cast<ResP *>(p); }
ResP resOf(const Value &v, Class *cls, int l, int c);
void fileMustExist(const std::string &fn, const std::string &path, int l, int c);
template <class T> ObjP<T> objOf(const Value &v, Class *cls, int l, int c) {
	auto o = std::dynamic_pointer_cast<Obj<T>>(resOf(v, cls, l, c));
	if (!o)
		throw TypeError("Raylib: expected a " + cls->name(), l, c);
	return o;
}
Value wrap(Class *cls, ResP r);

// global state
struct WindowToken {
	~WindowToken();
};
struct AudioToken {
	AudioToken();
	~AudioToken();
};
std::shared_ptr<WindowToken> window();                      // the open window, or nullptr
std::shared_ptr<WindowToken> needWindow(const std::string &fn, int l, int c); // raises when no window is open
std::shared_ptr<AudioToken> audio(const std::string &fn, int l, int c);     // opens the device when needed
std::shared_ptr<AudioToken> audioIfOpen();
void hold(const std::string &slot, std::shared_ptr<void> p); // global holds (SetShapesTexture, GuiSetFont, ...)

// one block per resource kind: the class, a reference to the struct (after reading settable fields back), a new
// owned object, a view into a parent, and the refresh of the mirrored fields
#define YRAY_RESOURCE(T)                                                         \
	extern Class *T##_cls;                                                       \
	T *T##_ptr(const Value &v, int l, int c);                                    \
	Value T##_new(const T &x, const std::string &fn, int l, int c);              \
	Value T##_view(T *p, ResP parent);                                           \
	void T##_out(const Value &inst);
YRAY_RESOURCE(Image)
YRAY_RESOURCE(Texture)
YRAY_RESOURCE(RenderTexture)
YRAY_RESOURCE(Font)
YRAY_RESOURCE(Mesh)
YRAY_RESOURCE(Shader)
YRAY_RESOURCE(Material)
YRAY_RESOURCE(Model)
YRAY_RESOURCE(ModelAnimation)
YRAY_RESOURCE(Wave)
YRAY_RESOURCE(Sound)
YRAY_RESOURCE(Music)
YRAY_RESOURCE(AudioStream)
YRAY_RESOURCE(AutomationEventList)
YRAY_RESOURCE(rlRenderBatch)
#undef YRAY_RESOURCE
Value Sound_alias(const Sound &x, const Value &source, int l, int c); // LoadSoundAlias: shares the source's data
Value Model_newShared(const Model &m, const Value &meshArg, int l, int c); // LoadModelFromMesh: the model takes the mesh
Value Font_default(); // GetFontDefault: raylib's own font, never unloaded
Value Texture_borrow(const Texture &t); // a texture we do not own (raylib's default, the shapes texture)
Value Material_default(const Material &m, int l, int c);
Value Materials_new(Material *ms, int count, int l, int c);           // LoadMaterials
Value Animations_new(ModelAnimation *as, int count, int l, int c);   // LoadModelAnimations
ResP resHandle(const Value &v, Class *cls, int l, int c);

// value structs (generated in src_gen/structs.cpp)
#define YRAY_VALUE(T)                                                            \
	extern Class *T##_cls;                                                       \
	T T##_in(const Value &v, const char *what, int l, int c);             \
	Value T##_out(const T &x);                                                   \
	void T##_back(const Value &inst, const T &x);
YRAY_VALUE(Vector2)
YRAY_VALUE(Vector3)
YRAY_VALUE(Vector4)
YRAY_VALUE(Quaternion)
YRAY_VALUE(Matrix)
YRAY_VALUE(Color)
YRAY_VALUE(Rectangle)
YRAY_VALUE(NPatchInfo)
YRAY_VALUE(Camera3D)
YRAY_VALUE(Camera2D)
YRAY_VALUE(Ray)
YRAY_VALUE(RayCollision)
YRAY_VALUE(BoundingBox)
YRAY_VALUE(Transform)
YRAY_VALUE(BoneInfo)
YRAY_VALUE(VrDeviceInfo)
YRAY_VALUE(VrStereoConfig)
YRAY_VALUE(AutomationEvent)
#undef YRAY_VALUE

extern Class *GlyphInfo_cls, *MaterialMap_cls, *Window_cls, *AudioDevice_cls;
Value GlyphInfo_out(const GlyphInfo &g); // the image is copied into an Image object
GlyphInfo GlyphInfo_in(const Value &v, int l, int c); // the image stays owned by its Image object
// where each C function lives in the y-- API (generated from gen/objects.py into src_gen/map.cpp)
struct MapEntry {
	const char *kind;  // "method", "static", "ctor", "canvas", "module"
	const char *owner; // class name
	const char *name;  // y-- name
	int self;          // method: the C parameter that is the object (-1: none)
};
const std::unordered_map<std::string, MapEntry> &apiMap();
// registers a C function (parameters in C order) where the map puts it
void bindAs(Module &m, const std::string &cname, std::vector<Param> params, const std::string &ret, const std::string &doc, Impl impl);
void addClass(Class *c);
Class *classNamed(const std::string &name);
void registerObjects(Module &m); // Window, Keyboard, Mouse, Gamepad, Touch, Gesture, Monitor, Rlgl, Gui, AudioDevice
void registerStructs(Module &m);
void registerResources(Module &m);
void registerGenerated(Module &m);
void registerSpecial(Module &m);
} // namespace yray
