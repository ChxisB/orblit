/**************************************************************************/
/*  engine.cpp                                                            */

#include "engine.h"

#include "core/config/project_settings.h"
#include "core/core_globals.h"
#include "core/license.gen.h"
#include "core/object/object.h"
#include "core/version.h"
#ifdef RD_ENABLED
#include "systems/rendering/rendering_device.h"
#endif // RD_ENABLED

void Engine::_update_time_scale() {
	_time_scale = _user_time_scale * _game_time_scale;
	user_ips = MAX(1, ips * _user_time_scale);
	max_user_physics_steps_per_frame = MAX(max_physics_steps_per_frame, max_physics_steps_per_frame * _user_time_scale);
}

void Engine::set_physics_ticks_per_second(int in_ips) {
	RETURN_IF_MSG(in_ips <= 0, "Engine iterations per second must be greater than 0.");
	ips = in_ips;
	_update_time_scale();
}

int Engine::get_physics_ticks_per_second() const {
	return ips;
}

int Engine::get_user_physics_ticks_per_second() const {
	return user_ips;
}

void Engine::set_max_physics_steps_per_frame(int in_max_physics_steps) {
	RETURN_IF_MSG(in_max_physics_steps <= 0, "Maximum number of physics steps per frame must be greater than 0.");
	max_physics_steps_per_frame = in_max_physics_steps;
	_update_time_scale();
}

int Engine::get_max_physics_steps_per_frame() const {
	return max_physics_steps_per_frame;
}

int Engine::get_user_max_physics_steps_per_frame() const {
	return max_user_physics_steps_per_frame;
}

void Engine::set_physics_jitter_fix(double in_threshold) {
	if (in_threshold < 0) {
		in_threshold = 0;
	}
	physics_jitter_fix = in_threshold;
}

double Engine::get_physics_jitter_fix() const {
	return physics_jitter_fix;
}

void Engine::set_max_fps(int in_fps) {
	_max_fps = in_fps > 0 ? in_fps : 0;

#ifdef RD_ENABLED
	RenderingDevice *rd = RenderingDevice::get_singleton();
	if (rd) {
		rd->_set_max_fps(_max_fps);
	}
#endif // RD_ENABLED
}

int Engine::get_max_fps() const {
	return _max_fps;
}

void Engine::set_audio_output_latency(int in_msec) {
	_audio_output_latency = in_msec > 1 ? in_msec : 1;
}

int Engine::get_audio_output_latency() const {
	return _audio_output_latency;
}

void Engine::increment_frames_drawn() {
	if (frame_system_synced) {
		system_syncs++;
	} else {
		system_syncs = 0;
	}
	frame_system_synced = false;

	frames_drawn++;
}

uint64_t Engine::get_frames_drawn() {
	return frames_drawn;
}

void Engine::set_frame_delay(uint32_t in_msec) {
	_frame_delay = in_msec;
}

uint32_t Engine::get_frame_delay() const {
	return _frame_delay;
}

void Engine::set_time_scale(double in_scale) {
	_game_time_scale = in_scale;
	_update_time_scale();
}

double Engine::get_time_scale() const {
	return freeze_time_scale ? 0.0 : _game_time_scale;
}

void Engine::set_user_time_scale(double in_scale) {
	_user_time_scale = in_scale;
	_update_time_scale();
}

double Engine::get_effective_time_scale() const {
	return freeze_time_scale ? 0.0 : _time_scale;
}

double Engine::get_unfrozen_time_scale() const {
	return _time_scale;
}

Dictionary Engine::get_version_info() const {
	Dictionary dict;
	dict["major"] = ORBLIT_VERSION_MAJOR;
	dict["minor"] = ORBLIT_VERSION_MINOR;
	dict["patch"] = ORBLIT_VERSION_PATCH;
	dict["hex"] = ORBLIT_VERSION_HEX;
	dict["status"] = ORBLIT_VERSION_STATUS;
	dict["build"] = ORBLIT_VERSION_BUILD;

	String hash = String(ORBLIT_VERSION_HASH);
	dict["hash"] = hash.is_empty() ? String("unknown") : hash;

	dict["timestamp"] = ORBLIT_VERSION_TIMESTAMP;

	String stringver = String(dict["major"]) + "." + String(dict["minor"]);
	if ((int)dict["patch"] != 0) {
		stringver += "." + String(dict["patch"]);
	}
	stringver += "-" + String(dict["status"]) + " (" + String(dict["build"]) + ")";
	dict["string"] = stringver;

	return dict;
}

String Engine::get_license_text() const {
	return String(ORBLIT_LICENSE_TEXT);
}

String Engine::get_architecture_name() const {
#if defined(__x86_64) || defined(__x86_64__) || defined(__amd64__) || defined(_M_X64)
	return "x86_64";
#elif defined(__i386) || defined(__i386__) || defined(_M_IX86)
	return "x86_32";
#elif defined(__aarch64__) || defined(_M_ARM64) || defined(_M_ARM64EC)
	return "arm64";
#elif defined(__arm__) || defined(_M_ARM)
	return "arm32";
#elif defined(__riscv)
	return "rv64";
#elif defined(__powerpc64__)
	return "ppc64";
#elif defined(__loongarch64)
	return "loongarch64";
#elif defined(__wasm64__)
	return "wasm64";
#elif defined(__wasm32__)
	return "wasm32";
#endif
}

