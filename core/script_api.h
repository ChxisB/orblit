/**************************************************************************/
/*  script_api.h                                                          */

#pragma once

#include "core/containers/safe_refcount.h"
#include "core/debugger/engine_profiler.h"
#include "core/io/logger.h"
#include "core/io/resource_loader.h"
#include "core/io/resource_saver.h"
#include "core/object/class_registry.h"
#include "core/object/script_backtrace.h"
#include "core/os/semaphore.h"
#include "core/os/thread.h"
#include "core/variant/typed_array.h"

class MainLoop;

namespace ScriptApi {

class ResourceLoader : public Object {
	ORBLIT_CLASS(ResourceLoader, Object);

protected:
	static void register_members();
	static inline ResourceLoader *singleton = nullptr;

public:
	enum ThreadLoadStatus {
		THREAD_LOAD_INVALID_RESOURCE,
		THREAD_LOAD_IN_PROGRESS,
		THREAD_LOAD_FAILED,
		THREAD_LOAD_LOADED
	};

	enum CacheMode {
		CACHE_MODE_IGNORE,
		CACHE_MODE_REUSE,
		CACHE_MODE_REPLACE,
		CACHE_MODE_IGNORE_DEEP,
		CACHE_MODE_REPLACE_DEEP,
	};

	static ResourceLoader *get_singleton() { return singleton; }

	Error load_threaded_request(const String &in_path, const String &in_type_hint = "", bool in_use_sub_threads = false, CacheMode in_cache_mode = CACHE_MODE_REUSE);
	ThreadLoadStatus load_threaded_get_status(const String &in_path, Array out_progress = ClassRegistry::default_array_arg);
	Ref<Resource> load_threaded_get(const String &in_path);

	Ref<Resource> load(const String &in_path, const String &in_type_hint = "", CacheMode in_cache_mode = CACHE_MODE_REUSE);
	Vector<String> get_recognized_extensions_for_type(const String &in_type_arg);
	void add_resource_format_loader(RequiredParam<ResourceFormatLoader> in_format_loader, bool in_at_front);
	void remove_resource_format_loader(RequiredParam<ResourceFormatLoader> in_format_loader);
	void set_abort_on_missing_resources(bool in_abort);
	PackedStringArray get_dependencies(const String &in_path);
	bool has_cached(const String &in_path);
	Ref<Resource> get_cached_ref(const String &in_path);
	bool exists(const String &in_path, const String &in_type_hint = "");
	ResourceUID::ID get_resource_uid(const String &in_path);
	String get_resource_type(const String &in_path);

	Vector<String> list_directory(const String &in_directory);

	ResourceLoader() { singleton = this; }
};

class ResourceSaver : public Object {
	ORBLIT_CLASS(ResourceSaver, Object);

protected:
	static void register_members();
	static inline ResourceSaver *singleton = nullptr;

public:
	enum SaverFlags {
		FLAG_NONE = 0,
		FLAG_RELATIVE_PATHS = 1,
		FLAG_BUNDLE_RESOURCES = 2,
		FLAG_CHANGE_PATH = 4,
		FLAG_OMIT_EDITOR_PROPERTIES = 8,
		FLAG_SAVE_BIG_ENDIAN = 16,
		FLAG_COMPRESS = 32,
		FLAG_REPLACE_SUBRESOURCE_PATHS = 64,
	};

	static ResourceSaver *get_singleton() { return singleton; }

	Error save(RequiredParam<Resource> in_resource, const String &in_path, BitField<SaverFlags> in_flags_arg);
	Error set_uid(const String &in_path, ResourceUID::ID in_uid);
	Vector<String> get_recognized_extensions(RequiredParam<Resource> in_resource);
	void add_resource_format_saver(RequiredParam<ResourceFormatSaver> in_format_saver, bool in_at_front);
	void remove_resource_format_saver(RequiredParam<ResourceFormatSaver> in_format_saver);

	ResourceUID::ID get_resource_id_for_path(const String &in_path, bool in_generate = false);

