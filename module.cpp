// Raylib for y--: raylib 6.2 with raymath, rlgl and raygui 5.0, in one module with raylib's own names.
#include "src/rt.hpp"
#include <cstdio>

namespace yray {
void registerConstants(Module &m);
void registerGenerated0(Module &m);
void registerGenerated1(Module &m);
void registerGenerated2(Module &m);
void registerGenerated3(Module &m);

static std::string fmt(double x) {
	char b[32];
	snprintf(b, sizeof b, "%g", x);
	return b;
}
// raymath as operators: + - * / and unary minus on vectors, * on matrices, and readable printing
template <class V> static void vectorOps(Class &C, const char *name, V (*in)(const Value &, const char *, int, int), Value (*out)(const V &),
                                         V (*add)(V, V), V (*sub)(V, V), V (*mul)(V, V), V (*div)(V, V), V (*scale)(V, float), V (*neg)(V)) {
	auto both = [=](Args &a, V (*op)(V, V), V (*sc)(V, float), bool divide) -> Value {
		V x = in(a.all[0], name, a.line, a.col);
		const Value &o = a.v(0);
		if (o.type == ValueType::INT || o.type == ValueType::FLOAT) {
			float k = (float)num(o, name, "", a.line, a.col);
			if (!sc)
				throw TypeError(std::string(name) + ": cannot add a number to a vector", a.line, a.col);
			if (divide && k == 0)
				throw DivisionByZeroError(std::string(name) + ": division by zero", a.line, a.col);
			return out(sc(x, divide ? 1.0f / k : k));
		}
		return out(op(x, in(o, name, a.line, a.col)));
	};
	C.method("__plus__", {{"other", "any"}}, name, "Component-wise sum.", [=](Args &a) { return both(a, add, nullptr, false); });
	C.method("__minus__", {{"other", "any"}}, name, "Component-wise difference.", [=](Args &a) { return both(a, sub, nullptr, false); });
	C.method("__times__", {{"other", "any"}}, name, "Times a number (scale) or a vector (component-wise).", [=](Args &a) { return both(a, mul, scale, false); });
	C.method("__divide__", {{"other", "any"}}, name, "Divided by a number or a vector (component-wise).", [=](Args &a) { return both(a, div, scale, true); });
	C.method("__negative__", {}, name, "The negated vector.", [=](Args &a) { return out(neg(in(a.all[0], name, a.line, a.col))); });
}
static Vector4 v4add(Vector4 a, Vector4 b) { return Vector4Add(a, b); }
static Vector4 v4sub(Vector4 a, Vector4 b) { return Vector4Subtract(a, b); }
static Vector4 v4mul(Vector4 a, Vector4 b) { return Vector4Multiply(a, b); }
static Vector4 v4div(Vector4 a, Vector4 b) { return Vector4Divide(a, b); }
static Vector4 v4scale(Vector4 a, float k) { return Vector4Scale(a, k); }
static Vector4 v4neg(Vector4 a) { return Vector4Negate(a); }
static void printers(Module &) {
	Vector2_cls->method("__to_string__", {}, "str", "Vector2(x, y)", [](Args &a) { Vector2 v = Vector2_in(a.all[0], "Vector2", a.line, a.col); return Value::String("Vector2(" + fmt(v.x) + ", " + fmt(v.y) + ")"); });
	Vector3_cls->method("__to_string__", {}, "str", "Vector3(x, y, z)", [](Args &a) { Vector3 v = Vector3_in(a.all[0], "Vector3", a.line, a.col); return Value::String("Vector3(" + fmt(v.x) + ", " + fmt(v.y) + ", " + fmt(v.z) + ")"); });
	Vector4_cls->method("__to_string__", {}, "str", "Vector4(x, y, z, w)", [](Args &a) { Vector4 v = Vector4_in(a.all[0], "Vector4", a.line, a.col); return Value::String("Vector4(" + fmt(v.x) + ", " + fmt(v.y) + ", " + fmt(v.z) + ", " + fmt(v.w) + ")"); });
	Color_cls->method("__to_string__", {}, "str", "Color(r, g, b, a)", [](Args &a) { Color v = Color_in(a.all[0], "Color", a.line, a.col); return Value::String("Color(" + std::to_string(v.r) + ", " + std::to_string(v.g) + ", " + std::to_string(v.b) + ", " + std::to_string(v.a) + ")"); });
	Rectangle_cls->method("__to_string__", {}, "str", "Rectangle(x, y, width, height)", [](Args &a) { Rectangle v = Rectangle_in(a.all[0], "Rectangle", a.line, a.col); return Value::String("Rectangle(" + fmt(v.x) + ", " + fmt(v.y) + ", " + fmt(v.width) + ", " + fmt(v.height) + ")"); });
	Matrix_cls->method("__to_string__", {}, "str", "Matrix rows", [](Args &a) {
		float16 f = MatrixToFloatV(Matrix_in(a.all[0], "Matrix", a.line, a.col));
		std::string s = "Matrix(";
		for (int r = 0; r < 4; r++) {
			s += r ? "; " : "";
			for (int c = 0; c < 4; c++)
				s += (c ? " " : "") + fmt(f.v[c * 4 + r]);
		}
		return Value::String(s + ")");
	});
	Matrix_cls->method("__times__", {{"other", "Matrix | list"}}, "Matrix", "Matrix product (MatrixMultiply(self, other)).", [](Args &a) { return Matrix_out(MatrixMultiply(Matrix_in(a.all[0], "Matrix", a.line, a.col), Matrix_in(a.v(0), "other", a.line, a.col))); });
}
// === compares two value objects field by field (a vector or list of the same numbers counts as equal)
template <class T> static void eq(Class *c, T (*in)(const Value &, const char *, int, int)) {
	c->method("__equals__", {{"other", "any"}}, "bool", "Equal field by field.", [c, in](Args &a) {
		const Value &o = a.v(0);
		if (!(isA(o, c) || o.type == ValueType::LIST || o.type == ValueType::VECTOR || o.type == ValueType::TUPLE))
			return Value::Bool(false);
		try {
			T x = in(a.all[0], c->name().c_str(), a.line, a.col), y = in(o, c->name().c_str(), a.line, a.col);
			return Value::Bool(memcmp(&x, &y, sizeof x) == 0);
		} catch (...) {
			return Value::Bool(false);
		}
	});
}
static void quaternionOps() {
	Class *Q = Quaternion_cls;
	auto in = [](Args &a, const Value &v) { return Quaternion_in(v, "Quaternion", a.line, a.col); };
	Q->method("__plus__", {{"other", "Quaternion | Vector4 | vector | list | float"}}, "Quaternion", "Component-wise sum (or plus a number).", [in](Args &a) {
		Quaternion q = in(a, a.all[0]);
		const Value &o = a.v(0);
		return Quaternion_out(o.type == ValueType::INT || o.type == ValueType::FLOAT ? QuaternionAddValue(q, (float)num(o, "Quaternion", "", a.line, a.col)) : QuaternionAdd(q, in(a, o)));
	});
	Q->method("__minus__", {{"other", "Quaternion | Vector4 | vector | list | float"}}, "Quaternion", "Component-wise difference (or minus a number).", [in](Args &a) {
		Quaternion q = in(a, a.all[0]);
		const Value &o = a.v(0);
		return Quaternion_out(o.type == ValueType::INT || o.type == ValueType::FLOAT ? QuaternionSubtractValue(q, (float)num(o, "Quaternion", "", a.line, a.col)) : QuaternionSubtract(q, in(a, o)));
	});
	Q->method("__times__", {{"other", "Quaternion | Vector4 | vector | list | float"}}, "Quaternion", "The Hamilton product with another quaternion (rotations combined), or scaled by a number.", [in](Args &a) {
		Quaternion q = in(a, a.all[0]);
		const Value &o = a.v(0);
		return Quaternion_out(o.type == ValueType::INT || o.type == ValueType::FLOAT ? QuaternionScale(q, (float)num(o, "Quaternion", "", a.line, a.col)) : QuaternionMultiply(q, in(a, o)));
	});
	Q->method("__negative__", {}, "Quaternion", "The inverse rotation.", [in](Args &a) { return Quaternion_out(QuaternionInvert(in(a, a.all[0]))); });
	Q->method("__to_string__", {}, "str", "Quaternion(x, y, z, w)", [in](Args &a) {
		Quaternion q = in(a, a.all[0]);
		return Value::String("Quaternion(" + fmt(q.x) + ", " + fmt(q.y) + ", " + fmt(q.z) + ", " + fmt(q.w) + ")");
	});
}
static void equality(Module &) {
	quaternionOps();
	eq(Vector2_cls, Vector2_in);
	eq(Vector3_cls, Vector3_in);
	eq(Vector4_cls, Vector4_in);
	eq(Quaternion_cls, Quaternion_in);
	eq(Matrix_cls, Matrix_in);
	eq(Color_cls, Color_in);
	eq(Rectangle_cls, Rectangle_in);
}
} // namespace yray

