/**************************************************************************/
/*  editor_property_name_processor.cpp                                    */

#include "editor_property_name_processor.h"

#include "core/string/translation_system.h"
#include "editor/inspector/editor_plain_names.h"
#include "editor/settings/editor_settings.h"

namespace {

// How a segment of a property name is written when a capital first letter is
// not enough.
const struct {
	const char *segment;
	const char32_t *label;
} REMAPS[] = {
	{ "2d", U"2D" },
	{ "3d", U"3D" },
	{ "4d", U"4D" },
	{ "aa", U"AA" },
	{ "aabb", U"AABB" },
	{ "adb", U"ADB" },
	{ "actool", U"actool" },
	{ "ao", U"AO" },
	{ "androidxr", U"AndroidXR" },
	{ "api", U"API" },
	{ "apk", U"APK" },
	{ "arm32", U"arm32" },
	{ "arm64", U"arm64" },
	{ "arm64-v8a", U"arm64-v8a" },
	{ "armeabi-v7a", U"armeabi-v7a" },
	{ "arvr", U"ARVR" },
	{ "astc", U"ASTC" },
	{ "bbcode", U"BBCode" },
	{ "bg", U"BG" },
	{ "bidi", U"BiDi" },
	{ "bp", U"BP" },
	{ "bpc", U"BPC" },
	{ "bpm", U"BPM" },
	{ "bptc", U"BPTC" },
	{ "bvh", U"BVH" },
	{ "ca", U"CA" },
	{ "colr", U"COLR" },
	{ "ccdik", U"CCDIK" },
	{ "cd", U"CD" },
	{ "cpu", U"CPU" },
	{ "csg", U"CSG" },
	{ "d3d12", U"D3D12" },
	{ "db", U"dB" },
	{ "dof", U"DoF" },
	{ "dpi", U"DPI" },
	{ "dtls", U"DTLS" },
	{ "eol", U"EOL" },
	{ "erp", U"ERP" },
	{ "etc2", U"ETC2" },
	{ "fabrik", U"FABRIK" },
	{ "fbx", U"FBX" },
	{ "fbx2gltf", U"FBX2glTF" },
	{ "fft", U"FFT" },
	{ "fg", U"FG" },
	{ "filesystem", U"FileSystem" },
	{ "fov", U"FOV" },
	{ "fps", U"FPS" },
	{ "fs", U"FS" },
	{ "fsr", U"FSR" },
	{ "fxaa", U"FXAA" },
	{ "ggx", U"GGX" },
	{ "gi", U"GI" },
	{ "gl", U"GL" },
	{ "glb", U"GLB" },
	{ "gles", U"GLES" },
	{ "gles2", U"GLES2" },
	{ "gles3", U"GLES3" },
	{ "gltf", U"glTF" },
	{ "gridmap", U"GridMap" },
	{ "gpu", U"GPU" },
	{ "gui", U"GUI" },
	{ "guid", U"GUID" },
	{ "hdr", U"HDR" },
	{ "hidpi", U"hiDPI" },
	{ "hipass", U"High-pass" },
	{ "hl", U"HL" },
	{ "hsv", U"HSV" },
	{ "html", U"HTML" },
	{ "http", U"HTTP" },
	{ "id", U"ID" },
	{ "ids", U"IDs" },
	{ "igd", U"IGD" },
	{ "ik", U"IK" },
	{ "image@2x", U"Image @2x" },
	{ "image@3x", U"Image @3x" },
	{ "ime", U"IME" },
	{ "iod", U"IOD" },
	{ "ios", U"iOS" },
	{ "ip", U"IP" },
	{ "ipad", U"iPad" },
	{ "iphone", U"iPhone" },
	{ "ipv6", U"IPv6" },
	{ "ir", U"IR" },
	{ "itunes", U"iTunes" },
	{ "jit", U"JIT" },
	{ "k1", U"K1" },
	{ "k2", U"K2" },
	{ "kb", U"(KB)" }, // Unit.
	{ "lcd", U"LCD" },
	{ "ldr", U"LDR" },
	{ "linuxbsd", U"Linux/*BSD" },
	{ "lod", U"LOD" },
	{ "lods", U"LODs" },
	{ "loongarch64", U"loongarch64" },
	{ "lowpass", U"Low-pass" },
	{ "macos", U"macOS" },
	{ "mb", U"(MB)" }, // Unit.
	{ "mjpeg", U"MJPEG" },
	{ "mms", U"MMS" },
	{ "ms", U"(ms)" }, // Unit
	{ "msaa", U"MSAA" },
	{ "msdf", U"MSDF" },
	// "msec" is left alone because AudioEffectReverb has a property of that name.
	{ "navmesh", U"NavMesh" },
	{ "nfc", U"NFC" },
	{ "ogv", U"OGV" },
	{ "oidn", U"OIDN" },
	{ "ok", U"OK" },
	{ "opengl", U"OpenGL" },
	{ "opengl3", U"OpenGL 3" },
	{ "opentype", U"OpenType" },
	{ "openxr", U"OpenXR" },
	{ "osslsigncode", U"osslsigncode" },
	{ "path3d", U"Path3D" },
	{ "pck", U"PCK" },
	{ "png", U"PNG" },
	{ "po2", U"(Power of 2)" }, // Unit.
	{ "ppc64", U"ppc64" },
	{ "pvrtc", U"PVRTC" },
	{ "pvs", U"PVS" },
	{ "rcodesign", U"rcodesign" },
	{ "rdo", U"RDO" },
	{ "rgb", U"RGB" },
	{ "rid", U"RID" },
	{ "rmb", U"RMB" },
	{ "rpc", U"RPC" },
	{ "rv64", U"rv64" },
	{ "s3tc", U"S3TC" },
	{ "scp", U"SCP" },
	{ "scrcpy", U"scrcpy" },
	{ "sdf", U"SDF" },
	{ "sdfgi", U"SDFGI" },
	{ "sdk", U"SDK" },
	{ "sec", U"(sec)" }, // Unit.
	{ "signtool", U"signtool" },
	{ "smaa", U"SMAA" },
	{ "sms", U"SMS" },
	{ "srgb", U"sRGB" },
	{ "ssao", U"SSAO" },
	{ "ssh", U"SSH" },
	{ "ssil", U"SSIL" },
	{ "ssl", U"SSL" },
	{ "sss", U"SSS" },
	{ "stderr", U"stderr" },
	{ "stdout", U"stdout" },
	{ "sv", U"SV" },
	{ "svg", U"SVG" },
	{ "taa", U"TAA" },
	{ "tcp", U"TCP" },
	{ "textfile", U"TextFile" },
	{ "tls", U"TLS" },
	{ "tv", U"TV" },
	{ "tvos", U"tvOS" },
	{ "uastc", U"UASTC" },
	{ "ui", U"UI" },
	{ "uri", U"URI" },
	{ "url", U"URL" },
	{ "urls", U"URLs" },
	{ "us", U"(µs)" }, // Unit.
	{ "usb", U"USB" },
	{ "usec", U"(µsec)" }, // Unit.
	{ "uid", U"UID" },
	{ "uuid", U"UUID" },
	{ "uv", U"UV" },
	{ "uv1", U"UV1" },
	{ "uv2", U"UV2" },
	{ "vector2", U"Vector2" },
	{ "visionos", U"visionOS" },
	{ "vpn", U"VPN" },
	{ "vram", U"VRAM" },
	{ "vrs", U"VRS" },
	{ "vsync", U"V-Sync" },
	{ "wap", U"WAP" },
	{ "webp", U"WebP" },
	{ "webrtc", U"WebRTC" },
	{ "websocket", U"WebSocket" },
	{ "wintab", U"WinTab" },
	{ "winink", U"Windows Ink" },
	{ "wifi", U"Wi-Fi" },
	{ "x86", U"x86" },
	{ "x86_32", U"x86_32" },
	{ "x86_64", U"x86_64" },
	{ "xr", U"XR" },
	{ "xray", U"X-Ray" },
	{ "xy", U"XY" },
	{ "xz", U"XZ" },
	{ "yz", U"YZ" },
};

// Articles, conjunctions and prepositions, which stay in lower case inside a name.
const char *const STOP_WORDS[] = {
	"a", "an", "and", "as", "at", "by", "for", "in", "not", "of", "on", "or", "over", "per", "the", "then", "to", "with"
};

// Names that read differently depending on the property. The property is a full
// path, or "Class::path" where the path alone does not tell the uses apart.
const struct {
	const char *name;
	const char *property;
	const char *context;
} CONTEXTS[] = {
	{ "force", "constant_force", "Physics" },
	{ "force", "force/8_bit", "Enforce" },
	{ "force", "force/mono", "Enforce" },
	{ "force", "force/max_rate", "Enforce" },
	{ "force", "force/max_rate_hz", "Enforce" },
	{ "normal", "theme_override_styles/normal", "Ordinary" },
	{ "normal", "TextureButton::texture_normal", "Ordinary" },
	{ "normal", "Decal::texture_normal", "Geometry" },
	{ "normal", "detail_normal", "Geometry" },
	{ "normal", "normal", "Geometry" },
};

} // namespace