	ResourceSaver() { singleton = this; }
};

class Logger : public RefCounted {
	ORBLIT_CLASS(Logger, RefCounted);

public:
	enum ErrorType {
		ERROR_TYPE_ERROR,
		ERROR_TYPE_WARNING,
		ERROR_TYPE_SCRIPT,
		ERROR_TYPE_SHADER,
	};

protected:
	ORBLIT_VIRTUAL2(_log_message, String, bool);
	ORBLIT_VIRTUAL8(_log_error, String, String, int, String, String, bool, int, TypedArray<ScriptBacktrace>);
	static void register_members();

public:
	virtual void log_error(const char *in_function, const char *in_file, int in_line, const char *in_code_arg, const char *in_rationale, bool in_editor_notify = false, ErrorType in_type_arg = ERROR_TYPE_ERROR, const TypedArray<ScriptBacktrace> &in_script_backtraces = {});
	virtual void log_message(const String &in_text, bool in_error_arg);
};

class OS : public Object {
	ORBLIT_CLASS(OS, Object);

	mutable HashMap<String, bool> feature_cache;

	class LoggerBind : public ::Logger {
	public:
		LocalVector<Ref<ScriptApi::Logger>> loggers;

		virtual void logv(const char *in_format_arg, va_list in_list_arg, bool in_err) override _PRINTF_FORMAT_ATTRIBUTE_2_0;
		virtual void log_error(const char *in_function, const char *in_file, int in_line, const char *in_code_arg, const char *in_rationale, bool in_editor_notify = false, ErrorType in_type_arg = ERR_ERROR, const Vector<Ref<ScriptBacktrace>> &in_script_backtraces = {}) override;

		void clear() { loggers.clear(); }
	};

	LoggerBind *logger_bind = nullptr;

protected:
	static void register_members();
	static inline OS *singleton = nullptr;

public:
	PackedByteArray get_entropy(int in_bytes_arg);
	String get_system_ca_certificates();

	enum StdHandleType {
		STD_HANDLE_INVALID,
		STD_HANDLE_CONSOLE,
		STD_HANDLE_FILE,
		STD_HANDLE_PIPE,
		STD_HANDLE_UNKNOWN,
	};

	virtual PackedStringArray get_connected_midi_inputs();
	virtual void open_midi_inputs();
	virtual void close_midi_inputs();

	void set_low_processor_usage_mode(bool in_enabled);
	bool is_in_low_processor_usage_mode() const;

	void set_low_processor_usage_mode_sleep_usec(int in_usec);
	int get_low_processor_usage_mode_sleep_usec() const;

	void set_delta_smoothing(bool in_enabled);
	bool is_delta_smoothing_enabled() const;

	void alert(const String &in_alert, const String &in_title = "ALERT!");
	void crash(const String &in_message);

	Vector<String> get_system_fonts() const;
	String get_system_font_path(const String &in_font_name, int in_weight = 400, int in_stretch = 100, bool in_italic = false) const;
	Vector<String> get_system_font_path_for_text(const String &in_font_name, const String &in_text, const String &in_locale = String(), const String &in_script = String(), int in_weight = 400, int in_stretch = 100, bool in_italic = false) const;
	String get_executable_path() const;

	String read_string_from_stdin(int64_t in_buffer_size = 1024);
	PackedByteArray read_buffer_from_stdin(int64_t in_buffer_size = 1024);
	StdHandleType get_stdin_type() const;
	StdHandleType get_stdout_type() const;
	StdHandleType get_stderr_type() const;

	int execute(const String &in_path, const Vector<String> &in_arguments, Array out_output = ClassRegistry::default_array_arg, bool in_read_stderr = false, bool in_open_console = false);
	Dictionary execute_with_pipe(const String &in_path, const Vector<String> &in_arguments, bool in_blocking = true);
	int create_process(const String &in_path, const Vector<String> &in_arguments, bool in_open_console = false);
	int create_instance(const Vector<String> &in_arguments);
	Error open_with_program(const String &in_program_path, const Vector<String> &in_paths);
	Error kill(int in_pid);
	Error shell_open(const String &in_uri);
	Error shell_show_in_file_manager(const String &in_path, bool in_open_folder = true);

	bool is_process_running(int in_pid) const;
	int get_process_exit_code(int in_pid) const;
	int get_process_id() const;

