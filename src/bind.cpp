// Puts every binding where the y-- API wants it: a method of an object, a static function of a class, a constructor,
// a drawing method of the Window and of RenderTexture objects, or a module function (map in src_gen/map.cpp).
#include "rt.hpp"

namespace yray {
static std::map<std::string, Class *> &classes() {
	static auto *m = new std::map<std::string, Class *>();
	return *m;
}
void addClass(Class *c) { classes()[c->name()] = c; }
Class *classNamed(const std::string &name) {
	auto it = classes().find(name);
	if (it == classes().end())
		throw std::runtime_error("Raylib: no class " + name + " for the API map");
	return it->second;
}

// the render texture being drawn into (BeginTextureMode), or none: drawing methods check that they draw where asked
static Res *activeTarget = nullptr;
static void canvasGuard(Args &a, bool onTexture) {
	if (onTexture) {
		Res *me = resHandle(a.all[0], RenderTexture_cls, a.line, a.col).get();
		if (activeTarget != me)
			throw ValueError("Raylib: call begin() on this RenderTexture before drawing on it", a.line, a.col);
	} else if (activeTarget)
		throw ValueError("Raylib: a RenderTexture is being drawn into: call its end() before drawing on the window", a.line, a.col);
}
// a constructor from a loader: the object the loader made gives its resource and fields to the new object
static void *adopt(const Value &made, Args &a, Class *c) {
	if (made.type != ValueType::INSTANCE)
		throw IOError(c->name() + ": nothing was made", a.line, a.col);
	for (const auto &kv : static_cast<InstanceObject *>(made.ref.get())->fields)
		if (kv.first != " handle")
			setField(a.all[0], kv.first.c_str(), kv.second);
	return new ResP(resHandle(made, c, a.line, a.col));
}
static std::vector<Value> userArgs(Args &a) {
	std::vector<Value> v;
	v.reserve(a.size() + 1);
	for (size_t i = 0; i < a.size(); i++)
		v.push_back(a.v(i));
	return v;
}

// C parameter names in snake_case: centerX -> center_x, aBpp -> a_bpp, HTTPServer -> http_server, Rmask -> rmask
static std::string snakeName(const std::string &n) {
	auto up = [](char c) { return c >= 'A' && c <= 'Z'; };
	auto lowOrDigit = [](char c) { return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9'); };
	std::string o;
	size_t i = 0;
	while (i < n.size() && (n[i] == '*' || n[i] == '@')) o += n[i++];
	size_t start = i;
	for (; i < n.size(); i++) {
		char c = n[i];
		if (!up(c)) { o += c; continue; }
		size_t run = 0; // capitals right before this one
		for (size_t k = i; k > start && up(n[k - 1]); k--) run++;
		bool nextLow = i + 1 < n.size() && n[i + 1] >= 'a' && n[i + 1] <= 'z';
		if (i > start && (lowOrDigit(n[i - 1]) || (run >= 2 && nextLow))) o += '_';
		o += (char)(c - 'A' + 'a');
	}
	return o;
}
static std::vector<Param> snakeParams(std::vector<Param> ps) {
	for (auto &p : ps) p.name = snakeName(p.name);
	return ps;
}

void bindAs(Module &m, const std::string &cname, std::vector<Param> params, const std::string &ret, const std::string &doc, Impl impl) {
	params = snakeParams(params);
	auto it = apiMap().find(cname);
	if (it == apiMap().end()) {
		m.fn(cname, params, ret, doc, impl);
		return;
	}
	const MapEntry &e = it->second;
	std::string kind = e.kind, d = doc + " [raylib: " + cname + "]";
	if (kind == "module")
		m.fn(e.name, params, ret, d, impl);
	else if (kind == "static")
		classNamed(e.owner)->staticFn(e.name, params, ret, d, impl);
	else if (kind == "method") {
		Class *c = classNamed(e.owner);
		int s = e.self;
		std::vector<Param> ps = params;
		if (s >= 0 && s < (int)ps.size())
			ps.erase(ps.begin() + s);
		bool indexed = std::string(e.owner) == "Gamepad" || std::string(e.owner) == "Monitor";
		bool begin = cname == "BeginTextureMode", end = cname == "EndTextureMode";
		c->method(e.name, ps, ret, d, [impl, s, indexed, begin, end](Args &a) {
			std::vector<Value> v = userArgs(a);
			if (s >= 0)
				v.insert(v.begin() + std::min((size_t)s, v.size()), indexed ? fieldOf(a.all[0], "index") : a.all[0]);
			Args b{v, 0, a.line, a.col, a.cls};
			if (begin && activeTarget)
				throw ValueError("Raylib: another RenderTexture is being drawn into: call its end() first", a.line, a.col);
			Value r = impl(b);
			if (begin)
				activeTarget = resHandle(a.all[0], RenderTexture_cls, a.line, a.col).get();
			if (end)
				activeTarget = nullptr;
			return r;
		});
	} else if (kind == "canvas") {
		for (Class *c : {Window_cls, RenderTexture_cls}) {
			bool onTexture = c == RenderTexture_cls;
			c->method(e.name, params, ret, d + (onTexture ? " Draws into this render texture (between begin() and end())." : " Draws on the window (between begin_drawing() and end_drawing())."), [impl, onTexture](Args &a) {
				canvasGuard(a, onTexture);
				std::vector<Value> v = userArgs(a);
				Args b{v, 0, a.line, a.col, a.cls};
				return impl(b);
			});
		}
	} else if (kind == "ctor") {
		Class *c = classNamed(e.owner);
		c->ctor(params, d, [impl, c](Args &a) -> void * {
			std::vector<Value> v = userArgs(a);
			Args b{v, 0, a.line, a.col, a.cls};
			return adopt(impl(b), a, c);
		});
	} else
		m.fn(cname, params, ret, doc, impl);
}

void registerObjects(Module &m) {
	addClass(Window_cls);
	Window_cls->staticFn("is_open", {}, "bool", "True while a window is open (a Window object or a GPU object keeps it open).", [](Args &) { return Value::Bool(window() != nullptr); });
	addClass(AudioDevice_cls);
	auto ns = [&m](const char *name, const char *doc) { addClass(&m.cls(name, doc)); };
	ns("Keyboard", "The keyboard: Keyboard.is_down(Key.A), Keyboard.key_pressed(), Keyboard.char_pressed().");
	ns("Mouse", "The mouse: Mouse.position(), Mouse.is_button_down(MouseButton.LEFT), Mouse.wheel_move().");
	ns("Touch", "Touch input: Touch.position(index), Touch.point_count().");
	ns("Gesture", "Gestures: Gesture.set_enabled(flags), Gesture.is_detected(GestureType.TAP).");
	ns("Rlgl", "rlgl, raylib's OpenGL abstraction: Rlgl.begin(Rlgl.QUADS), Rlgl.vertex2f(x, y), Rlgl.end().");
	ns("Gui", "raygui immediate-mode controls: Gui.button(bounds, text), Gui.slider(bounds, left, right, @value, min, max).");
	auto indexed = [&m](const char *name, const char *doc) {
		Class &C = m.cls(name, doc);
		addClass(&C);
		C.ctor({{"index", "int"}}, std::string("The ") + name + " with this index (0 is the first).", [](Args &a) -> void * {
			if (a.i(0) < 0)
				throw ValueError("Raylib: an index is not negative", a.line, a.col);
			setField(a.all[0], "index", Value::Int(a.i(0)));
			return nullptr;
		});
	};
	indexed("Gamepad", "A gamepad by index: Gamepad(0).is_button_down(GamepadButton.RIGHT_FACE_DOWN), Gamepad(0).axis_movement(GamepadAxis.LEFT_X).");
	indexed("Monitor", "A monitor by index: Monitor(0).width(), Monitor(Monitor.current()).refresh_rate().");
}
} // namespace yray