EditorPropertyNameProcessor *EditorPropertyNameProcessor::singleton = nullptr;

EditorPropertyNameProcessor::Style EditorPropertyNameProcessor::get_default_inspector_style() {
	if (!EditorSettings::get_singleton()) {
		return STYLE_CAPITALIZED;
	}
	const Style style = (Style)GET_EDITOR_SETTING("interface/inspector/default_property_name_style").operator int();
	if (style == STYLE_LOCALIZED && !is_localization_available()) {
		return STYLE_CAPITALIZED;
	}
	return style;
}

EditorPropertyNameProcessor::Style EditorPropertyNameProcessor::get_settings_style() {
	if (!EditorSettings::get_singleton()) {
		return STYLE_LOCALIZED;
	}
	const bool translate = GET_EDITOR_SETTING("interface/editor/localization/localize_settings");
	return translate ? STYLE_LOCALIZED : STYLE_CAPITALIZED;
}

EditorPropertyNameProcessor::Style EditorPropertyNameProcessor::get_tooltip_style(Style in_style) {
	return in_style == STYLE_LOCALIZED ? STYLE_CAPITALIZED : STYLE_LOCALIZED;
}

bool EditorPropertyNameProcessor::is_localization_available() {
	// Only English ships, so there is no language to localize into.
	return false;
}