	void set_restart_on_exit(bool in_restart, const Vector<String> &in_restart_arguments = Vector<String>());
	bool is_restart_on_exit_set() const;
	Vector<String> get_restart_on_exit_arguments() const;

	bool has_environment(const String &in_var_arg) const;
	String get_environment(const String &in_var_arg) const;
	void set_environment(const String &in_var_arg, const String &in_value) const;
	void unset_environment(const String &in_var_arg) const;

	String get_name() const;
	String get_distribution_name() const;
	String get_version() const;
	String get_version_alias() const;
	Vector<String> get_cmdline_args();
	Vector<String> get_cmdline_user_args();

	Vector<String> get_video_adapter_driver_info() const;

	String get_locale() const;
	Vector<String> get_preferred_locales() const;
	String get_locale_language() const;

	String get_model_name() const;

	bool is_debug_build() const;

	String get_unique_id() const;

	String get_keycode_string(Key in_code_arg) const;
	bool is_keycode_unicode(char32_t in_unicode) const;
	Key find_keycode_from_string(const String &in_code_arg) const;

	void set_use_file_access_save_and_swap(bool in_enable);

	uint64_t get_static_memory_usage() const;
	uint64_t get_static_memory_peak_usage() const;
	Dictionary get_memory_info() const;

	void delay_usec(int in_usec) const;
	void delay_msec(int in_msec) const;
	uint64_t get_ticks_msec() const;
	uint64_t get_ticks_usec() const;

	bool is_userfs_persistent() const;

	bool is_stdout_verbose() const;

	int get_processor_count() const;
	String get_processor_name() const;

	enum SystemDir {
		SYSTEM_DIR_DESKTOP,
		SYSTEM_DIR_DCIM,
		SYSTEM_DIR_DOCUMENTS,
		SYSTEM_DIR_DOWNLOADS,
		SYSTEM_DIR_MOVIES,
		SYSTEM_DIR_MUSIC,
		SYSTEM_DIR_PICTURES,
		SYSTEM_DIR_RINGTONES,
	};

	String get_system_dir(SystemDir in_dir_arg, bool in_shared_storage = true) const;

	Error move_to_trash(const String &in_path) const;
	String get_user_data_dir() const;
	String get_config_dir() const;
	String get_data_dir() const;
	String get_cache_dir() const;
	String get_temp_dir() const;

	Error set_thread_name(const String &in_name_arg);
	::Thread::ID get_thread_caller_id() const;
	::Thread::ID get_main_thread_id() const;

	bool has_feature(const String &in_feature) const;
	bool is_sandboxed() const;

	bool request_permission(const String &in_name_arg);
	bool request_permissions();
	Vector<String> get_granted_permissions() const;
	void revoke_granted_permissions();

	void add_logger(RequiredParam<Logger> in_logger);
	void remove_logger(RequiredParam<Logger> in_logger);
	void remove_script_loggers(const ScriptLanguage *in_script);

	static OS *get_singleton() { return singleton; }

	OS();
	~OS();
};

class Geometry2D : public Object {
	ORBLIT_CLASS(Geometry2D, Object);

	static inline Geometry2D *singleton = nullptr;

protected:
	static void register_members();

public:
	static Geometry2D *get_singleton();
	Variant segment_intersects_segment(const Vector2 &in_from_a, const Vector2 &in_to_a, const Vector2 &in_from_b, const Vector2 &in_to_b);
	Variant line_intersects_line(const Vector2 &in_from_a, const Vector2 &in_dir_a, const Vector2 &in_from_b, const Vector2 &in_dir_b);
	Vector<Vector2> get_closest_points_between_segments(const Vector2 &in_p1, const Vector2 &in_q1, const Vector2 &in_p2, const Vector2 &in_q2);
	Vector2 get_closest_point_to_segment(const Vector2 &in_point, const Vector2 &in_a_arg, const Vector2 &in_b_arg);
	Vector2 get_closest_point_to_segment_uncapped(const Vector2 &in_point, const Vector2 &in_a_arg, const Vector2 &in_b_arg);
	bool point_is_inside_triangle(const Vector2 &in_s, const Vector2 &in_a_arg, const Vector2 &in_b_arg, const Vector2 &in_c) const;