bool Engine::is_abort_on_gpu_errors_enabled() const {
	return abort_on_gpu_errors;
}

int32_t Engine::get_gpu_index() const {
	return gpu_idx;
}

bool Engine::is_validation_layers_enabled() const {
	return use_validation_layers;
}

bool Engine::is_generate_spirv_debug_info_enabled() const {
	return generate_spirv_debug_info;
}

bool Engine::is_extra_gpu_memory_tracking_enabled() const {
	return extra_gpu_memory_tracking;
}

#if defined(DEBUG_ENABLED) || defined(DEV_ENABLED)
bool Engine::is_accurate_breadcrumbs_enabled() const {
	return accurate_breadcrumbs;
}
#endif

void Engine::set_print_to_stdout(bool in_enabled) {
	CoreGlobals::print_line_enabled = in_enabled;
}

bool Engine::is_printing_to_stdout() const {
	return CoreGlobals::print_line_enabled;
}

void Engine::set_print_error_messages(bool in_enabled) {
	CoreGlobals::print_error_enabled = in_enabled;
}

bool Engine::is_printing_error_messages() const {
	return CoreGlobals::print_error_enabled;
}

void Engine::print_header(const String &in_string_arg) const {
	if (_print_header) {
		print_line(in_string_arg);
	}
}

void Engine::print_header_rich(const String &in_string_arg) const {
	if (_print_header) {
		print_line_rich(in_string_arg);
	}
}

void Engine::add_singleton(const Singleton &in_singleton) {
	RETURN_IF_MSG(singleton_ptrs.has(in_singleton.name), vformat("Can't register singleton '%s' because it already exists.", in_singleton.name));
#ifdef DEBUG_ENABLED
	if (in_singleton.ptr && in_singleton.ptr->is_ref_counted()) {
		PRINT_WARNING(vformat("RefCounted singleton '%s' will be disallowed soon; raw pointer will dangle when last Ref is released. Use Object singleton.", in_singleton.name));
	}
#endif
	singletons.push_back(in_singleton);
	singleton_ptrs[in_singleton.name] = in_singleton.ptr;
}

Object *Engine::get_singleton_object(const StringName &in_name_arg) const {
	HashMap<StringName, Object *>::ConstIterator E = singleton_ptrs.find(in_name_arg);
	RETURN_VALUE_IF_MSG(!E, nullptr, vformat("Failed to retrieve non-existent singleton '%s'.", in_name_arg));

#ifdef TOOLS_ENABLED
	if (!is_editor_hint() && is_singleton_editor_only(in_name_arg)) {
		RETURN_VALUE_AFTER_ERROR_MSG(nullptr, vformat("Can't retrieve singleton '%s' outside of editor.", in_name_arg));
	}
#endif

	return E->value;
}

bool Engine::is_singleton_user_created(const StringName &in_name_arg) const {
	RETURN_VALUE_IF(!singleton_ptrs.has(in_name_arg), false);

	for (const Singleton &E : singletons) {
		if (E.name == in_name_arg && E.user_created) {
			return true;
		}
	}

	return false;
}

bool Engine::is_singleton_editor_only(const StringName &in_name_arg) const {
	RETURN_VALUE_IF(!singleton_ptrs.has(in_name_arg), false);

	for (const Singleton &E : singletons) {
		if (E.name == in_name_arg && E.editor_only) {
			return true;
		}
	}

	return false;
}

void Engine::remove_singleton(const StringName &in_name_arg) {
	RETURN_IF(!singleton_ptrs.has(in_name_arg));

	for (List<Singleton>::Element *E = singletons.front(); E; E = E->next()) {
		if (E->get().name == in_name_arg) {
			singletons.erase(E);
			singleton_ptrs.erase(in_name_arg);
			return;
		}
	}
}

bool Engine::has_singleton(const StringName &in_name_arg) const {
	return singleton_ptrs.has(in_name_arg);
}

void Engine::get_singletons(List<Singleton> *in_singletons) {
	for (const Singleton &E : singletons) {
#ifdef TOOLS_ENABLED
		if (!is_editor_hint() && E.editor_only) {
			continue;
		}
#endif

		in_singletons->push_back(E);
	}
}

String Engine::get_write_movie_path() const {
	return write_movie_path;
}

void Engine::set_write_movie_path(const String &in_path) {
	write_movie_path = in_path;
}

void Engine::set_shader_cache_path(const String &in_path) {
	shader_cache_path = in_path;
}
String Engine::get_shader_cache_path() const {
	return shader_cache_path;
}

Engine *Engine::get_singleton() {
	return singleton;
}

bool Engine::notify_frame_system_synced() {
	frame_system_synced = true;
	return system_syncs > SYSTEM_SYNC_FRAME_COUNT_WARNING;
}

void Engine::set_freeze_time_scale(bool in_frozen) {
	freeze_time_scale = in_frozen;
}

void Engine::set_embedded_in_editor(bool in_enabled) {
	embedded_in_editor = in_enabled;
}

bool Engine::is_embedded_in_editor() const {
	return embedded_in_editor;
}

Engine::Engine() {
	singleton = this;
}

Engine::~Engine() {
	if (singleton == this) {
		singleton = nullptr;
	}
}

Engine::Singleton::Singleton(const StringName &in_name_arg, Object *in_ptr_arg, const StringName &in_class_name) :
		name(in_name_arg),
		ptr(in_ptr_arg),
		class_name(in_class_name) {
}