String EditorPropertyNameProcessor::_capitalize_name(const String &in_name_arg) const {
	HashMap<String, String>::ConstIterator cached = capitalize_string_cache.find(in_name_arg);
	if (cached) {
		return cached->value;
	}

	Vector<String> parts = in_name_arg.split("_", false);
	for (int i = 0; i < parts.size(); i++) {
		// Articles/conjunctions/prepositions which should only be capitalized when not at beginning and end.
		if (i > 0 && i + 1 < parts.size() && stop_words.has(parts[i])) {
			continue;
		}
		HashMap<String, String>::ConstIterator remap = capitalize_string_remaps.find(parts[i]);
		if (remap) {
			parts.write[i] = remap->value;
		} else {
			parts.write[i] = parts[i].capitalize();
		}
	}
	const String capitalized = String(" ").join(parts);

	capitalize_string_cache[in_name_arg] = capitalized;
	return capitalized;
}

StringName EditorPropertyNameProcessor::_get_context(const String &in_name_arg, const String &in_property, const StringName &in_class) const {
	if (in_property.is_empty() && in_class == StringName()) {
		return StringName();
	}
	const HashMap<String, StringName> *context_map = translation_contexts.getptr(in_name_arg);
	if (context_map == nullptr) {
		return StringName();
	}
	// It's expected that full property path is enough to distinguish between usages.
	// In case a class name is needed, all usages should be prefixed with the class name.
	const StringName *context = context_map->getptr(in_property);
	if (context == nullptr && in_class != StringName()) {
		context = context_map->getptr(String(in_class) + "::" + in_property);
	}
	if (context == nullptr) {
		return StringName();
	}
	return *context;
}

String EditorPropertyNameProcessor::_get_words(const String &in_name_arg, const String &in_path) const {
	const String plain = EditorPlainNames::get_segment_name(in_name_arg, in_path);
	return plain.is_empty() ? _capitalize_name(in_name_arg) : plain;
}

String EditorPropertyNameProcessor::process_name(const String &in_name_arg, Style in_style, const String &in_property, const StringName &in_class) const {
	switch (in_style) {
		case STYLE_RAW: {
			return in_name_arg;
		} break;

		case STYLE_CAPITALIZED: {
			return _get_words(in_name_arg, in_property);
		} break;

		case STYLE_LOCALIZED: {
			const String capitalized = _get_words(in_name_arg, in_property);
			if (TranslationSystem::get_singleton()) {
				return TranslationSystem::get_singleton()->get_property_domain()->translate(capitalized, _get_context(in_name_arg, in_property, in_class));
			}
			return capitalized;
		} break;
	}
	RETURN_VALUE_AFTER_ERROR_MSG(in_name_arg, "Unexpected property name style.");
}

String EditorPropertyNameProcessor::translate_group_name(const String &in_name_arg) const {
	if (TranslationSystem::get_singleton()) {
		return TranslationSystem::get_singleton()->get_property_domain()->translate(in_name_arg, StringName());
	}
	return in_name_arg;
}

EditorPropertyNameProcessor::EditorPropertyNameProcessor() {
	RETURN_IF(singleton != nullptr);
	singleton = this;

	for (const auto &remap : REMAPS) {
		capitalize_string_remaps[remap.segment] = remap.label;
	}
	for (const char *word : STOP_WORDS) {
		stop_words.push_back(word);
	}
	for (const auto &row : CONTEXTS) {
		translation_contexts[row.name][row.property] = row.context;
	}
}

EditorPropertyNameProcessor::~EditorPropertyNameProcessor() {
	singleton = nullptr;
}