	bool is_point_in_circle(const Vector2 &in_point, const Vector2 &in_circle_pos, real_t in_circle_radius);
	real_t segment_intersects_circle(const Vector2 &in_from, const Vector2 &in_to, const Vector2 &in_circle_pos, real_t in_circle_radius);

	bool is_polygon_clockwise(const Vector<Vector2> &in_polygon);
	bool is_point_in_polygon(const Point2 &in_point, const Vector<Vector2> &in_polygon);
	Vector<int> triangulate_polygon(const Vector<Vector2> &in_polygon);
	Vector<int> triangulate_delaunay(const Vector<Vector2> &in_points_arg);
	Vector<Point2> convex_hull(const Vector<Point2> &in_points_arg);
	TypedArray<PackedVector2Array> decompose_polygon_in_convex(const Vector<Vector2> &in_polygon);

	enum PolyBooleanOperation {
		OPERATION_UNION,
		OPERATION_DIFFERENCE,
		OPERATION_INTERSECTION,
		OPERATION_XOR
	};
	// 2D polygon boolean operations.
	TypedArray<PackedVector2Array> merge_polygons(const Vector<Vector2> &in_polygon_a, const Vector<Vector2> &in_polygon_b); // Union (add).
	TypedArray<PackedVector2Array> clip_polygons(const Vector<Vector2> &in_polygon_a, const Vector<Vector2> &in_polygon_b); // Difference (subtract).
	TypedArray<PackedVector2Array> intersect_polygons(const Vector<Vector2> &in_polygon_a, const Vector<Vector2> &in_polygon_b); // Common area (multiply).
	TypedArray<PackedVector2Array> exclude_polygons(const Vector<Vector2> &in_polygon_a, const Vector<Vector2> &in_polygon_b); // All but common area (xor).

	// 2D polyline vs polygon operations.
	TypedArray<PackedVector2Array> clip_polyline_with_polygon(const Vector<Vector2> &in_polyline, const Vector<Vector2> &in_polygon); // Cut.
	TypedArray<PackedVector2Array> intersect_polyline_with_polygon(const Vector<Vector2> &in_polyline, const Vector<Vector2> &in_polygon); // Chop.

	// 2D offset polygons/polylines.
	enum PolyJoinType {
		JOIN_SQUARE,
		JOIN_ROUND,
		JOIN_MITER
	};
	enum PolyEndType {
		END_POLYGON,
		END_JOINED,
		END_BUTT,
		END_SQUARE,
		END_ROUND
	};
	TypedArray<PackedVector2Array> offset_polygon(const Vector<Vector2> &in_polygon, real_t in_delta_arg, PolyJoinType in_join_type = JOIN_SQUARE);
	TypedArray<PackedVector2Array> offset_polyline(const Vector<Vector2> &in_polygon, real_t in_delta_arg, PolyJoinType in_join_type = JOIN_SQUARE, PolyEndType in_end_type = END_SQUARE);

	Dictionary make_atlas(const Vector<Size2> &in_rects);

	TypedArray<Point2i> bresenham_line(const Point2i &in_from, const Point2i &in_to);

	Geometry2D() { singleton = this; }
};

class Geometry3D : public Object {
	ORBLIT_CLASS(Geometry3D, Object);

	static inline Geometry3D *singleton = nullptr;

protected:
	static void register_members();

public:
	static Geometry3D *get_singleton();
	Vector<Vector3> compute_convex_mesh_points(const TypedArray<Plane> &in_planes);
	TypedArray<Plane> build_box_planes(const Vector3 &in_extents);
	TypedArray<Plane> build_cylinder_planes(float in_radius, float in_height_arg, int in_sides, Vector3::Axis in_axis = Vector3::AXIS_Z);
	TypedArray<Plane> build_capsule_planes(float in_radius, float in_height_arg, int in_sides, int in_lats, Vector3::Axis in_axis = Vector3::AXIS_Z);
	Vector<Vector3> get_closest_points_between_segments(const Vector3 &in_p1, const Vector3 &in_p2, const Vector3 &in_q1, const Vector3 &in_q2);
	Vector3 get_closest_point_to_segment(const Vector3 &in_point, const Vector3 &in_a_arg, const Vector3 &in_b_arg);
	Vector3 get_closest_point_to_segment_uncapped(const Vector3 &in_point, const Vector3 &in_a_arg, const Vector3 &in_b_arg);
	Vector3 get_triangle_barycentric_coords(const Vector3 &in_point, const Vector3 &in_v0, const Vector3 &in_v1, const Vector3 &in_v2);
	Variant ray_intersects_triangle(const Vector3 &in_from, const Vector3 &in_dir_arg, const Vector3 &in_v0, const Vector3 &in_v1, const Vector3 &in_v2);
	Variant segment_intersects_triangle(const Vector3 &in_from, const Vector3 &in_to, const Vector3 &in_v0, const Vector3 &in_v1, const Vector3 &in_v2);