extern "C" void YlangLoadModule(std::shared_ptr<Env> env, const std::vector<std::string> &symbols) {
	using namespace yray;
	ymmlib::Module m(env, symbols, "Raylib", "raylib 6.2 for y--, with raymath, rlgl and raygui 5.0, under raylib's own names. Structs like Vector2 and Color are objects with fields; resources like Texture and Sound are objects that unload themselves when the last reference goes. A Window object opens the window and every GPU object keeps it open; the audio device opens with the first audio object.");
	registerStructs(m);
	registerResources(m);
	registerObjects(m);
	registerConstants(m);
	registerGenerated0(m);
	registerGenerated1(m);
	registerGenerated2(m);
	registerGenerated3(m);
	registerSpecial(m);
	vectorOps<Vector2>(*Vector2_cls, "Vector2", Vector2_in, Vector2_out, Vector2Add, Vector2Subtract, Vector2Multiply, Vector2Divide, Vector2Scale, Vector2Negate);
	vectorOps<Vector3>(*Vector3_cls, "Vector3", Vector3_in, Vector3_out, Vector3Add, Vector3Subtract, Vector3Multiply, Vector3Divide, Vector3Scale, Vector3Negate);
	vectorOps<Vector4>(*Vector4_cls, "Vector4", Vector4_in, Vector4_out, v4add, v4sub, v4mul, v4div, v4scale, v4neg);
	equality(m);
	printers(m);
	// the C aliases: the same classes under raylib's other names
	auto alias = [&](const char *name, Class *cls, const char *doc) {
		Value v;
		v.type = ValueType::CLASS;
		v.ref = cls->klass;
		m.value(name, v, "class", doc);
	};
	alias("Texture2D", Texture_cls, "Texture2D is Texture");
	alias("TextureCubemap", Texture_cls, "TextureCubemap is Texture");
	alias("RenderTexture2D", RenderTexture_cls, "RenderTexture2D is RenderTexture");
	alias("Camera", Camera3D_cls, "Camera is Camera3D");
	m.finish();
}
