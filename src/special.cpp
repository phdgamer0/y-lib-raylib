// The functions the generator cannot bind by rule: raw data (`const void *`), arrays that come back with a count,
// callbacks, varargs, and functions that change who owns what. Same conventions as the generated ones:
//  - a pointer to a scalar the function writes (int *frames) is an optional reference argument (@frames);
//  - arrays come back as y-- lists, and raylib's copy is freed at once;
//  - raw pixel or sample data is a list of ints (bytes), floats or Colors, as each function says.
#include "rt.hpp"
#include "raygui_decl.h"
#include <cstdarg>
#include <cstring>
#include <thread>

#ifndef RAYGUI_ICON_MAX_ICONS
#define RAYGUI_ICON_MAX_ICONS 512
#endif
#define YRAY_ICON_DATA_ELEMENTS (16 * 16 / 32)

namespace yray {
static std::unique_ptr<Caller> caller;
static std::thread::id programThread;
#define L a.line, a.col

static int refInt(Args &a, size_t i) { return a.has(i) ? (int)num(deref(a.v(i)), "reference", "", L) : 0; }
static void setRef(Args &a, size_t i, const Value &v) {
	if (i < a.size())
		writeBack(a.v(i), v);
}
static Value bytesOut(const unsigned char *p, size_t n) { return bytesValue(std::string((const char *)p, n)); }
static Value colorsOut(const Color *p, int n) {
	std::vector<Value> out;
	out.reserve(n);
	for (int i = 0; i < n; i++)
		out.push_back(Color_out(p[i]));
	return Value::List(out);
}
// numbers for a uniform or attribute: a number, a list of numbers, or Vector2/3/4, Color, Matrix objects (or lists of them)
static void flatten(const Value &v, std::vector<double> &out, int l, int c) {
	if (v.type == ValueType::INT || v.type == ValueType::FLOAT || v.type == ValueType::BOOL)
		out.push_back(num(v, "value", "", l, c));
	else if (isA(v, Vector2_cls)) {
		Vector2 x = Vector2_in(v, "value", l, c);
		out.insert(out.end(), {x.x, x.y});
	} else if (isA(v, Vector3_cls)) {
		Vector3 x = Vector3_in(v, "value", l, c);
		out.insert(out.end(), {x.x, x.y, x.z});
	} else if (isA(v, Vector4_cls)) {
		Vector4 x = Vector4_in(v, "value", l, c);
		out.insert(out.end(), {x.x, x.y, x.z, x.w});
	} else if (isA(v, Color_cls)) {
		Vector4 x = ColorNormalize(Color_in(v, "value", l, c));
		out.insert(out.end(), {x.x, x.y, x.z, x.w});
	} else if (isA(v, Matrix_cls)) {
		float16 f = MatrixToFloatV(Matrix_in(v, "value", l, c));
		out.insert(out.end(), f.v, f.v + 16);
	} else
		for (const auto &e : listOf(v, "value", l, c))
			flatten(e, out, l, c);
}
// a uniform's components and whether they are ints
static void uniformKind(int type, int &comps, bool &isInt, int l, int c) {
	switch (type) {
	case SHADER_UNIFORM_FLOAT: comps = 1, isInt = false; break;
	case SHADER_UNIFORM_VEC2: comps = 2, isInt = false; break;
	case SHADER_UNIFORM_VEC3: comps = 3, isInt = false; break;
	case SHADER_UNIFORM_VEC4: comps = 4, isInt = false; break;
	case SHADER_UNIFORM_INT: case SHADER_UNIFORM_SAMPLER2D: comps = 1, isInt = true; break;
	case SHADER_UNIFORM_IVEC2: comps = 2, isInt = true; break;
	case SHADER_UNIFORM_IVEC3: comps = 3, isInt = true; break;
	case SHADER_UNIFORM_IVEC4: comps = 4, isInt = true; break;
	case SHADER_UNIFORM_UINT: comps = 1, isInt = true; break;
	case SHADER_UNIFORM_UIVEC2: comps = 2, isInt = true; break;
	case SHADER_UNIFORM_UIVEC3: comps = 3, isInt = true; break;
	case SHADER_UNIFORM_UIVEC4: comps = 4, isInt = true; break;
	default: throw ValueError("unknown uniform type " + std::to_string(type) + " (use SHADER_UNIFORM_*)", l, c);
	}
}
// uniform data for `count` elements, as 4-byte floats or ints
static std::vector<unsigned char> uniformData(const Value &v, int type, int count, int l, int c) {
	int comps;
	bool isInt;
	uniformKind(type, comps, isInt, l, c);
	std::vector<double> xs;
	flatten(v, xs, l, c);
	if ((int)xs.size() != comps * count)
		throw ValueError("the value has " + std::to_string(xs.size()) + " numbers; this uniform type and count need " + std::to_string(comps * count), l, c);
	std::vector<unsigned char> out(xs.size() * 4);
	for (size_t i = 0; i < xs.size(); i++) {
		if (isInt) {
			int k = (int)xs[i];
			memcpy(&out[i * 4], &k, 4);
		} else {
			float f = (float)xs[i];
			memcpy(&out[i * 4], &f, 4);
		}
	}
	return out;
}
// rlgl buffer data: a list of numbers, each stored in 4 bytes (a float as a 32-bit float, an int as a 32-bit int)
static std::vector<unsigned char> words(const Value &v, int l, int c) {
	const auto &e = listOf(v, "data", l, c);
	std::vector<unsigned char> out(e.size() * 4);
	for (size_t i = 0; i < e.size(); i++) {
		if (e[i].type == ValueType::INT) {
			int k = (int)e[i].asInt();
			memcpy(&out[i * 4], &k, 4);
		} else {
			float f = (float)num(e[i], "data", "", l, c);
			memcpy(&out[i * 4], &f, 4);
		}
	}
	return out;
}
// element (index) data: unsigned shorts
static std::vector<unsigned short> shorts(const Value &v, int l, int c) {
	std::vector<unsigned short> out;
	for (const auto &e : listOf(v, "indices", l, c)) {
		if (e.type != ValueType::INT || e.asInt() < 0 || e.asInt() > 65535)
			throw ValueError("indices are ints from 0 to 65535", l, c);
		out.push_back((unsigned short)e.asInt());
	}
	return out;
}
// pixels for a texture of size w x h in `format`: bytes, or Colors for R8G8B8A8
static std::string pixelsFor(const Value &v, int w, int h, int format, const char *fn, int l, int c) {
	int need = GetPixelDataSize(w, h, format);
	std::string data;
	const auto &e = listOf(v, "pixels", l, c);
	if (!e.empty() && isA(e[0], Color_cls)) {
		if (format != PIXELFORMAT_UNCOMPRESSED_R8G8B8A8)
			throw ValueError(std::string(fn) + ": Colors fit only a PIXELFORMAT_UNCOMPRESSED_R8G8B8A8 texture; give bytes", l, c);
		for (const auto &x : e) {
			Color col = Color_in(x, "pixels", l, c);
			data.append((const char *)&col, 4);
		}
	} else
		data = bytesOf(v, std::string(fn) + " pixels", l, c);
	if ((int)data.size() < need)
		throw ValueError(std::string(fn) + ": " + std::to_string(need) + " bytes of pixels are needed, " + std::to_string(data.size()) + " given", l, c);
	return data;
}
// samples (floats from -1 to 1) in an audio stream's sample size
static std::string samplesFor(const Value &v, unsigned int sampleSize, unsigned int channels, int &frames, const char *fn, int l, int c) {
	std::vector<float> s = floatsOf(v, "data", l, c);
	if (channels == 0 || s.size() % channels)
		throw ValueError(std::string(fn) + ": the number of samples is not a multiple of the channels (" + std::to_string(channels) + ")", l, c);
	frames = (int)(s.size() / channels);
	std::string out;
	for (float f : s) {
		float x = f < -1 ? -1 : f > 1 ? 1 : f;
		if (sampleSize == 8) {
			unsigned char b = (unsigned char)((x + 1.0f) * 127.5f);
			out += (char)b;
		} else if (sampleSize == 16) {
			short k = (short)(x * 32767.0f);
			out.append((const char *)&k, 2);
		} else
			out.append((const char *)&f, 4);
	}
	return out;
}
static std::string format(const std::string &fmt, const std::vector<Value> &args, int l, int c);

// -------------------------------------------------------------------------------------------- callbacks
static Value traceFn, loadDataFn, saveDataFn, loadTextFn, saveTextFn;
static bool onProgramThread() { return std::this_thread::get_id() == programThread; }
static void traceCallback(int level, const char *text, va_list args) {
	char buf[4096];
	vsnprintf(buf, sizeof buf, text, args);
	if (!onProgramThread() || traceFn.type == ValueType::NONE) { // the audio thread logs too: print, never run y-- there
		fprintf(stderr, "%s\n", buf);
		return;
	}
	(*caller)(traceFn, {Value::Int(level), Value::String(buf)}, 0, 0);
}
static unsigned char *loadDataCallback(const char *fileName, int *dataSize) {
	Value r = (*caller)(loadDataFn, {Value::String(fileName)}, 0, 0);
	*dataSize = 0;
	if (r.type == ValueType::NONE)
		return nullptr;
	std::string b = r.type == ValueType::STRING ? r.asString() : bytesOf(r, "load file data callback", 0, 0);
	auto *p = (unsigned char *)MemAlloc((unsigned int)b.size() + 1);
	memcpy(p, b.data(), b.size());
	*dataSize = (int)b.size();
	return p;
}
static bool saveDataCallback(const char *fileName, const void *data, int size) {
	Value r = (*caller)(saveDataFn, {Value::String(fileName), bytesOut((const unsigned char *)data, size)}, 0, 0);
	return r.type == ValueType::BOOL && r.asBool();
}
static char *loadTextCallback(const char *fileName) {
	Value r = (*caller)(loadTextFn, {Value::String(fileName)}, 0, 0);
	if (r.type != ValueType::STRING)
		return nullptr;
	std::string s = r.asString();
	char *p = (char *)MemAlloc((unsigned int)s.size() + 1);
	memcpy(p, s.c_str(), s.size() + 1);
	return p;
}
static bool saveTextCallback(const char *fileName, const char *text) {
	Value r = (*caller)(saveTextFn, {Value::String(fileName), Value::String(text)}, 0, 0);
	return r.type == ValueType::BOOL && r.asBool();
}
static Value eventListInst;

void registerSpecial(Module &m) {
	caller.reset(new Caller(m.caller()));
	programThread = std::this_thread::get_id();

	// ------------------------------------------------------------------------------------- shaders
	bindAs(m, "SetShaderValue", {{"shader", "Shader"}, {"locIndex", "int"}, {"value", "any"}, {"uniformType", "int"}}, "None", "Set shader uniform value. value: a number, a list of numbers, or a Vector2, Vector3, Vector4, Color (normalized) or Matrix, as uniformType (SHADER_UNIFORM_*) asks.", [](Args &a) -> Value {
		needWindow("Shader.set_value", L);
		Shader s = *Shader_ptr(a.v(0), L);
		auto d = uniformData(a.v(2), (int)a.i(3), 1, L);
		SetShaderValue(s, (int)a.i(1), d.data(), (int)a.i(3));
		return Value::None();
	});
	bindAs(m, "SetShaderValueV", {{"shader", "Shader"}, {"locIndex", "int"}, {"value", "list"}, {"uniformType", "int"}, {"count", "int"}}, "None", "Set shader uniform value vector: count elements of uniformType, as a flat list of numbers or a list of vectors.", [](Args &a) -> Value {
		needWindow("Shader.set_value_v", L);
		Shader s = *Shader_ptr(a.v(0), L);
		if (a.i(4) < 1)
			throw ValueError("Shader.set_value_v: count must be at least 1", L);
		auto d = uniformData(a.v(2), (int)a.i(3), (int)a.i(4), L);
		SetShaderValueV(s, (int)a.i(1), d.data(), (int)a.i(3), (int)a.i(4));
		return Value::None();
	});

	// ------------------------------------------------------------------------------- misc and files
	bindAs(m, "LoadRandomSequence", {{"count", "int"}, {"min", "int"}, {"max", "int"}}, "list[int]", "Load random values sequence, no values repeated.", [](Args &a) -> Value {
		long long n = a.i(0), lo = a.i(1), hi = a.i(2);
		if (n < 0 || hi < lo || n > hi - lo + 1)
			throw ValueError("Raylib.load_random_sequence: count must be from 0 to max - min + 1", L);
		int *p = LoadRandomSequence((unsigned int)n, (int)lo, (int)hi);
		Value r = ints(p, (size_t)n);
		UnloadRandomSequence(p);
		return r;
	});
	bindAs(m, "TraceLog", {{"logLevel", "int"}, {"text", "str"}}, "None", "Show trace log messages (LOG_DEBUG, LOG_INFO, LOG_WARNING, LOG_ERROR...). Format the text in y--.", [](Args &a) -> Value {
		TraceLog((int)a.i(0), "%s", a.s(1).c_str());
		return Value::None();
	});
	bindAs(m, "SetTraceLogCallback", {{"callback", "function | None"}}, "None", "Set custom trace log: callback(logLevel, text). None restores raylib's printing. Messages from the audio thread are printed, not passed.", [](Args &a) -> Value {
		traceFn = a.has(0) ? a.v(0) : Value::None();
		SetTraceLogCallback(a.has(0) ? traceCallback : nullptr);
		return Value::None();
	});
	bindAs(m, "LoadFileData", {{"fileName", "str"}}, "list[int]", "Load file data as bytes.", [](Args &a) -> Value {
		fileMustExist("Raylib.load_file_data", a.s(0), L);
		int n = 0;
		unsigned char *p = LoadFileData(a.s(0).c_str(), &n);
		if (!p)
			throw IOError("Raylib.load_file_data: cannot read '" + a.s(0) + "'", L);
		Value r = bytesOut(p, n);
		UnloadFileData(p);
		return r;
	});
	bindAs(m, "SaveFileData", {{"fileName", "str"}, {"data", "list[int] | str"}}, "bool", "Save bytes to file, returns true on success.", [](Args &a) -> Value {
		std::string d = bytesArg(a.v(1), "Raylib.save_file_data", L);
		return Value::Bool(SaveFileData(a.s(0).c_str(), (void *)d.data(), (int)d.size()));
	});
	bindAs(m, "LoadFileText", {{"fileName", "str"}}, "str", "Load text data from file.", [](Args &a) -> Value {
		fileMustExist("Raylib.load_file_text", a.s(0), L);
		char *p = LoadFileText(a.s(0).c_str());
		if (!p)
			throw IOError("Raylib.load_file_text: cannot read '" + a.s(0) + "'", L);
		std::string s = p;
		UnloadFileText(p);
		return Value::String(s);
	});
	bindAs(m, "SaveFileText", {{"fileName", "str"}, {"text", "str"}}, "bool", "Save text data to file (write), returns true on success", [](Args &a) -> Value {
		std::string s0 = a.s(0), s1 = a.s(1);
		if (saveTextFn.type == ValueType::NOTYPE || saveTextFn.type == ValueType::NONE) { // no callback set: write all bytes as given (raylib stops at \0 and, on Windows, turns \n into \r\n)
			FILE *f = fopen(s0.c_str(), "wb");
			if (!f) return Value::Bool(false);
			bool ok = fwrite(s1.data(), 1, s1.size(), f) == s1.size();
			return Value::Bool(fclose(f) == 0 && ok);
		}
		return Value::Bool(::SaveFileText(s0.c_str(), s1.c_str()));
	});
	bindAs(m, "SetLoadFileDataCallback", {{"callback", "function | None"}}, "None", "Set custom file binary data loader: callback(fileName) returns bytes (list[int] or str) or None. None restores raylib's loader.", [](Args &a) -> Value {
		loadDataFn = a.has(0) ? a.v(0) : Value::None();
		SetLoadFileDataCallback(a.has(0) ? loadDataCallback : nullptr);
		return Value::None();
	});
	bindAs(m, "SetSaveFileDataCallback", {{"callback", "function | None"}}, "None", "Set custom file binary data saver: callback(fileName, bytes) returns a bool.", [](Args &a) -> Value {
		saveDataFn = a.has(0) ? a.v(0) : Value::None();
		SetSaveFileDataCallback(a.has(0) ? saveDataCallback : nullptr);
		return Value::None();
	});
	bindAs(m, "SetLoadFileTextCallback", {{"callback", "function | None"}}, "None", "Set custom file text data loader: callback(fileName) returns a str or None.", [](Args &a) -> Value {
		loadTextFn = a.has(0) ? a.v(0) : Value::None();
		SetLoadFileTextCallback(a.has(0) ? loadTextCallback : nullptr);
		return Value::None();
	});
	bindAs(m, "SetSaveFileTextCallback", {{"callback", "function | None"}}, "None", "Set custom file text data saver: callback(fileName, text) returns a bool.", [](Args &a) -> Value {
		saveTextFn = a.has(0) ? a.v(0) : Value::None();
		SetSaveFileTextCallback(a.has(0) ? saveTextCallback : nullptr);
		return Value::None();
	});
	auto paths = [](FilePathList l) {
		Value r = strings(l.paths, (int)l.count);
		return r;
	};
	bindAs(m, "LoadDirectoryFiles", {{"dirPath", "str"}}, "list[str]", "Load directory filepaths.", [paths](Args &a) -> Value {
		if (!DirectoryExists(a.s(0).c_str()))
			throw FileNotFoundError("Raylib.load_directory_files: no directory '" + a.s(0) + "'", L);
		FilePathList l = LoadDirectoryFiles(a.s(0).c_str());
		Value r = paths(l);
		UnloadDirectoryFiles(l);
		return r;
	});
	bindAs(m, "LoadDirectoryFilesEx", {{"basePath", "str"}, {"filter", "str | None"}, {"scanSubdirs", "bool"}}, "list[str]", "Load directory filepaths with extension filtering (\".png;.wav\", or \"DIR\" for directories) and recursive directory scan.", [paths](Args &a) -> Value {
		if (!DirectoryExists(a.s(0).c_str()))
			throw FileNotFoundError("Raylib.load_directory_files_ex: no directory '" + a.s(0) + "'", L);
		std::string f = a.has(1) ? a.s(1) : "";
		FilePathList l = LoadDirectoryFilesEx(a.s(0).c_str(), a.has(1) ? f.c_str() : nullptr, a.b(2));
		Value r = paths(l);
		UnloadDirectoryFiles(l);
		return r;
	});
	bindAs(m, "LoadDroppedFiles", {}, "list[str]", "Load the paths of files dropped into the window.", [paths](Args &a) -> Value {
		needWindow("Raylib.load_dropped_files", L);
		FilePathList l = LoadDroppedFiles();
		Value r = paths(l);
		UnloadDroppedFiles(l);
		return r;
	});
	bindAs(m, "CompressData", {{"data", "list[int] | str"}}, "list[int]", "Compress data (DEFLATE algorithm).", [](Args &a) -> Value {
		std::string d = bytesArg(a.v(0), "Raylib.compress_data", L);
		int n = 0;
		unsigned char *p = CompressData((const unsigned char *)d.data(), (int)d.size(), &n);
		Value r = bytesOut(p, n);
		MemFree(p);
		return r;
	});
	bindAs(m, "DecompressData", {{"compData", "list[int] | str"}}, "list[int]", "Decompress data (DEFLATE algorithm).", [](Args &a) -> Value {
		std::string d = bytesArg(a.v(0), "Raylib.decompress_data", L);
		int n = 0;
		unsigned char *p = DecompressData((const unsigned char *)d.data(), (int)d.size(), &n);
		if (!p)
			throw ValueError("Raylib.decompress_data: the data is not DEFLATE data", L);
		Value r = bytesOut(p, n);
		MemFree(p);
		return r;
	});
	bindAs(m, "EncodeDataBase64", {{"data", "list[int] | str"}}, "str", "Encode data to Base64 string.", [](Args &a) -> Value {
		std::string d = bytesArg(a.v(0), "Raylib.encode_data_base64", L);
		int n = 0;
		char *p = EncodeDataBase64((const unsigned char *)d.data(), (int)d.size(), &n);
		std::string s = p ? p : "";
		MemFree(p);
		return Value::String(s);
	});
	bindAs(m, "DecodeDataBase64", {{"text", "str"}}, "list[int]", "Decode Base64 string data.", [](Args &a) -> Value {
		int n = 0;
		unsigned char *p = DecodeDataBase64(a.s(0).c_str(), &n);
		Value r = bytesOut(p, p ? n : 0);
		MemFree(p);
		return r;
	});
	bindAs(m, "ComputeMD5", {{"data", "list[int] | str"}}, "list[int]", "Compute MD5 hash code: 4 ints of 32 bits.", [](Args &a) -> Value {
		std::string d = bytesArg(a.v(0), "Raylib.compute_md5", L);
		unsigned int *h = ComputeMD5((unsigned char *)d.data(), (int)d.size());
		std::vector<Value> r;
		for (int i = 0; i < 4; i++)
			r.push_back(Value::Int(h[i]));
		return Value::List(r);
	});
	bindAs(m, "ComputeSHA1", {{"data", "list[int] | str"}}, "list[int]", "Compute SHA1 hash code: 5 ints of 32 bits.", [](Args &a) -> Value {
		std::string d = bytesArg(a.v(0), "Raylib.compute_sha1", L);
		unsigned int *h = ComputeSHA1((unsigned char *)d.data(), (int)d.size());
		std::vector<Value> r;
		for (int i = 0; i < 5; i++)
			r.push_back(Value::Int(h[i]));
		return Value::List(r);
	});
	bindAs(m, "ComputeSHA256", {{"data", "list[int] | str"}}, "list[int]", "Compute SHA256 hash code: 8 ints of 32 bits.", [](Args &a) -> Value {
		std::string d = bytesArg(a.v(0), "Raylib.compute_sha256", L);
		unsigned int *h = ComputeSHA256((unsigned char *)d.data(), (int)d.size());
		std::vector<Value> r;
		for (int i = 0; i < 8; i++)
			r.push_back(Value::Int(h[i]));
		return Value::List(r);
	});
	bindAs(m, "SetAutomationEventList", {{"list", "AutomationEventList | None"}}, "None", "Set automation event list to record to (None stops using one). The list's fields are refreshed by StopAutomationEventRecording.", [](Args &a) -> Value {
		if (!a.has(0)) {
			SetAutomationEventList(nullptr);
			eventListInst = Value::None();
			hold("automation", nullptr);
			return Value::None();
		}
		SetAutomationEventList(AutomationEventList_ptr(a.v(0), L));
		eventListInst = a.v(0);
		hold("automation", resHandle(a.v(0), AutomationEventList_cls, L));
		return Value::None();
	});
	bindAs(m, "StopAutomationEventRecording", {}, "None", "Stop recording automation events; the list set with SetAutomationEventList gets its new count and events.", [](Args &) -> Value {
		StopAutomationEventRecording();
		if (eventListInst.type == ValueType::INSTANCE)
			AutomationEventList_out(eventListInst);
		return Value::None();
	});
	bindAs(m, "SetShapesTexture", {{"texture", "Texture"}, {"source", "Rectangle | list"}}, "None", "Set texture and rectangle to be used on shapes drawing. The texture stays alive while it is set.", [](Args &a) -> Value {
		needWindow("Texture.use_for_shapes", L);
		SetShapesTexture(*Texture_ptr(a.v(0), L), Rectangle_in(a.v(1), "source", L));
		hold("shapes", resHandle(a.v(0), Texture_cls, L));
		return Value::None();
	});
	bindAs(m, "GetShapesTexture", {}, "Texture", "Get texture that is used for shapes drawing.", [](Args &a) -> Value {
		needWindow("Texture.shapes", L);
		return Texture_borrow(GetShapesTexture());
	});

	// --------------------------------------------------------------------------------------- images
	bindAs(m, "LoadImageAnim", {{"fileName", "str"}, {"frames?", "any"}}, "Image", "Load image sequence from file (frames appended to image.data); the number of frames goes to the reference @frames.", [](Args &a) -> Value {
		fileMustExist("Image.anim", a.s(0), L);
		int frames = 0;
		Image im = LoadImageAnim(a.s(0).c_str(), &frames);
		Value r = Image_new(im, "Image.anim", L);
		setRef(a, 1, Value::Int(frames));
		return r;
	});
	bindAs(m, "LoadImageAnimFromMemory", {{"fileType", "str"}, {"fileData", "list[int] | str"}, {"frames?", "any"}}, "Image", "Load image sequence from memory buffer; the number of frames goes to the reference @frames.", [](Args &a) -> Value {
		std::string d = bytesArg(a.v(1), "Image.anim_from_memory", L);
		int frames = 0;
		Image im = LoadImageAnimFromMemory(a.s(0).c_str(), (const unsigned char *)d.data(), (int)d.size(), &frames);
		Value r = Image_new(im, "Image.anim_from_memory", L);
		setRef(a, 2, Value::Int(frames));
		return r;
	});
	bindAs(m, "ExportImageToMemory", {{"image", "Image"}, {"fileType", "str"}}, "list[int]", "Export image to memory buffer (fileType \".png\", ...).", [](Args &a) -> Value {
		int n = 0;
		unsigned char *p = ExportImageToMemory(*Image_ptr(a.v(0), L), a.s(1).c_str(), &n);
		if (!p)
			throw ValueError("Image.export_to_memory: cannot export as '" + a.s(1) + "'", L);
		Value r = bytesOut(p, n);
		MemFree(p);
		return r;
	});
	bindAs(m, "LoadImageColors", {{"image", "Image"}}, "list[Color]", "Load color data from image as a Color list (RGBA - 32bit).", [](Args &a) -> Value {
		Image im = *Image_ptr(a.v(0), L);
		Color *p = LoadImageColors(im);
		Value r = colorsOut(p, im.width * im.height);
		UnloadImageColors(p);
		return r;
	});
	bindAs(m, "LoadImagePalette", {{"image", "Image"}, {"maxPaletteSize", "int"}}, "list[Color]", "Load colors palette from image as a Color list (RGBA - 32bit).", [](Args &a) -> Value {
		if (a.i(1) < 1)
			throw ValueError("Image.palette: maxPaletteSize must be at least 1", L);
		int n = 0;
		Color *p = LoadImagePalette(*Image_ptr(a.v(0), L), (int)a.i(1), &n);
		Value r = colorsOut(p, n);
		UnloadImagePalette(p);
		return r;
	});
	bindAs(m, "UpdateTexture", {{"texture", "Texture"}, {"pixels", "list[int] | list[Color]"}}, "None", "Update GPU texture with new data: bytes in the texture's format, or Colors for an R8G8B8A8 texture.", [](Args &a) -> Value {
		needWindow("Texture.update", L);
		Texture t = *Texture_ptr(a.v(0), L);
		std::string d = pixelsFor(a.v(1), t.width, t.height, t.format, "Texture.update", L);
		UpdateTexture(t, d.data());
		return Value::None();
	});
	bindAs(m, "UpdateTextureRec", {{"texture", "Texture"}, {"rec", "Rectangle | list"}, {"pixels", "list[int] | list[Color]"}}, "None", "Update GPU texture rectangle with new data.", [](Args &a) -> Value {
		needWindow("Texture.update_rec", L);
		Texture t = *Texture_ptr(a.v(0), L);
		Rectangle r = Rectangle_in(a.v(1), "rec", L);
		if (r.x < 0 || r.y < 0 || r.width < 0 || r.height < 0 || r.x + r.width > (float)t.width || r.y + r.height > (float)t.height)
			throw ValueError("Texture.update_rec: the rectangle is not inside the texture", L);
		std::string d = pixelsFor(a.v(2), (int)r.width, (int)r.height, t.format, "Texture.update_rec", L);
		UpdateTextureRec(t, r, d.data());
		return Value::None();
	});
	bindAs(m, "GetPixelColor", {{"src", "list[int]"}, {"format", "int"}}, "Color", "Get Color from the bytes of one pixel in a format (PIXELFORMAT_UNCOMPRESSED_*).", [](Args &a) -> Value {
		std::string d = bytesOf(a.v(0), "Color.from_pixel", L);
		int need = GetPixelDataSize(1, 1, (int)a.i(1));
		if (need <= 0 || (int)d.size() < need || a.i(1) > PIXELFORMAT_UNCOMPRESSED_R32G32B32A32 + 3)
			throw ValueError("Color.from_pixel: give " + std::to_string(need) + " bytes of an uncompressed format", L);
		d.resize(16, '\0');
		return Color_out(GetPixelColor((void *)d.data(), (int)a.i(1)));
	});
	bindAs(m, "SetPixelColor", {{"color", "Color | list"}, {"format", "int"}}, "list[int]", "The bytes of one pixel of a Color in a format (raylib writes them to a pointer; here they are returned).", [](Args &a) -> Value {
		int need = GetPixelDataSize(1, 1, (int)a.i(1));
		if (need <= 0 || need > 16)
			throw ValueError("Color.to_pixel: format must be an uncompressed PIXELFORMAT_*", L);
		unsigned char buf[16] = {0};
		SetPixelColor(buf, Color_in(a.v(0), "color", L), (int)a.i(1));
		return bytesOut(buf, need);
	});

	// ----------------------------------------------------------------------------------------- fonts
	bindAs(m, "GetFontDefault", {}, "Font", "Get the default Font.", [](Args &a) -> Value {
		needWindow("Font.default_font", L);
		return Font_default();
	});
	bindAs(m, "LoadFontEx", {{"fileName", "str"}, {"fontSize", "int"}, {"codepoints?", "list[int] | None"}}, "Font", "Load font from file with extended parameters; codepoints None (default) loads the first 95 characters.", [](Args &a) -> Value {
		needWindow("Font.load_ex", L);
		fileMustExist("Font.load_ex", a.s(0), L);
		std::vector<int> cps = a.has(2) ? intsOf(a.v(2), "codepoints", L) : std::vector<int>();
		Font f = LoadFontEx(a.s(0).c_str(), (int)a.i(1), cps.empty() ? nullptr : cps.data(), (int)cps.size());
		return Font_new(f, "Font.load_ex", L);
	});
	bindAs(m, "LoadFontFromMemory", {{"fileType", "str"}, {"fileData", "list[int] | str"}, {"fontSize", "int"}, {"codepoints?", "list[int] | None"}}, "Font", "Load font from memory buffer, fileType refers to extension: i.e. '.ttf'.", [](Args &a) -> Value {
		needWindow("Font.from_memory", L);
		std::string d = bytesArg(a.v(1), "Font.from_memory", L);
		std::vector<int> cps = a.has(3) ? intsOf(a.v(3), "codepoints", L) : std::vector<int>();
		Font f = LoadFontFromMemory(a.s(0).c_str(), (const unsigned char *)d.data(), (int)d.size(), (int)a.i(2), cps.empty() ? nullptr : cps.data(), (int)cps.size());
		return Font_new(f, "Font.from_memory", L);
	});
	bindAs(m, "LoadFontData", {{"fileData", "list[int] | str"}, {"fontSize", "int"}, {"codepoints", "list[int] | None"}, {"type", "int"}}, "list[GlyphInfo]", "Load font data for further use (FONT_DEFAULT, FONT_BITMAP, FONT_SDF).", [](Args &a) -> Value {
		std::string d = bytesArg(a.v(0), "Font.load_data", L);
		std::vector<int> cps = a.has(2) ? intsOf(a.v(2), "codepoints", L) : std::vector<int>();
		int n = 0;
		GlyphInfo *g = LoadFontData((const unsigned char *)d.data(), (int)d.size(), (int)a.i(1), cps.empty() ? nullptr : cps.data(), (int)cps.size(), (int)a.i(3), &n);
		if (!g)
			throw ValueError("Font.load_data: not font data raylib can read", L);
		std::vector<Value> out;
		for (int i = 0; i < n; i++)
			out.push_back(GlyphInfo_out(g[i]));
		UnloadFontData(g, n);
		return Value::List(out);
	});
	bindAs(m, "GenImageFontAtlas", {{"glyphs", "list[GlyphInfo]"}, {"glyphRecs", "any"}, {"fontSize", "int"}, {"padding", "int"}, {"packMethod", "int"}}, "Image", "Generate image font atlas using glyphs info; the rectangles of the glyphs go to the reference @glyphRecs (a list of Rectangle).", [](Args &a) -> Value {
		std::vector<GlyphInfo> g;
		for (const auto &e : listOf(a.v(0), "glyphs", L))
			g.push_back(GlyphInfo_in(e, L));
		if (g.empty())
			throw ValueError("Image.font_atlas: give at least one glyph", L);
		for (auto &x : g)
			if (!x.image.data)
				throw ValueError("Image.font_atlas: every glyph needs an image", L);
		Rectangle *recs = nullptr;
		Image im = GenImageFontAtlas(g.data(), &recs, (int)g.size(), (int)a.i(2), (int)a.i(3), (int)a.i(4));
		std::vector<Value> rs;
		for (size_t i = 0; recs && i < g.size(); i++)
			rs.push_back(Rectangle_out(recs[i]));
		MemFree(recs);
		setRef(a, 1, Value::List(rs));
		return Image_new(im, "Image.font_atlas", L);
	});
	bindAs(m, "GetGlyphInfo", {{"font", "Font"}, {"codepoint", "int"}}, "GlyphInfo", "Get glyph font info data for a codepoint (unicode character); the image is a copy.", [](Args &a) -> Value {
		return GlyphInfo_out(GetGlyphInfo(*Font_ptr(a.v(0), L), (int)a.i(1)));
	});

	// ------------------------------------------------------------------------------------------ text
	bindAs(m, "LoadUTF8", {{"codepoints", "list[int]"}}, "str", "Load UTF-8 text encoded from codepoints.", [](Args &a) -> Value {
		std::vector<int> cps = intsOf(a.v(0), "codepoints", L);
		char *p = LoadUTF8(cps.data(), (int)cps.size());
		std::string s = p ? p : "";
		UnloadUTF8(p);
		return Value::String(s);
	});
	bindAs(m, "LoadCodepoints", {{"text", "str"}}, "list[int]", "Load all codepoints from a UTF-8 text string.", [](Args &a) -> Value {
		int n = 0;
		int *p = LoadCodepoints(a.s(0).c_str(), &n);
		Value r = ints(p, n);
		UnloadCodepoints(p);
		return r;
	});
	auto cpFn = [&m](const char *name, int (*f)(const char *, int *), const char *doc) {
		bindAs(m, name, {{"text", "str"}, {"codepointSize?", "any"}}, "int", doc, [f](Args &a) -> Value {
			std::string s = a.s(0);
			int size = 0;
			int r = f(s.c_str(), &size);
			setRef(a, 1, Value::Int(size));
			return Value::Int(r);
		});
	};
	cpFn("GetCodepoint", GetCodepoint, "Get next codepoint in a UTF-8 encoded string, 0x3f('?') is returned on failure; its size in bytes goes to the reference @codepointSize.");
	cpFn("GetCodepointNext", GetCodepointNext, "Get next codepoint in a UTF-8 encoded string; its size goes to @codepointSize.");
	bindAs(m, "GetCodepointPrevious", {{"text", "str"}, {"codepointSize?", "any"}}, "int", "Get the codepoint before the end of a UTF-8 string; its size goes to @codepointSize.", [](Args &a) -> Value {
		std::string s = a.s(0);
		int size = 0;
		int r = s.empty() ? 0 : GetCodepointPrevious(s.c_str() + s.size(), &size);
		setRef(a, 1, Value::Int(size));
		return Value::Int(r);
	});
	bindAs(m, "CodepointToUTF8", {{"codepoint", "int"}, {"utf8Size?", "any"}}, "str", "Encode one codepoint into UTF-8 text; the number of bytes goes to @utf8Size.", [](Args &a) -> Value {
		int n = 0;
		const char *p = CodepointToUTF8((int)a.i(0), &n);
		setRef(a, 1, Value::Int(n));
		return Value::String(std::string(p, n));
	});
	bindAs(m, "LoadTextLines", {{"text", "str"}}, "list[str]", "Load text as separate lines ('\\n').", [](Args &a) -> Value {
		int n = 0;
		char **p = LoadTextLines(a.s(0).c_str(), &n);
		Value r = strings(p, n);
		UnloadTextLines(p, n);
		return r;
	});
	bindAs(m, "TextFormat", {{"text", "str"}, {"args?", "list"}}, "str", "Text formatting with printf-style specifiers (%d %i %u %x %X %o %c %s %f %e %g %%, flags, width, precision); the values come in a list.", [](Args &a) -> Value {
		std::vector<Value> args;
		if (a.has(1))
			args = listOf(a.v(1), "args", L);
		return Value::String(format(a.s(0), args, L));
	});
	bindAs(m, "TextJoin", {{"textList", "list[str]"}, {"delimiter", "str"}}, "str", "Join text strings with delimiter.", [](Args &a) -> Value {
		std::string out, d = a.s(1);
		bool first = true;
		for (const auto &e : listOf(a.v(0), "textList", L)) {
			if (e.type != ValueType::STRING)
				throw TypeError("Raylib.text_join: textList holds strings", L);
			if (!first)
				out += d;
			out += e.asString();
			first = false;
		}
		return Value::String(out);
	});
	bindAs(m, "TextSplit", {{"text", "str"}, {"delimiter", "str"}}, "list[str]", "Split text into multiple strings at a one-character delimiter.", [](Args &a) -> Value {
		std::string t = a.s(0), d = a.s(1);
		if (d.size() != 1)
			throw ValueError("Raylib.text_split: the delimiter is one character", L);
		std::vector<Value> out;
		size_t start = 0;
		for (size_t i = 0; i <= t.size(); i++)
			if (i == t.size() || t[i] == d[0]) {
				out.push_back(Value::String(t.substr(start, i - start)));
				start = i + 1;
			}
		return Value::List(out);
	});

	// ---------------------------------------------------------------------------------------- models
	bindAs(m, "LoadModelFromMesh", {{"mesh", "Mesh"}}, "Model", "Load model from generated mesh (default material). The model takes the mesh: the Mesh object then shows the model's mesh.", [](Args &a) -> Value {
		needWindow("Mesh.to_model", L);
		auto mesh = objOf<Mesh>(a.v(0), Mesh_cls, L);
		if (!mesh->owned)
			throw ValueError("Mesh.to_model: this Mesh belongs to a Model already", L);
		Model mo = LoadModelFromMesh(*mesh->p);
		return Model_newShared(mo, a.v(0), L);
	});
	bindAs(m, "UpdateMeshBuffer", {{"mesh", "Mesh"}, {"index", "int"}, {"data", "list"}, {"offset", "int"}}, "None", "Update mesh vertex data in GPU for a specific buffer index: 0 vertices, 1 texcoords, 2 normals, 3 colors (bytes), 4 tangents, 5 texcoords2, 6 indices (ints), 7 bone indices (bytes), 8 bone weights; floats otherwise. offset is in bytes.", [](Args &a) -> Value {
		needWindow("Mesh.update_buffer", L);
		Mesh me = *Mesh_ptr(a.v(0), L);
		int idx = (int)a.i(1);
		if (idx < 0 || idx > 8 || !me.vboId)
			throw ValueError("Mesh.update_buffer: index must be from 0 to 8 of an uploaded mesh", L);
		std::string d;
		if (idx == 3 || idx == 7)
			d = bytesOf(a.v(2), "Mesh.update_buffer", L);
		else if (idx == 6) {
			auto s = shorts(a.v(2), L);
			d.assign((const char *)s.data(), s.size() * 2);
		} else {
			auto f = floatsOf(a.v(2), "data", L);
			d.assign((const char *)f.data(), f.size() * 4);
		}
		UpdateMeshBuffer(me, idx, d.data(), (int)d.size(), (int)a.i(3));
		return Value::None();
	});
	bindAs(m, "LoadMaterials", {{"fileName", "str"}}, "list[Material]", "Load materials from model file.", [](Args &a) -> Value {
		needWindow("Material.load_all", L);
		fileMustExist("Material.load_all", a.s(0), L);
		int n = 0;
		Material *ms = LoadMaterials(a.s(0).c_str(), &n);
		return Materials_new(ms, n, L);
	});
	bindAs(m, "LoadMaterialDefault", {}, "Material", "Load default material (Supports: DIFFUSE, SPECULAR, NORMAL maps).", [](Args &a) -> Value {
		needWindow("Material.default_material", L);
		return Material_default(LoadMaterialDefault(), L);
	});
	bindAs(m, "SetMaterialTexture", {{"material", "Material"}, {"mapType", "int"}, {"texture", "Texture"}}, "None", "Set texture for a material map type (MATERIAL_MAP_DIFFUSE, MATERIAL_MAP_SPECULAR...). The texture stays alive while the material uses it.", [](Args &a) -> Value {
		needWindow("Material.set_texture", L);
		int k = (int)a.i(1);
		if (k < 0 || k >= MAX_MATERIAL_MAPS)
			throw ValueError("Material.set_texture: mapType must be from 0 to " + std::to_string(MAX_MATERIAL_MAPS - 1), L);
		Value maps = fieldOf(a.v(0), "maps");
		const auto &e = listOf(maps, "Material.maps", L);
		if ((int)e.size() <= k || !isA(e[k], MaterialMap_cls))
			throw ValueError("Material.set_texture: the material has no map " + std::to_string(k), L);
		setField(e[k], "texture", a.v(2));
		Material_ptr(a.v(0), L); // reads the field into the material and keeps the texture
		return Value::None();
	});
	bindAs(m, "LoadModelAnimations", {{"fileName", "str"}}, "list[ModelAnimation]", "Load model animations from file.", [](Args &a) -> Value {
		fileMustExist("ModelAnimation.load", a.s(0), L);
		int n = 0;
		ModelAnimation *as = LoadModelAnimations(a.s(0).c_str(), &n);
		if (!as)
			return Value::List();
		return Animations_new(as, n, L);
	});

	// ----------------------------------------------------------------------------------------- audio
	bindAs(m, "LoadSoundAlias", {{"source", "Sound"}}, "Sound", "Create a new sound that shares the same sample data as the source sound; the source stays alive while the alias does.", [](Args &a) -> Value {
		auto tok = audio("Sound.alias", L);
		Sound s = LoadSoundAlias(*Sound_ptr(a.v(0), L));
		return Sound_alias(s, a.v(0), L);
	});
	bindAs(m, "UpdateSound", {{"sound", "Sound"}, {"data", "list[float]"}}, "None", "Update sound buffer with new data: interleaved samples from -1 to 1.", [](Args &a) -> Value {
		Sound s = *Sound_ptr(a.v(0), L);
		int frames = 0;
		std::string d = samplesFor(a.v(1), s.stream.sampleSize, s.stream.channels, frames, "Sound.update", L);
		if ((unsigned int)frames > s.frameCount)
			throw ValueError("Sound.update: more frames than the sound holds (" + std::to_string(s.frameCount) + ")", L);
		UpdateSound(s, d.data(), frames);
		return Value::None();
	});
	bindAs(m, "LoadWaveSamples", {{"wave", "Wave"}}, "list[float]", "Load samples data from wave as a list of floats (interleaved).", [](Args &a) -> Value {
		Wave w = *Wave_ptr(a.v(0), L);
		float *p = LoadWaveSamples(w);
		Value r = floats(p, (size_t)w.frameCount * w.channels);
		UnloadWaveSamples(p);
		return r;
	});
	bindAs(m, "LoadMusicStreamFromMemory", {{"fileType", "str"}, {"data", "list[int] | str"}}, "Music", "Load music stream from data (fileType \".ogg\", \".mp3\", ...). The data is kept while the music lives.", [](Args &a) -> Value {
		auto d = std::make_shared<std::string>(bytesArg(a.v(1), "Music.from_memory", L));
		auto tok = audio("Music.from_memory", L);
		Music mu = LoadMusicStreamFromMemory(a.s(0).c_str(), (const unsigned char *)d->data(), (int)d->size());
		Value r = Music_new(mu, "Music.from_memory", L);
		resHandle(r, Music_cls, L)->held["data"] = d;
		return r;
	});
	bindAs(m, "UpdateAudioStream", {{"stream", "AudioStream"}, {"data", "list[float]"}}, "None", "Update audio stream buffers with data: interleaved samples from -1 to 1, converted to the stream's sample size.", [](Args &a) -> Value {
		AudioStream s = *AudioStream_ptr(a.v(0), L);
		int frames = 0;
		std::string d = samplesFor(a.v(1), s.sampleSize, s.channels, frames, "AudioStream.update", L);
		UpdateAudioStream(s, d.data(), frames);
		return Value::None();
	});

	// --------------------------------------------------------------------------------------- raymath
	bindAs(m, "Vector3ToFloatV", {{"v", "Vector3 | list"}}, "list[float]", "Get Vector3 as float array.", [](Args &a) -> Value {
		float3 f = Vector3ToFloatV(Vector3_in(a.v(0), "v", L));
		return floats(f.v, 3);
	});
	bindAs(m, "MatrixToFloatV", {{"mat", "Matrix | list"}}, "list[float]", "Get float array of matrix data (16 floats, column by column).", [](Args &a) -> Value {
		float16 f = MatrixToFloatV(Matrix_in(a.v(0), "mat", L));
		return floats(f.v, 16);
	});
	bindAs(m, "QuaternionToAxisAngle", {{"q", "Vector4 | list"}, {"outAxis", "Vector3"}, {"outAngle?", "any"}}, "None", "Get the rotation angle and axis for a given quaternion: the axis is written into outAxis, the angle to the reference @outAngle.", [](Args &a) -> Value {
		Vector3 axis = Vector3_in(a.v(1), "outAxis", L);
		float angle = 0;
		QuaternionToAxisAngle(Vector4_in(a.v(0), "q", L), &axis, &angle);
		Vector3_back(a.v(1), axis);
		setRef(a, 2, Value::Float(angle));
		return Value::None();
	});

	// ------------------------------------------------------------------------------------------ rlgl
	bindAs(m, "rlMultMatrixf", {{"matf", "Matrix | list[float]"}}, "None", "Multiply the current matrix by another matrix (a Matrix or 16 floats, column by column).", [](Args &a) -> Value {
		needWindow("Rlgl.mult_matrixf", L);
		float16 f;
		if (isA(a.v(0), Matrix_cls))
			f = MatrixToFloatV(Matrix_in(a.v(0), "matf", L));
		else
			numsInto(f.v, 16, a.v(0), "matf", "", L);
		rlMultMatrixf(f.v);
		return Value::None();
	});
	bindAs(m, "rlGetShaderLocsDefault", {}, "list[int]", "Get default shader locations.", [](Args &a) -> Value {
		needWindow("Rlgl.shader_locs_default", L);
		return ints(rlGetShaderLocsDefault(), RL_MAX_SHADER_LOCATIONS);
	});
	bindAs(m, "rlLoadRenderBatch", {{"numBuffers", "int"}, {"bufferElements", "int"}}, "rlRenderBatch", "Load a render batch system.", [](Args &a) -> Value {
		needWindow("Raylib.rlRenderBatch", L);
		if (a.i(0) < 1 || a.i(1) < 1)
			throw ValueError("Raylib.rlRenderBatch: numBuffers and bufferElements must be at least 1", L);
		return rlRenderBatch_new(rlLoadRenderBatch((int)a.i(0), (int)a.i(1)), "Raylib.rlRenderBatch", L);
	});
	bindAs(m, "rlDrawRenderBatch", {{"batch", "rlRenderBatch"}}, "None", "Draw render batch data (Update->Draw->Reset).", [](Args &a) -> Value {
		needWindow("Rlgl.draw_render_batch", L);
		rlDrawRenderBatch(rlRenderBatch_ptr(a.v(0), L));
		rlRenderBatch_out(a.v(0));
		return Value::None();
	});
	bindAs(m, "rlSetRenderBatchActive", {{"batch", "rlRenderBatch | None"}}, "None", "Set the active render batch for rlgl (None for the default internal one). The batch stays alive while it is active.", [](Args &a) -> Value {
		needWindow("Rlgl.set_render_batch_active", L);
		if (!a.has(0)) {
			rlSetRenderBatchActive(nullptr);
			hold("batch", nullptr);
		} else {
			rlSetRenderBatchActive(rlRenderBatch_ptr(a.v(0), L));
			hold("batch", resHandle(a.v(0), rlRenderBatch_cls, L));
		}
		return Value::None();
	});
	bindAs(m, "rlLoadVertexBuffer", {{"buffer", "list"}, {"dynamic", "bool"}}, "int", "Load a vertex buffer object; buffer: numbers, each stored in 4 bytes (floats as 32-bit floats, ints as 32-bit ints).", [](Args &a) -> Value {
		needWindow("Rlgl.load_vertex_buffer", L);
		auto d = words(a.v(0), L);
		return Value::Int(rlLoadVertexBuffer(d.data(), (int)d.size(), a.b(1)));
	});
	bindAs(m, "rlLoadVertexBufferElement", {{"buffer", "list[int]"}, {"dynamic", "bool"}}, "int", "Load vertex buffer elements object: indices as unsigned shorts.", [](Args &a) -> Value {
		needWindow("Rlgl.load_vertex_buffer_element", L);
		auto d = shorts(a.v(0), L);
		return Value::Int(rlLoadVertexBufferElement(d.data(), (int)(d.size() * 2), a.b(1)));
	});
	bindAs(m, "rlUpdateVertexBuffer", {{"bufferId", "int"}, {"data", "list"}, {"offset", "int"}}, "None", "Update vertex buffer object data on GPU buffer (4 bytes per number; offset in bytes).", [](Args &a) -> Value {
		needWindow("Rlgl.update_vertex_buffer", L);
		auto d = words(a.v(1), L);
		rlUpdateVertexBuffer((unsigned int)a.i(0), d.data(), (int)d.size(), (int)a.i(2));
		return Value::None();
	});
	bindAs(m, "rlUpdateVertexBufferElements", {{"id", "int"}, {"data", "list[int]"}, {"offset", "int"}}, "None", "Update vertex buffer elements data on GPU buffer (unsigned shorts; offset in bytes).", [](Args &a) -> Value {
		needWindow("Rlgl.update_vertex_buffer_elements", L);
		auto d = shorts(a.v(1), L);
		rlUpdateVertexBufferElements((unsigned int)a.i(0), d.data(), (int)(d.size() * 2), (int)a.i(2));
		return Value::None();
	});
	bindAs(m, "rlSetVertexAttributeDefault", {{"locIndex", "int"}, {"value", "any"}, {"attribType", "int"}, {"count", "int"}}, "None", "Set vertex attribute default value (SHADER_ATTRIB_FLOAT, VEC2, VEC3, VEC4): count floats.", [](Args &a) -> Value {
		needWindow("Rlgl.set_vertex_attribute_default", L);
		std::vector<double> xs;
		flatten(a.v(1), xs, L);
		if ((long long)xs.size() < a.i(3) || a.i(3) < 1 || a.i(3) > 4)
			throw ValueError("Rlgl.set_vertex_attribute_default: give count (1 to 4) numbers", L);
		float f[4] = {0, 0, 0, 0};
		for (int i = 0; i < (int)a.i(3); i++)
			f[i] = (float)xs[i];
		rlSetVertexAttributeDefault((int)a.i(0), f, (int)a.i(2), (int)a.i(3));
		return Value::None();
	});
	bindAs(m, "rlDrawVertexArrayElements", {{"offset", "int"}, {"count", "int"}, {"buffer", "list[int] | None"}}, "None", "Draw vertex array elements; buffer None uses the bound element buffer (offset is in elements then).", [](Args &a) -> Value {
		needWindow("Rlgl.draw_vertex_array_elements", L);
		std::vector<unsigned short> d;
		if (a.has(2))
			d = shorts(a.v(2), L);
		rlDrawVertexArrayElements((int)a.i(0), (int)a.i(1), a.has(2) ? d.data() : nullptr);
		return Value::None();
	});
	bindAs(m, "rlDrawVertexArrayElementsInstanced", {{"offset", "int"}, {"count", "int"}, {"buffer", "list[int] | None"}, {"instances", "int"}}, "None", "Draw vertex array elements with instancing.", [](Args &a) -> Value {
		needWindow("Rlgl.draw_vertex_array_elements_instanced", L);
		std::vector<unsigned short> d;
		if (a.has(2))
			d = shorts(a.v(2), L);
		rlDrawVertexArrayElementsInstanced((int)a.i(0), (int)a.i(1), a.has(2) ? d.data() : nullptr, (int)a.i(3));
		return Value::None();
	});
	bindAs(m, "rlLoadTexture", {{"data", "list[int] | None"}, {"width", "int"}, {"height", "int"}, {"format", "int"}, {"mipmapCount", "int"}}, "int", "Load texture data (bytes in the format, or None for an empty texture); returns the texture id. Unload it with rlUnloadTexture.", [](Args &a) -> Value {
		needWindow("Rlgl.load_texture", L);
		std::string d;
		if (a.has(0))
			d = pixelsFor(a.v(0), (int)a.i(1), (int)a.i(2), (int)a.i(3), "Rlgl.load_texture", L);
		return Value::Int(rlLoadTexture(a.has(0) ? d.data() : nullptr, (int)a.i(1), (int)a.i(2), (int)a.i(3), (int)a.i(4)));
	});
	bindAs(m, "rlLoadTextureCubemap", {{"data", "list[int] | None"}, {"size", "int"}, {"format", "int"}, {"mipmapCount", "int"}}, "int", "Load texture cubemap data: six faces of size x size, one after the other.", [](Args &a) -> Value {
		needWindow("Rlgl.load_texture_cubemap", L);
		std::string d;
		if (a.has(0)) {
			d = bytesOf(a.v(0), "Rlgl.load_texture_cubemap", L);
			int need = 6 * GetPixelDataSize((int)a.i(1), (int)a.i(1), (int)a.i(2));
			if ((int)d.size() < need)
				throw ValueError("Rlgl.load_texture_cubemap: " + std::to_string(need) + " bytes are needed", L);
		}
		return Value::Int(rlLoadTextureCubemap(a.has(0) ? d.data() : nullptr, (int)a.i(1), (int)a.i(2), (int)a.i(3)));
	});
	bindAs(m, "rlUpdateTexture", {{"id", "int"}, {"offsetX", "int"}, {"offsetY", "int"}, {"width", "int"}, {"height", "int"}, {"format", "int"}, {"data", "list[int]"}}, "None", "Update texture with new data on GPU.", [](Args &a) -> Value {
		needWindow("Rlgl.update_texture", L);
		std::string d = pixelsFor(a.v(6), (int)a.i(3), (int)a.i(4), (int)a.i(5), "Rlgl.update_texture", L);
		rlUpdateTexture((unsigned int)a.i(0), (int)a.i(1), (int)a.i(2), (int)a.i(3), (int)a.i(4), (int)a.i(5), d.data());
		return Value::None();
	});
	bindAs(m, "rlGetGlTextureFormats", {{"format", "int"}}, "list[int]", "Get OpenGL internal formats: [glInternalFormat, glFormat, glType].", [](Args &a) -> Value {
		needWindow("Rlgl.gl_texture_formats", L);
		unsigned int i = 0, f = 0, t = 0;
		rlGetGlTextureFormats((int)a.i(0), &i, &f, &t);
		return Value::List({Value::Int(i), Value::Int(f), Value::Int(t)});
	});
	bindAs(m, "rlGenTextureMipmaps", {{"id", "int"}, {"width", "int"}, {"height", "int"}, {"format", "int"}, {"mipmaps?", "any"}}, "None", "Generate mipmap data for selected texture; the number of mipmaps goes to the reference @mipmaps.", [](Args &a) -> Value {
		needWindow("Rlgl.gen_texture_mipmaps", L);
		int mm = 0;
		rlGenTextureMipmaps((unsigned int)a.i(0), (int)a.i(1), (int)a.i(2), (int)a.i(3), &mm);
		setRef(a, 4, Value::Int(mm));
		return Value::None();
	});
	bindAs(m, "rlReadTexturePixels", {{"id", "int"}, {"width", "int"}, {"height", "int"}, {"format", "int"}}, "list[int]", "Read texture pixel data as bytes.", [](Args &a) -> Value {
		needWindow("Rlgl.read_texture_pixels", L);
		int n = GetPixelDataSize((int)a.i(1), (int)a.i(2), (int)a.i(3));
		void *p = rlReadTexturePixels((unsigned int)a.i(0), (int)a.i(1), (int)a.i(2), (int)a.i(3));
		Value r = bytesOut((unsigned char *)p, p ? n : 0);
		MemFree(p);
		return r;
	});
	bindAs(m, "rlReadScreenPixels", {{"width", "int"}, {"height", "int"}}, "list[int]", "Read screen pixel data (color buffer) as RGBA bytes.", [](Args &a) -> Value {
		needWindow("Rlgl.read_screen_pixels", L);
		if (a.i(0) < 1 || a.i(1) < 1)
			throw ValueError("Rlgl.read_screen_pixels: width and height must be positive", L);
		unsigned char *p = rlReadScreenPixels((int)a.i(0), (int)a.i(1));
		Value r = bytesOut(p, p ? (size_t)a.i(0) * a.i(1) * 4 : 0);
		MemFree(p);
		return r;
	});
	bindAs(m, "rlCopyFramebuffer", {{"x", "int"}, {"y", "int"}, {"width", "int"}, {"height", "int"}, {"format", "int"}}, "list[int]", "Copy framebuffer pixel data to memory: the bytes are returned.", [](Args &a) -> Value {
		needWindow("Rlgl.copy_framebuffer", L);
		int n = GetPixelDataSize((int)a.i(2), (int)a.i(3), (int)a.i(4));
		if (n <= 0)
			throw ValueError("Rlgl.copy_framebuffer: width, height and format give no data", L);
		std::vector<unsigned char> buf(n);
		rlCopyFramebuffer((int)a.i(0), (int)a.i(1), (int)a.i(2), (int)a.i(3), (int)a.i(4), buf.data());
		return bytesOut(buf.data(), n);
	});
	bindAs(m, "rlSetUniform", {{"locIndex", "int"}, {"value", "any"}, {"uniformType", "int"}, {"count", "int"}}, "None", "Set shader value uniform (RL_SHADER_UNIFORM_*): count elements, as SetShaderValueV.", [](Args &a) -> Value {
		needWindow("Rlgl.set_uniform", L);
		auto d = uniformData(a.v(1), (int)a.i(2), (int)a.i(3), L);
		rlSetUniform((int)a.i(0), d.data(), (int)a.i(2), (int)a.i(3));
		return Value::None();
	});
	bindAs(m, "rlSetShader", {{"id", "int"}, {"locs", "list[int]"}}, "None", "Set shader currently active (id and locations).", [](Args &a) -> Value {
		needWindow("Rlgl.set_shader", L);
		static std::vector<int> locs; // rlgl keeps the pointer
		locs = intsOf(a.v(1), "locs", L);
		locs.resize(RL_MAX_SHADER_LOCATIONS, -1);
		rlSetShader((unsigned int)a.i(0), locs.data());
		return Value::None();
	});
	bindAs(m, "rlLoadShaderBuffer", {{"size", "int"}, {"data", "list | None"}, {"usageHint", "int"}}, "int", "Load shader storage buffer object (SSBO) of size bytes, filled from data (4 bytes per number) or zeros.", [](Args &a) -> Value {
		needWindow("Rlgl.load_shader_buffer", L);
		if (a.i(0) < 0)
			throw ValueError("Rlgl.load_shader_buffer: size must not be negative", L);
		std::vector<unsigned char> d;
		if (a.has(1)) {
			d = words(a.v(1), L);
			if ((long long)d.size() > a.i(0))
				throw ValueError("Rlgl.load_shader_buffer: the data is larger than size", L);
			d.resize((size_t)a.i(0));
		}
		return Value::Int(rlLoadShaderBuffer((unsigned int)a.i(0), a.has(1) ? d.data() : nullptr, (int)a.i(2)));
	});
	bindAs(m, "rlUpdateShaderBuffer", {{"id", "int"}, {"data", "list"}, {"offset", "int"}}, "None", "Update SSBO buffer data (4 bytes per number; offset in bytes).", [](Args &a) -> Value {
		needWindow("Rlgl.update_shader_buffer", L);
		auto d = words(a.v(1), L);
		rlUpdateShaderBuffer((unsigned int)a.i(0), d.data(), (unsigned int)d.size(), (unsigned int)a.i(2));
		return Value::None();
	});
	bindAs(m, "rlReadShaderBuffer", {{"id", "int"}, {"count", "int"}, {"offset", "int"}}, "list[int]", "Read SSBO buffer data (GPU->CPU): count bytes from offset.", [](Args &a) -> Value {
		needWindow("Rlgl.read_shader_buffer", L);
		if (a.i(1) < 0 || a.i(2) < 0 || a.i(1) + a.i(2) > rlGetShaderBufferSize((unsigned int)a.i(0)))
			throw ValueError("Rlgl.read_shader_buffer: count and offset go past the buffer", L);
		std::vector<unsigned char> buf((size_t)a.i(1));
		rlReadShaderBuffer((unsigned int)a.i(0), buf.data(), (unsigned int)a.i(1), (unsigned int)a.i(2));
		return bytesOut(buf.data(), buf.size());
	});

	// ----------------------------------------------------------------------------------------- raygui
	bindAs(m, "GuiSetFont", {{"font", "Font"}}, "None", "Set gui custom font (global state). The font stays alive while it is set.", [](Args &a) -> Value {
		needWindow("Gui.set_font", L);
		GuiSetFont(*Font_ptr(a.v(0), L));
		hold("guifont", resHandle(a.v(0), Font_cls, L));
		return Value::None();
	});
	bindAs(m, "GuiGetFont", {}, "Font", "Get gui custom font (global state).", [](Args &a) -> Value {
		needWindow("Gui.font", L);
		Font f = GuiGetFont();
		Value r = Font_default();
		*objOf<Font>(r, Font_cls, L)->p = f; // a view: not unloaded through this object
		Font_out(r);
		return r;
	});
	bindAs(m, "GuiGetIcons", {}, "list[int]", "Get raygui icons data: 8 ints of 32 bits per 16x16 icon.", [](Args &) -> Value {
		unsigned int *p = GuiGetIcons();
		std::vector<Value> out;
		for (int i = 0; i < RAYGUI_ICON_MAX_ICONS * YRAY_ICON_DATA_ELEMENTS; i++)
			out.push_back(Value::Int(p[i]));
		return Value::List(out);
	});
	auto iconNames = [](char **names) {
		std::vector<Value> out;
		if (names) {
			for (int i = 0; i < RAYGUI_ICON_MAX_ICONS; i++) {
				out.push_back(Value::String(names[i] ? names[i] : ""));
				MemFree(names[i]);
			}
			MemFree(names);
		}
		return Value::List(out);
	};
	bindAs(m, "GuiLoadIcons", {{"fileName", "str"}, {"loadIconsName", "bool"}}, "list[str]", "Load raygui icons file (.rgi) into internal icons data; returns the icon names when loadIconsName is true.", [iconNames](Args &a) -> Value {
		fileMustExist("Gui.load_icons", a.s(0), L);
		return iconNames(GuiLoadIcons(a.s(0).c_str(), a.b(1)));
	});
	bindAs(m, "GuiLoadIconsFromMemory", {{"fileData", "list[int] | str"}, {"loadIconsName", "bool"}}, "list[str]", "Load icons from memory (.rgi data); returns the icon names when loadIconsName is true.", [iconNames](Args &a) -> Value {
		std::string d = bytesArg(a.v(0), "Gui.load_icons_from_memory", L);
		return iconNames(GuiLoadIconsFromMemory((const unsigned char *)d.data(), (int)d.size(), a.b(1)));
	});
	bindAs(m, "GuiTextBox", {{"bounds", "Rectangle | list"}, {"text", "any"}, {"textSize", "int"}, {"editMode", "bool"}}, "int", "Text Box control, updates input text: text is a reference (@text) to a str of at most textSize - 1 bytes.", [](Args &a) -> Value {
		needWindow("Gui.text_box", L);
		Value t = deref(a.v(1));
		if (t.type != ValueType::STRING)
			throw TypeError("Gui.text_box: text must be a str (pass @text to get the edits)", L);
		if (a.i(2) < 1 || a.i(2) > 1 << 20)
			throw ValueError("Gui.text_box: textSize must be from 1 to 1048576", L);
		std::vector<char> buf((size_t)a.i(2), '\0');
		std::string s = t.asString().substr(0, (size_t)a.i(2) - 1);
		memcpy(buf.data(), s.data(), s.size());
		int r = GuiTextBox(Rectangle_in(a.v(0), "bounds", L), buf.data(), (int)a.i(2), a.b(3));
		writeBack(a.v(1), Value::String(buf.data()));
		return Value::Int(r);
	});
	bindAs(m, "GuiValueBoxFloat", {{"bounds", "Rectangle | list"}, {"text", "str | None"}, {"textValue", "any"}, {"value", "any"}, {"editMode", "bool"}}, "int", "Value box control for float values: textValue (@str, the text being edited) and value (@float) are references.", [](Args &a) -> Value {
		needWindow("Gui.value_box_float", L);
		char buf[33] = {0};
		Value tv = deref(a.v(2));
		std::string s = tv.type == ValueType::STRING ? tv.asString().substr(0, 32) : "";
		memcpy(buf, s.data(), s.size());
		float v = (float)num(deref(a.v(3)), "value", "", L);
		std::string t = a.has(1) ? a.s(1) : "";
		int r = GuiValueBoxFloat(Rectangle_in(a.v(0), "bounds", L), a.has(1) ? t.c_str() : nullptr, buf, &v, a.b(4));
		writeBack(a.v(2), Value::String(buf));
		writeBack(a.v(3), Value::Float(v));
		return Value::Int(r);
	});
	auto listEx = [](const char *name, int (*f)(Rectangle, char **, int, int *, int *, int *)) {
		return [name, f](Args &a) -> Value {
			needWindow(name, L);
			std::vector<std::string> items;
			for (const auto &e : listOf(a.v(1), "text", L)) {
				if (e.type != ValueType::STRING)
					throw TypeError(std::string(name) + ": text is a list of str", L);
				items.push_back(e.asString());
			}
			std::vector<const char *> ptrs;
			for (auto &s : items)
				ptrs.push_back(s.c_str());
			int x = refInt(a, 2), act = refInt(a, 3), focus = refInt(a, 4);
			int r = f(Rectangle_in(a.v(0), "bounds", L), const_cast<char **>(ptrs.data()), (int)ptrs.size(), &x, &act, &focus);
			setRef(a, 2, Value::Int(x));
			setRef(a, 3, Value::Int(act));
			setRef(a, 4, Value::Int(focus));
			return Value::Int(r);
		};
	};
	bindAs(m, "GuiListViewEx", {{"bounds", "Rectangle | list"}, {"text", "list[str]"}, {"scrollIndex", "any"}, {"active", "any"}, {"focus", "any"}}, "int", "List View with extended parameters: scrollIndex, active and focus are references (@x).", listEx("Gui.list_view_ex", GuiListViewEx));
	bindAs(m, "GuiTabBarEx", {{"bounds", "Rectangle | list"}, {"text", "list[str]"}, {"hscroll", "any"}, {"active", "any"}, {"focus", "any"}}, "int", "Tab Bar control with extended parameters: hscroll, active and focus are references (@x).", listEx("Gui.tab_bar_ex", GuiTabBarEx));
	bindAs(m, "GuiTextInputBox", {{"bounds", "Rectangle | list"}, {"title", "str | None"}, {"message", "str | None"}, {"text", "any"}, {"textSize", "int"}, {"btnText", "str | None"}, {"btnActive", "any"}, {"secretViewActive", "any"}}, "int", "Text Input Box control, asks for text: text (@str), btnActive (@int) and secretViewActive (@bool, or None) are references.", [](Args &a) -> Value {
		needWindow("Gui.text_input_box", L);
		if (a.i(4) < 1 || a.i(4) > 1 << 20)
			throw ValueError("Gui.text_input_box: textSize must be from 1 to 1048576", L);
		Value t = deref(a.v(3));
		std::vector<char> buf((size_t)a.i(4), '\0');
		std::string s = t.type == ValueType::STRING ? t.asString().substr(0, (size_t)a.i(4) - 1) : "";
		memcpy(buf.data(), s.data(), s.size());
		std::string ti = a.has(1) ? a.s(1) : "", me = a.has(2) ? a.s(2) : "", bt = a.has(5) ? a.s(5) : "";
		int act = refInt(a, 6);
		bool secret = a.has(7) && truth(deref(a.v(7)), "secretViewActive", "", L);
		int r = GuiTextInputBox(Rectangle_in(a.v(0), "bounds", L), a.has(1) ? ti.c_str() : nullptr, a.has(2) ? me.c_str() : nullptr, buf.data(), (int)a.i(4), a.has(5) ? bt.c_str() : nullptr, &act, a.has(7) ? &secret : nullptr);
		writeBack(a.v(3), Value::String(buf.data()));
		setRef(a, 6, Value::Int(act));
		if (a.has(7))
			setRef(a, 7, Value::Bool(secret));
		return Value::Int(r);
	});
}

// printf-style formatting for TextFormat
static std::string format(const std::string &fmt, const std::vector<Value> &args, int l, int c) {
	std::string out;
	size_t ai = 0;
	for (size_t i = 0; i < fmt.size(); i++) {
		if (fmt[i] != '%') {
			out += fmt[i];
			continue;
		}
		if (i + 1 < fmt.size() && fmt[i + 1] == '%') {
			out += '%';
			i++;
			continue;
		}
		size_t j = i + 1;
		while (j < fmt.size() && strchr("-+ #0", fmt[j]))
			j++;
		while (j < fmt.size() && (isdigit((unsigned char)fmt[j]) || fmt[j] == '.'))
			j++;
		while (j < fmt.size() && strchr("hlLqjzt", fmt[j]))
			j++;
		if (j >= fmt.size())
			throw ValueError("Raylib.text_format: the format ends inside a specifier", l, c);
		char conv = fmt[j];
		std::string spec = fmt.substr(i, j - i);
		std::string flags;
		for (char ch : spec)
			if (!strchr("hlLqjzt", ch))
				flags += ch;
		if (ai >= args.size())
			throw ValueError("Raylib.text_format: more specifiers than values", l, c);
		const Value &v = args[ai++];
		char buf[512];
		switch (conv) {
		case 'd': case 'i': snprintf(buf, sizeof buf, (flags + "lld").c_str(), (long long)num(v, "Raylib.text_format", "", l, c)); break;
		case 'u': case 'x': case 'X': case 'o': snprintf(buf, sizeof buf, (flags + "ll" + conv).c_str(), (unsigned long long)(long long)num(v, "Raylib.text_format", "", l, c)); break;
		case 'f': case 'F': case 'e': case 'E': case 'g': case 'G': snprintf(buf, sizeof buf, (flags + conv).c_str(), num(v, "Raylib.text_format", "", l, c)); break;
		case 'c': snprintf(buf, sizeof buf, (flags + "c").c_str(), (int)num(v, "Raylib.text_format", "", l, c)); break;
		case 's': {
			std::string s = v.type == ValueType::STRING ? v.asString() : "";
			if (v.type != ValueType::STRING)
				throw TypeError("Raylib.text_format: %s needs a str", l, c);
			std::vector<char> big(s.size() + 512);
			snprintf(big.data(), big.size(), (flags + "s").c_str(), s.c_str());
			out += big.data();
			i = j;
			continue;
		}
		default: throw ValueError(std::string("Raylib.text_format: unknown specifier %") + conv, l, c);
		}
		out += buf;
		i = j;
	}
	return out;
}
} // namespace yray