	Vector<Vector3> segment_intersects_sphere(const Vector3 &in_from, const Vector3 &in_to, const Vector3 &in_sphere_pos, real_t in_sphere_radius);
	Vector<Vector3> segment_intersects_cylinder(const Vector3 &in_from, const Vector3 &in_to, float in_height_arg, float in_radius);
	Vector<Vector3> segment_intersects_convex(const Vector3 &in_from, const Vector3 &in_to, const TypedArray<Plane> &in_planes);

	Vector<Vector3> clip_polygon(const Vector<Vector3> &in_points_arg, const Plane &in_plane);
	Vector<int32_t> tetrahedralize_delaunay(const Vector<Vector3> &in_points_arg);

	Geometry3D() { singleton = this; }
};

class Marshalls : public Object {
	ORBLIT_CLASS(Marshalls, Object);

	static inline Marshalls *singleton = nullptr;

protected:
	static void register_members();

public:
	static Marshalls *get_singleton();

	String variant_to_base64(const Variant &in_var_arg, bool in_full_objects = false);
	Variant base64_to_variant(const String &in_str, bool in_allow_objects = false);

	String raw_to_base64(const Vector<uint8_t> &in_arr);
	Vector<uint8_t> base64_to_raw(const String &in_str);

	String utf8_to_base64(const String &in_str);
	String base64_to_utf8(const String &in_str);

	Marshalls() { singleton = this; }
	~Marshalls() { singleton = nullptr; }
};

class Mutex : public RefCounted {
	ORBLIT_CLASS(Mutex, RefCounted);
	::Mutex mutex;

	static void register_members();

public:
	void lock();
	bool try_lock();
	void unlock();
};

class Semaphore : public RefCounted {
	ORBLIT_CLASS(Semaphore, RefCounted);
	::Semaphore semaphore;

protected:
	static void register_members();

public:
	void wait();
	bool try_wait();
	void post(int in_count = 1);
};

class Thread : public RefCounted {
	ORBLIT_CLASS(Thread, RefCounted);

protected:
	Variant ret;
	SafeFlag running;
	Callable target_callable;
	::Thread thread;
	static void register_members();
	static void _start_func(void *in_ud);

public:
	enum Priority {
		PRIORITY_LOW,
		PRIORITY_NORMAL,
		PRIORITY_HIGH,
		PRIORITY_MAX
	};

	Error start(const Callable &in_callable, Priority in_priority = PRIORITY_NORMAL);
	String get_id() const;
	bool is_started() const;
	bool is_alive() const;
	Variant wait_to_finish();

	static void set_thread_safety_checks_enabled(bool in_enabled);
	static bool is_main_thread();
};

namespace Special {

class ClassRegistry : public Object {
	ORBLIT_CLASS(ClassRegistry, Object);

protected:
	static void register_members();

public:
	enum APIType {
		API_CORE,
		API_EDITOR,
		API_EXTENSION,
		API_EDITOR_EXTENSION,
		API_NONE,
	};

	PackedStringArray get_class_list() const;
	PackedStringArray get_inheriters_from_class(const StringName &in_class) const;
	StringName get_parent_class(const StringName &in_class) const;
	bool class_exists(const StringName &in_class) const;
	bool is_parent_class(const StringName &in_class, const StringName &in_inherits) const;
	bool can_instantiate(const StringName &in_class) const;
	Variant instantiate(const StringName &in_class) const;

	APIType class_get_api_type(const StringName &in_class) const;
	bool class_has_signal(const StringName &in_class, const StringName &in_signal) const;
	Dictionary class_get_signal(const StringName &in_class, const StringName &in_signal) const;
	TypedArray<Dictionary> class_get_signal_list(const StringName &in_class, bool in_no_inheritance = false) const;

	TypedArray<Dictionary> class_get_property_list(const StringName &in_class, bool in_no_inheritance = false) const;
	StringName class_get_property_getter(const StringName &in_class, const StringName &in_property);
	StringName class_get_property_setter(const StringName &in_class, const StringName &in_property);
	Variant class_get_property(RequiredParam<Object> in_object, const StringName &in_property) const;
	Error class_set_property(RequiredParam<Object> in_object, const StringName &in_property, const Variant &in_value) const;

	Variant class_get_property_default_value(const StringName &in_class, const StringName &in_property) const;

	bool class_has_method(const StringName &in_class, const StringName &in_method, bool in_no_inheritance = false) const;

	int class_get_method_argument_count(const StringName &in_class, const StringName &in_method, bool in_no_inheritance = false) const;

	TypedArray<Dictionary> class_get_method_list(const StringName &in_class, bool in_no_inheritance = false) const;
	Variant class_call_static(const Variant **in_arguments, int in_argcount, Callable::CallError &out_call_error);

	PackedStringArray class_get_integer_constant_list(const StringName &in_class, bool in_no_inheritance = false) const;
	bool class_has_integer_constant(const StringName &in_class, const StringName &in_name_arg) const;
	int64_t class_get_integer_constant(const StringName &in_class, const StringName &in_name_arg) const;

	bool class_has_enum(const StringName &in_class, const StringName &in_name_arg, bool in_no_inheritance = false) const;
	PackedStringArray class_get_enum_list(const StringName &in_class, bool in_no_inheritance = false) const;
	PackedStringArray class_get_enum_constants(const StringName &in_class, const StringName &in_enum, bool in_no_inheritance = false) const;
	StringName class_get_integer_constant_enum(const StringName &in_class, const StringName &in_name_arg, bool in_no_inheritance = false) const;

	bool is_class_enum_bitfield(const StringName &in_class, const StringName &in_enum, bool in_no_inheritance = false) const;

	bool is_class_enabled(const StringName &in_class) const;
	bool is_class_exposed(const StringName &in_class) const;

#ifdef TOOLS_ENABLED
	virtual void get_argument_options(const StringName &in_function, int in_idx_arg, List<String> *out_options) const override;
#endif
};

} // namespace Special

class Engine : public Object {
	ORBLIT_CLASS(Engine, Object);

protected:
	static void register_members();
	static inline Engine *singleton = nullptr;

public:
	static Engine *get_singleton() { return singleton; }
	void set_physics_ticks_per_second(int in_ips);
	int get_physics_ticks_per_second() const;

	void set_max_physics_steps_per_frame(int in_max_physics_steps);
	int get_max_physics_steps_per_frame() const;

	void set_physics_jitter_fix(double in_threshold);
	double get_physics_jitter_fix() const;
	double get_physics_interpolation_fraction() const;

	void set_max_fps(int in_fps);
	int get_max_fps() const;

	double get_frames_per_second() const;
	uint64_t get_physics_frames() const;
	uint64_t get_process_frames() const;

	int get_frames_drawn();

	void set_time_scale(double in_scale);
	double get_time_scale();

	MainLoop *get_main_loop() const;

	Dictionary get_version_info() const;
	String get_license_text() const;

	String get_architecture_name() const;

	bool is_in_physics_frame() const;

	bool has_singleton(const StringName &in_name_arg) const;
	Object *get_singleton_object(const StringName &in_name_arg) const;
	void register_singleton(const StringName &in_name_arg, RequiredParam<Object> in_instance);
	void unregister_singleton(const StringName &in_name_arg);
	Vector<String> get_singleton_list() const;

	Error register_script_language(RequiredParam<ScriptLanguage> in_language);
	Error unregister_script_language(RequiredParam<const ScriptLanguage> in_language);
	int get_script_language_count();
	ScriptLanguage *get_script_language(int in_index) const;
	TypedArray<ScriptBacktrace> capture_script_backtraces(bool in_include_variables = false) const;

	void set_editor_hint(bool in_enabled);
	bool is_editor_hint() const;

	bool is_embedded_in_editor() const;

	// `set_write_movie_path()` is not exposed to the scripting API as changing it at run-time has no effect.
	String get_write_movie_path() const;

	void set_print_to_stdout(bool in_enabled);
	bool is_printing_to_stdout() const;

	void set_print_error_messages(bool in_enabled);
	bool is_printing_error_messages() const;

#ifdef TOOLS_ENABLED
	virtual void get_argument_options(const StringName &in_function, int in_idx_arg, List<String> *out_options) const override;
#endif

	Engine() { singleton = this; }
};

class EngineDebugger : public Object {
	ORBLIT_CLASS(EngineDebugger, Object);

	HashMap<StringName, Callable> captures;
	HashMap<StringName, Ref<EngineProfiler>> profilers;

protected:
	static void register_members();
	static inline EngineDebugger *singleton = nullptr;

public:
	static EngineDebugger *get_singleton() { return singleton; }

	bool is_active();

	void register_profiler(const StringName &in_name_arg, Ref<EngineProfiler> in_profiler);
	void unregister_profiler(const StringName &in_name_arg);
	bool is_profiling(const StringName &in_name_arg);
	bool has_profiler(const StringName &in_name_arg);
	void profiler_add_frame_data(const StringName &in_name_arg, const Array &in_data_arg);
	void profiler_enable(const StringName &in_name_arg, bool in_enabled, const Array &in_opts = Array());

	void register_message_capture(const StringName &in_name_arg, const Callable &in_callable);
	void unregister_message_capture(const StringName &in_name_arg);
	bool has_capture(const StringName &in_name_arg);

	void send_message(const String &in_msg_arg, const Array &in_data_arg);
	void debug(bool in_can_continue = true, bool in_is_error_breakpoint = false);
	void script_debug(ScriptLanguage *in_lang, bool in_can_continue = true, bool in_is_error_breakpoint = false);

	static Error call_capture(void *in_user, const String &in_cmd, const Array &in_data_arg, bool &out_captured);

	void line_poll();

	void set_lines_left(int in_lines);
	int get_lines_left() const;

	void set_depth(int in_depth);
	int get_depth() const;

	bool is_breakpoint(int in_line, const StringName &in_source) const;
	bool is_skipping_breakpoints() const;
	void insert_breakpoint(int in_line, const StringName &in_source);
	void remove_breakpoint(int in_line, const StringName &in_source);
	void clear_breakpoints();

	EngineDebugger() { singleton = this; }
	~EngineDebugger();
};

class WeakRef : public RefCounted {
	ORBLIT_CLASS(WeakRef, RefCounted);

	ObjectID ref;

protected:
	static void register_members();

public:
	Variant get_ref() const;
	void set_obj(Object *in_object);
	void set_ref(const Ref<RefCounted> &in_ref);
};

} // namespace ScriptApi

DECLARE_VARIANT_ENUM(ScriptApi::Logger::ErrorType);
DECLARE_VARIANT_ENUM(ScriptApi::ResourceLoader::ThreadLoadStatus);
DECLARE_VARIANT_ENUM(ScriptApi::ResourceLoader::CacheMode);

DECLARE_VARIANT_BITFIELD(ScriptApi::ResourceSaver::SaverFlags);

DECLARE_VARIANT_ENUM(ScriptApi::OS::SystemDir);
DECLARE_VARIANT_ENUM(ScriptApi::OS::StdHandleType);

DECLARE_VARIANT_ENUM(ScriptApi::Geometry2D::PolyBooleanOperation);
DECLARE_VARIANT_ENUM(ScriptApi::Geometry2D::PolyJoinType);
DECLARE_VARIANT_ENUM(ScriptApi::Geometry2D::PolyEndType);

DECLARE_VARIANT_ENUM(ScriptApi::Thread::Priority);

DECLARE_VARIANT_ENUM(ScriptApi::Special::ClassRegistry::APIType);
