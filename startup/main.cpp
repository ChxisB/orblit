/**************************************************************************/
/*  main.cpp                                                              */

#include "main.h"

#include "backends/register_backend_types.h"
#include "core/config/engine.h"
#include "core/config/project_settings.h"
#include "core/core_globals.h"
#include "core/crypto/crypto.h"
#include "core/debugger/engine_debugger.h"
#include "core/input/input.h"
#include "core/input/input_map.h"
#include "core/io/dir_access.h"
#include "core/io/file_access_pack.h"
#include "core/io/file_access_zip.h"
#include "core/io/image.h"
#include "core/io/image_loader.h"
#include "core/io/resource_loader.h"
#include "core/io/resource_saver.h"
#include "core/native_extension/native_extension_manager.h"
#include "core/object/class_registry.h"
#include "core/object/message_queue.h"
#include "core/object/script_language.h"
#include "core/os/os.h"
#include "core/os/process_id.h"
#include "core/profiling/profiling.h"
#include "core/register_core_types.h"
#include "core/string/translation_system.h"
#include "scene/property_list_helper.h"
#include "scene/register_scene_types.h"
#include "scene/resources/prefab.h"
#include "scene/stage/stage.h"
#include "scene/stage/window.h"
#include "scene/theme/theme_db.h"
#include "startup/app_icon.gen.h"
#include "startup/launch_splash.h"
#include "startup/main_autoload.h"
#include "startup/main_cli.h"
#include "startup/main_renderer.h"
#include "startup/main_settings.h"
#include "startup/main_timer_sync.h"
#include "startup/performance.h"
#include "startup/splash.gen.h"
#include "startup/steam.h"
#include "systems/audio/audio_driver_dummy.h"
#include "systems/audio/audio_system.h"
#include "systems/camera/camera_system.h"
#include "systems/display/accessibility_system.h"
#include "systems/display/display_system.h"
#include "systems/movie_writer/movie_writer.h"
#include "systems/register_system_types.h"
#include "systems/rendering/rendering_device.h"
#include "systems/rendering/rendering_system.h"
#include "systems/rendering/rendering_system_default.h"
#include "systems/text/text_system.h"
#include "systems/text/text_system_dummy.h"

#include "modules/register_module_types.h"
#include "platform/register_platform_apis.h"

#include <optional>

#ifndef NAVIGATION_PLANAR_DISABLED
#include "systems/navigation_planar/navigation_system_planar.h"
#include "systems/navigation_planar/navigation_system_planar_manager.h"
#endif

#ifndef PHYSICS_PLANAR_DISABLED
#include "systems/physics_planar/physics_system_planar.h"
#include "systems/physics_planar/physics_system_planar_manager.h"
#endif

#ifndef NAVIGATION_SPATIAL_DISABLED
#include "systems/navigation_spatial/navigation_system_spatial.h"
#include "systems/navigation_spatial/navigation_system_spatial_manager.h"
#endif

#ifndef PHYSICS_SPATIAL_DISABLED
#include "systems/physics_spatial/physics_system_spatial.h"
#include "systems/physics_spatial/physics_system_spatial_manager.h"
#endif

#ifndef XR_DISABLED
#include "systems/xr/xr_system.h"
#endif

#ifdef TESTS_ENABLED
#include "systems/rendering/dummy/rasterizer_dummy.h"
#include "tests/test_main.h"
#endif

#ifdef TOOLS_ENABLED
#include "editor/debugger/editor_debugger_node.h"
#include "editor/editor_node.h"
#include "editor/file_system/editor_file_system.h"
#include "editor/file_system/editor_paths.h"
#include "editor/project_manager/project_manager.h"
#include "editor/register_editor_types.h"
#include "editor/settings/editor_settings.h"
#include "editor/widgets/progress_dialog.h"
#include "startup/main_early_settings.h"
#include "startup/main_tools.h"

#if !defined(NO_EDITOR_SPLASH)
#include "startup/splash_editor.gen.h"
#endif
#endif // TOOLS_ENABLED

// Services that exist from setup() on.
static Engine *engine = nullptr;
static ProjectSettings *globals = nullptr;
static Input *input = nullptr;
static InputMap *input_map = nullptr;
static TranslationSystem *translation_system = nullptr;
static Performance *performance = nullptr;
static Steam *steam = nullptr;
static PackedData *packed_data = nullptr;
#ifdef MINIZIP_ENABLED
static ZipArchive *zip_packed_data = nullptr;
#endif
static MessageQueue *message_queue = nullptr;

// Services that setup2() adds.
static AudioSystem *audio_system = nullptr;
static CameraSystem *camera_system = nullptr;
static AccessibilitySystem *accessibility_system = nullptr;
static DisplaySystem *display_system = nullptr;
static RenderingSystem *rendering_system = nullptr;
static TextSystemManager *tsman = nullptr;
static ThemeDB *theme_db = nullptr;
#ifndef XR_DISABLED
static XRSystem *xr_system = nullptr;
#endif
// start() and cleanup() refuse to run when setup2() did not get this far.
static bool _start_success = false;

// What the command line asked for.
static StartupOptions cli;

bool Main::is_cmdline_tool() {
	return cli.cmdline_tool;
}

// What start-up worked out from the options and the project settings.
static int text_driver_idx = -1;
static int audio_driver_idx = -1;
static DisplaySystemEnums::ScreenOrientation window_orientation = DisplaySystemEnums::SCREEN_LANDSCAPE;
static DisplaySystemEnums::VSyncMode window_vsync_mode = DisplaySystemEnums::VSYNC_ENABLED;
static uint32_t window_flags = 0;
static bool use_custom_res = true;
static MovieWriter *movie_writer = nullptr;
#ifdef TOOLS_ENABLED
static bool found_project = false;
static bool restore_editor_window_layout = true;
static bool init_expand_to_title = false;
static int init_display_scale = 0;
static float init_custom_scale = 1.0;
#endif
#if !defined(OVERRIDE_PATH_ENABLED) && !defined(TOOLS_ENABLED)
// Where the process started, for the message shown when no project is found.
static String launch_directory;
#endif

#ifdef DEBUG_INIT
#define MAIN_PRINT(m_txt) print_line(m_txt)
#else
#define MAIN_PRINT(m_txt)
#endif

template <typename T>
static void destroy_and_clear(T *&io_pointer) {
	heap_delete(io_pointer);
	io_pointer = nullptr;
}

// Time spent in a part of start-up. The benchmark option reports it.
class BenchmarkZone final {
	const char *section;
	const char *name;

public:
	BenchmarkZone(const char *in_section, const char *in_name) :
			section(in_section), name(in_name) {
		OS::get_singleton()->benchmark_begin_measure(section, name);
	}
	~BenchmarkZone() { OS::get_singleton()->benchmark_end_measure(section, name); }
	BenchmarkZone(const BenchmarkZone &) = delete;
	BenchmarkZone &operator=(const BenchmarkZone &) = delete;
};

// The modules and the native extensions of a level start together, and stop in the opposite order.
static void begin_init_level(NativeExtension::InitializationLevel in_level) {
	initialize_modules(static_cast<ModuleInitializationLevel>(in_level));
	NativeExtensionManager::get_singleton()->initialize_extensions(in_level);
}

static void end_init_level(NativeExtension::InitializationLevel in_level) {
	NativeExtensionManager::get_singleton()->deinitialize_extensions(in_level);
	uninitialize_modules(static_cast<ModuleInitializationLevel>(in_level));
}

#ifdef TOOLS_ENABLED
// Editor classes form their own API level, apart from the core one.
static void begin_editor_layer() {
	ClassRegistry::set_current_api(ClassRegistry::API_EDITOR);
	register_editor_types();
	{
		BenchmarkZone zone("Editor", "Modules and Extensions");
		begin_init_level(NativeExtension::INITIALIZATION_LEVEL_EDITOR);
	}
	ClassRegistry::set_current_api(ClassRegistry::API_CORE);
}

static void end_editor_layer() {
	end_init_level(NativeExtension::INITIALIZATION_LEVEL_EDITOR);
	unregister_editor_types();
}
#endif

static void initialize_theme_db() {
	theme_db = heap_new(ThemeDB);
}

static void finalize_display() {
	if (rendering_system) {
		rendering_system->finish();
	}
	destroy_and_clear(rendering_system);
	destroy_and_clear(display_system);
	destroy_and_clear(accessibility_system);
}

// The physics and navigation managers hold the backends that can be swapped in as extensions.
static void create_system_managers() {
#ifndef PHYSICS_SPATIAL_DISABLED
	PhysicsSystem3DManager::initialize_system_manager();
#endif
#ifndef PHYSICS_PLANAR_DISABLED
	PhysicsSystem2DManager::initialize_system_manager();
#endif
#ifndef NAVIGATION_PLANAR_DISABLED
	NavigationSystem2DManager::initialize_system_manager();
#endif
#ifndef NAVIGATION_SPATIAL_DISABLED
	NavigationSystem3DManager::initialize_system_manager();
#endif
}

static void destroy_physics_managers() {
#ifndef PHYSICS_PLANAR_DISABLED
	PhysicsSystem2DManager::finalize_system_manager();
#endif
#ifndef PHYSICS_SPATIAL_DISABLED
	PhysicsSystem3DManager::finalize_system_manager();
#endif
}

static void start_navigation_systems() {
#ifndef NAVIGATION_SPATIAL_DISABLED
	NavigationSystem3DManager::initialize_system();
#endif
#ifndef NAVIGATION_PLANAR_DISABLED
	NavigationSystem2DManager::initialize_system();
#endif
}

static void stop_navigation_systems() {
#ifndef NAVIGATION_PLANAR_DISABLED
	NavigationSystem2DManager::finalize_system();
	NavigationSystem2DManager::finalize_system_manager();
#endif
#ifndef NAVIGATION_SPATIAL_DISABLED
	NavigationSystem3DManager::finalize_system();
	NavigationSystem3DManager::finalize_system_manager();
#endif
}

static void add_dummy_text_system() {
	tsman = heap_new(TextSystemManager);
	Ref<TextSystemDummy> dummy;
	dummy.instantiate();
	tsman->add_interface(dummy);
}

static void cleanup_text_systems() {
	TextSystemManager *manager = TextSystemManager::get_singleton();
	for (int i = 0; manager && i < manager->get_interface_count(); i++) {
		manager->get_interface(i)->cleanup();
	}
}

// A text system with more features is better. A tie goes to the one registered last.
static int index_of_richest_text_system() {
	TextSystemManager *manager = TextSystemManager::get_singleton();
	int best_index = -1;
	int best_count = 0;
	for (int i = 0; i < manager->get_interface_count(); i++) {
		int feature_count = 0;
		for (uint32_t bits = manager->get_interface(i)->get_features(); bits != 0; bits &= bits - 1) {
			feature_count++;
		}
		if (feature_count >= best_count) {
			best_count = feature_count;
			best_index = i;
		}
	}
	return best_index;
}

static int index_of_text_system_named(const String &in_name) {
	TextSystemManager *manager = TextSystemManager::get_singleton();
	for (int i = 0; i < manager->get_interface_count(); i++) {
		Ref<TextSystem> candidate = manager->get_interface(i);
		if (candidate->get_short_name() == in_name || candidate->get_name() == in_name) {
			return i;
		}
	}
	return -1;
}

// Makes the text system the primary one. A name from the command line or the settings picks it, otherwise the richest one.
static Error activate_text_system(const String &in_preferred_name) {
	if (!in_preferred_name.is_empty()) {
		text_driver_idx = index_of_text_system_named(in_preferred_name);
	}
	if (text_driver_idx < 0) {
		text_driver_idx = index_of_richest_text_system();
	}
	if (text_driver_idx < 0) {
		RETURN_VALUE_AFTER_ERROR_MSG(ERR_CANT_CREATE, "TextSystem: Unable to create TextSystem interface.");
	}

	Ref<TextSystem> text_system = TextSystemManager::get_singleton()->get_interface(text_driver_idx);
	TextSystemManager::get_singleton()->set_primary_interface(text_system);
	if (text_system->has_feature(TextSystem::FEATURE_USE_SUPPORT_DATA)) {
		text_system->load_support_data("res://" + text_system->get_support_data_filename());
	}
	return OK;
}

static void setup_translations() {
	translation_system->setup(); // Registers the translations and loads them.
	if (!cli.locale.is_empty()) {
		translation_system->set_locale(cli.locale);
	}
	translation_system->load_project_translations(translation_system->get_main_domain());
	ResourceLoader::load_translation_remaps();
}

#ifndef TESTS_ENABLED
Error Main::test_setup() {
	RETURN_VALUE_AFTER_ERROR(ERR_UNAVAILABLE);
}
void Main::test_cleanup() {}
#else

// The tests need the folder with their data. Starting from bin is common, so one level up is tried.
static bool enter_test_data_directory() {
	OS *os = OS::get_singleton();
	const auto has_test_data = [os]() {
		return DirAccess::dir_exists_absolute(os->get_cwd().path_join("tests").path_join("data"));
	};
	if (has_test_data()) {
		return true;
	}
	if (os->get_cwd().ends_with("bin")) {
		os->set_cwd(os->get_cwd().get_base_dir());
	}
	RETURN_VALUE_IF_MSG(!has_test_data(), false, "Test data not found, tests should be run from the Orblit source repository root.");
	PRINT_WARNING("Tests should be run from the Orblit source repository root, working directory was changed to " + os->get_cwd());
	return true;
}

// Follows setup() and setup2(), with only the core types and some editor types.
Error Main::test_setup() {
	Thread::make_main_thread();
	set_current_thread_safe_for_nodes(true);
	OS::get_singleton()->initialize();
	CoreGlobals::print_ready = true;

	engine = heap_new(Engine);
	register_core_types();
	register_core_driver_types();
	packed_data = heap_new(PackedData);
	globals = heap_new(ProjectSettings);
	register_core_settings();

	translation_system = heap_new(TranslationSystem);
	add_dummy_text_system();
	create_system_managers();

	if (!enter_test_data_directory()) {
		return FAILED;
	}

	register_early_core_singletons();
	initialize_modules(MODULE_INITIALIZATION_LEVEL_CORE);
	register_core_extensions();
	register_core_singletons();

	register_system_types();
#ifndef XR_DISABLED
	XRSystem::set_xr_mode(XRSystem::XRMODE_OFF);
#endif
	begin_init_level(NativeExtension::INITIALIZATION_LEVEL_SYSTEMS);
	setup_translations();

	message_queue = heap_new(MessageQueue);
	RasterizerDummy::make_current();
	rendering_system = heap_new(RenderingSystemDefault());
	rendering_system->init();
	rendering_system->set_render_loop_enabled(false);

	// Scene types register theme items, so the database comes first. The default theme waits for the modules.
	initialize_theme_db();
	start_navigation_systems();
	register_scene_types();
	register_backend_types();
	register_scene_singletons();
	begin_init_level(NativeExtension::INITIALIZATION_LEVEL_SCENE);
#ifdef TOOLS_ENABLED
	begin_editor_layer();
#endif
	register_platform_apis();
	theme_db->initialize_theme_noproject();

	RETURN_VALUE_IF(TextSystemManager::get_singleton()->get_interface_count() == 0, ERR_CANT_CREATE);
	const Error text_error = activate_text_system(String());
	if (text_error != OK) {
		return text_error;
	}

	ClassRegistry::set_current_api(ClassRegistry::API_NONE);
	_start_success = true;
	return OK;
}

// Follows cleanup().
void Main::test_cleanup() {
	RETURN_IF(!_start_success);

	Thread::make_main_thread();
	// Printing the usual way can fail during and after cleanup.
	CoreGlobals::print_ready = false;

	cleanup_text_systems();
	ResourceLoader::remove_custom_loaders();
	ResourceSaver::remove_custom_savers();
	PropertyListHelper::clear_base_helpers();

#ifdef TOOLS_ENABLED
	end_editor_layer();
#endif
	end_init_level(NativeExtension::INITIALIZATION_LEVEL_SCENE);
	unregister_platform_apis();
	unregister_backend_types();
	unregister_scene_types();
	destroy_and_clear(theme_db);

	if (rendering_system) {
		rendering_system->sync();
		rendering_system->global_shader_parameters_clear();
		rendering_system->finish();
		heap_delete(rendering_system);
	}
	if (message_queue) {
		message_queue->flush();
		heap_delete(message_queue);
	}

	stop_navigation_systems();
	end_init_level(NativeExtension::INITIALIZATION_LEVEL_SYSTEMS);
	unregister_system_types();

	EngineDebugger::deinitialize();
	OS::get_singleton()->finalize();

	destroy_and_clear(packed_data);
	destroy_and_clear(translation_system);
	destroy_and_clear(tsman);
	destroy_physics_managers();
	destroy_and_clear(globals);

	unregister_core_driver_types();
	unregister_core_extensions();
	uninitialize_modules(MODULE_INITIALIZATION_LEVEL_CORE);
	destroy_and_clear(engine);
	unregister_core_types();

	OS::get_singleton()->finalize_core();
	Thread::release_main_thread();
}
#endif // TESTS_ENABLED

// Looks for --test before any other argument is read. A lone -- or ++ ends the engine's own arguments.
int Main::test_entrypoint(int argc, char *argv[], bool &tests_need_run) {
	tests_need_run = false;
	for (int i = 0; i < argc; i++) {
		const String arg = String::utf8(argv[i]);
		if (arg == "--" || arg == "++") {
			return EXIT_SUCCESS;
		}
		if (arg != "--test") {
			continue;
		}
		tests_need_run = true;
#ifdef TESTS_ENABLED
		// Every test gets the same context, though not every test needs high-level types such as ClassRegistry.
		test_setup();
		const int status = test_main(argc, argv);
		test_cleanup();
		return status;
#else
		PRINT_ERROR(
				"`--test` was specified on the command line, but this Orblit binary was compiled without support for unit tests. Aborting.\n"
				"To be able to run unit tests, use the `tests=yes` SCons option when compiling Orblit.\n");
		return EXIT_FAILURE;
#endif
	}
	return EXIT_SUCCESS;
}

/* Engine initialization
 *
 * The platform's main(argc, argv) calls into Main in three steps.
 *
 * - setup() creates the low level singletons and the core types, reads the command line,
 *   loads the project settings and settles the drivers. With in_second_phase it goes on to setup2().
 *   Android and iOS call setup2() later themselves.
 * - setup2() creates the systems (display, rendering, audio), shows the boot logo and registers
 *   the scene, editor and platform types.
 * - start() runs the command line tools, or creates the main loop and the first scene.
 *
 * start() reads part of the command line again, for the options that need a loaded project.
 */

// A template or an unpacked game starts in the folder of its executable.
static void enter_executable_directory() {
#if !defined(OVERRIDE_PATH_ENABLED) && !defined(TOOLS_ENABLED)
	launch_directory = OS::get_singleton()->get_cwd();
#if defined(MACOS_ENABLED) || defined(APPLE_EMBEDDED_ENABLED)
	String directory = OS::get_singleton()->get_bundle_resource_dir();
	if (directory.is_empty() || !directory.is_absolute_path()) {
		directory = OS::get_singleton()->get_executable_path().get_base_dir();
	}
#else
	String directory = OS::get_singleton()->get_executable_path().get_base_dir();
#endif
	if (!directory.is_empty()) {
		OS::get_singleton()->set_cwd(directory);
	}
#endif
}

static void create_core_services() {
	engine = heap_new(Engine);

	MAIN_PRINT("Main: Initialize CORE");
	register_core_types();
	register_core_driver_types();

	MAIN_PRINT("Main: Initialize Globals");
	input_map = heap_new(InputMap);
	globals = heap_new(ProjectSettings);
	register_core_settings(); // The globals are present from here on.

	translation_system = heap_new(TranslationSystem);
	performance = heap_new(Performance);
	ORBLIT_REGISTER_CLASS(Performance);
	engine->add_singleton(Engine::Singleton("Performance", performance));

	steam = heap_new(Steam);
	ORBLIT_REGISTER_CLASS(Steam);
	engine->add_singleton(Engine::Singleton("Steam", steam));

	// Flushing after every print costs time, so only debug builds do it by default.
	DEFINE_PROJECT_SETTING_RESTART("application/run/flush_stdout_on_print", false);
	DEFINE_PROJECT_SETTING_RESTART("application/run/flush_stdout_on_print.debug", true);
}

static void register_pack_sources() {
	packed_data = PackedData::get_singleton();
	if (!packed_data) {
		packed_data = heap_new(PackedData);
	}
#ifdef MINIZIP_ENABLED
	zip_packed_data = ZipArchive::get_singleton();
	if (!zip_packed_data) {
		zip_packed_data = heap_new(ZipArchive);
	}
	packed_data->add_pack_source(zip_packed_data);
#endif
}

// Flags that only Main may write into the OS and the engine.
void Main::apply_command_line_flags() {
	OS *os = OS::get_singleton();
	os->_verbose_stdout |= cli.verbose_stdout;
	os->_debug_stdout |= cli.debug_stdout;
	os->_writing_movie |= cli.writing_movie;
	if (cli.embedded_in_editor) {
		os->_embedded_in_editor = true;
		engine->set_embedded_in_editor(true);
	}

	engine->_print_header &= !cli.hide_header;
	engine->use_validation_layers |= cli.gpu_validation;
	engine->abort_on_gpu_errors |= cli.gpu_abort;
	engine->generate_spirv_debug_info |= cli.generate_spirv_debug_info;
	engine->extra_gpu_memory_tracking |= cli.gpu_memory_tracking;
#if defined(DEBUG_ENABLED) || defined(DEV_ENABLED)
	engine->accurate_breadcrumbs |= cli.gpu_accurate_breadcrumbs;
#endif
	engine->gpu_idx = cli.gpu_index;
}

static Error check_option_combinations() {
#ifdef TOOLS_ENABLED
	if (cli.editor && cli.project_manager) {
		OS::get_singleton()->print("Error: Command line arguments implied opening both editor and project manager, which is not possible. Aborting.\n");
		return ERR_INVALID_PARAMETER;
	}
#endif
#if defined(MACOS_ENABLED) && defined(TOOLS_ENABLED)
	if (cli.display_driver == EMBEDDED_DISPLAY_DRIVER && (cli.debug_uri.is_empty() || cli.editor_pid == 0 || cli.init_embed_parent_window_id == 0)) {
		OS::get_singleton()->print("Error: \"--embedded\" requires \"--remote-debug <uri>\", \"--wid <window_id>\", and \"--editor-pid <pid>\" arguments. Aborting.\n");
		return ERR_INVALID_PARAMETER;
	}
#endif
	return OK;
}

#if defined(DEBUG_ENABLED) || defined(TOOLS_ENABLED)
// The project file may only be reachable over the network, so this comes before the project is loaded.
static Error connect_remote_filesystem() {
	if (cli.remotefs.is_empty()) {
		return OK;
	}
	String host = cli.remotefs;
	int port = 6010;
	if (host.contains_char(':')) {
		port = host.get_slicec(':', 1).to_int();
		host = host.get_slicec(':', 0);
	}
	if (OS::get_singleton()->setup_remote_filesystem(host, port, cli.remotefs_pass, cli.project_path) != OK) {
		OS::get_singleton()->printerr("Could not connect to remotefs: %s:%i.\n", host.utf8().get_data(), port);
		return ERR_INVALID_PARAMETER;
	}
	return OK;
}
#endif

#if !defined(TOOLS_ENABLED)
static String missing_project_message() {
	const String where = cli.project_path == "." ? OS::get_singleton()->get_cwd() : cli.project_path;
	String message = "Error: Couldn't load project data at path \"" + where + "\". Is the .opack file missing?\n\n";
	const String renamed_hint = "If you've renamed the executable, the associated .opack file should also be renamed to match the executable's name (without the extension).\n";
#if !defined(OVERRIDE_PATH_ENABLED)
	const String executable_name = OS::get_singleton()->get_executable_path().get_file().get_basename();
	const String enable_overrides = " was found in the current working directory. To be able to load a project from the CWD, use the `disable_path_overrides=no` SCons option when compiling Orblit.\n";
	if (FileAccess::exists(launch_directory.path_join(executable_name + ".opack"))) {
		return message + "\"" + executable_name + ".opack\"" + enable_overrides;
	}
	if (FileAccess::exists(launch_directory.path_join("project.orblit"))) {
		return message + "\"project.orblit\"" + enable_overrides;
	}
#endif
	return message + renamed_hint;
}
#endif

Error Main::load_project() {
	OS::get_singleton()->_in_editor = cli.editor;
	if (globals->setup(cli.project_path, cli.main_pack, false, cli.editor) == OK) {
#ifdef TOOLS_ENABLED
		found_project = true;
#endif
		return OK;
	}
#ifdef TOOLS_ENABLED
	// The editor opens without a project, to show the project manager.
	cli.editor = false;
	return OK;
#else
	const String message = missing_project_message();
	PRINT_ERROR(message);
	OS::get_singleton()->alert(message);
	return ERR_INVALID_PARAMETER;
#endif
}

// A new shader cache is built when the old one is gone.
static void clear_shader_cache_if_asked() {
	if (!cli.clear_shader_cache || cli.project_path.is_empty()) {
		return;
	}
	const String cache_path = cli.project_path.path_join(".orblit").path_join("shader_cache");
	if (DirAccess::dir_exists_absolute(cache_path)) {
		OS::get_singleton()->move_to_trash(cache_path);
	}
}

static void start_worker_threads() {
#ifdef THREADS_ENABLED
	if (cli.editor || cli.project_manager) {
		WorkerThreadPool::get_singleton()->init(-1, 0.75);
		return;
	}
	const int thread_count = GET_PROJECT_SETTING("threading/worker_pool/max_threads");
	const float low_priority_ratio = GET_PROJECT_SETTING("threading/worker_pool/low_priority_thread_ratio");
	WorkerThreadPool::get_singleton()->init(thread_count, low_priority_ratio);
#else
	WorkerThreadPool::get_singleton()->init(0, 0);
#endif
}

#ifdef TOOLS_ENABLED
// Vulkan layers that overlay or capture the screen and are known to break the editor. The list follows RenderDoc's.
static const char *const VULKAN_LAYER_SWITCHES[] = {
	"DISABLE_RTSS_LAYER",
	"DISABLE_VULKAN_OBS_CAPTURE",
	"DISABLE_VULKAN_OW_OBS_CAPTURE",
	"DISABLE_SAMPLE_LAYER",
	"DISABLE_GAMEPP_LAYER",
	"DISABLE_VK_LAYER_TENCENT_wegame_cross_overlay_1",
	"VK_LAYER_bandicam_helper_DEBUG_1",
	"DISABLE_VK_LAYER_bandicam_helper_1",
	"DISABLE_VK_LAYER_reshade_1",
	"DISABLE_VK_LAYER_GPUOpen_GRS",
	"DISABLE_LAYER",
	"DISABLE_MANGOHUD",
	"DISABLE_VKBASALT",
	"DISABLE_FOSSILIZE",
};

static bool uses_editor_graphics_settings() {
#if defined(WINDOWS_ENABLED) || defined(LINUXBSD_ENABLED)
	return cli.editor || cli.project_manager || cli.test_rd_support || cli.test_rd_creation;
#else
	return cli.editor || cli.project_manager;
#endif
}

static void switch_vulkan_overlay_layers() {
	OS *os = OS::get_singleton();
	const bool in_editor = uses_editor_graphics_settings();
	for (const char *layer : VULKAN_LAYER_SWITCHES) {
		if (in_editor) {
			os->set_environment(layer, "1");
		} else {
			// A project started from the editor may use the overlays again.
			os->unset_environment(layer);
		}
	}
}

// Asks the platform whether a rendering device can be made, and leaves with the answer.
static Error probe_rendering_device() {
#if defined(WINDOWS_ENABLED) || defined(LINUXBSD_ENABLED)
	if (!cli.test_rd_support && !cli.test_rd_creation) {
		return OK;
	}
	OS::get_singleton()->set_crash_handler_silent();
	const bool works = cli.test_rd_support ? OS::get_singleton()->_test_create_rendering_device(cli.display_driver) : OS::get_singleton()->_test_create_rendering_device_and_gl(cli.display_driver);
	return works ? ERR_HELP : ERR_UNAVAILABLE;
#else
	return OK;
#endif
}

static Error prepare_tool_mode() {
	if (!cli.project_manager && !cli.editor) {
		// Without a project the project manager opens.
		cli.project_manager = !found_project && !cli.cmdline_tool;
	}
	switch_vulkan_overlay_layers();
	return probe_rendering_device();
}

static Error apply_editor_hints() {
	if (cli.editor) {
		engine->set_editor_hint(true);
		engine->set_extension_reloading_enabled(true);
		// A lock file left behind shows that the editor crashed while starting.
		OS::get_singleton()->create_lock_file();

		cli.main_args.push_back("--editor");
		if (!cli.init_windowed && !cli.init_fullscreen) {
			cli.init_maximized = true;
			cli.window_mode = DisplaySystemEnums::WINDOW_MODE_MAXIMIZED;
		}
	}
	if (cli.project_manager) {
		engine->set_project_manager_hint(true);
	}
	if (cli.recovery_mode) {
		if (cli.project_manager || !cli.editor) {
			OS::get_singleton()->print("Error: Recovery mode can only be used in the editor. Aborting.\n");
			return ERR_INVALID_PARAMETER;
		}
		engine->set_recovery_mode_hint(true);
	}
	return OK;
}
#endif // TOOLS_ENABLED

// The run loop settings, and the ones that decide how much to print.
void Main::define_run_settings() {
	define_frame_settings(cli.max_fps);
	OS::get_singleton()->ensure_user_data_dir();
	define_power_settings();

	DEFINE_PROJECT_SETTING("application/run/delta_smoothing", true);
	if (!cli.delta_smoothing_override) {
		OS::get_singleton()->set_delta_smoothing(GET_PROJECT_SETTING("application/run/delta_smoothing"));
	}

	DEFINE_PROJECT_SETTING("debug/settings/stdout/print_fps", false);
	DEFINE_PROJECT_SETTING("debug/settings/stdout/print_gpu_profile", false);
	DEFINE_PROJECT_SETTING("debug/settings/stdout/verbose_stdout", false);
	DEFINE_PROJECT_SETTING("debug/settings/physics_interpolation/enable_warnings", true);
	if (!OS::get_singleton()->_verbose_stdout) {
		OS::get_singleton()->_verbose_stdout = GET_PROJECT_SETTING("debug/settings/stdout/verbose_stdout");
	}
}

// Brings up the core modules and the UID cache. The core extensions follow the project setup and come before the display.
static void start_core_layer() {
	register_early_core_singletons();
	initialize_modules(MODULE_INITIALIZATION_LEVEL_CORE);
	register_core_extensions();

	if (!cli.editor) {
		ResourceUID::get_singleton()->enable_reverse_cache();
	}
	ResourceUID::get_singleton()->load_from_cache(true);
	// Autoloads saved by UID need the cache.
	ProjectSettings::get_singleton()->fix_autoload_paths();

	if (ProjectSettings::get_singleton()->has_custom_feature("dedicated_server")) {
		cli.audio_driver = NULL_AUDIO_DRIVER;
		cli.display_driver = NULL_DISPLAY_DRIVER;
	}
}

static Error start_debugger() {
	define_debugger_limit_settings();
#if defined(DEBUG_ENABLED) || defined(TOOLS_ENABLED)
	EngineDebugger::initialize(cli.debug_uri, cli.skip_breakpoints, cli.ignore_error_breaks, cli.breakpoints, []() {
#ifdef TOOLS_ENABLED
		if (cli.editor_pid) {
			DisplaySystem::get_singleton()->enable_for_stealing_focus(cli.editor_pid);
		}
#endif
	});
#ifdef MACOS_ENABLED
	if (cli.display_driver == EMBEDDED_DISPLAY_DRIVER && !EngineDebugger::get_singleton()) {
		OS::get_singleton()->print("Error: Connection to debug server failed. Aborting.\n");
		return ERR_INVALID_PARAMETER;
	}
#endif
#endif
	return OK;
}

// A log file named on the command line is written even for the project manager and the editor, and even if
// the setting is off. Its path may lie anywhere, so the file system has to be reachable. Otherwise only
// desktop games log, since a log on a handheld or in a browser cannot be reached.
static void add_file_logger() {
	DEFINE_PROJECT_SETTING("debug/file_logging/enable_file_logging", false);
	DEFINE_PROJECT_SETTING("debug/file_logging/enable_file_logging.pc", true);
	DEFINE_PROJECT_SETTING("debug/file_logging/log_path", "user://logs/orblit.log");
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::INT, "debug/file_logging/max_log_files", PROPERTY_HINT_RANGE, "0,20,1,or_greater"), 5);

	const bool named_on_command_line = !cli.log_file.is_empty();
	const FileAccess::AccessType access = named_on_command_line ? FileAccess::ACCESS_FILESYSTEM : FileAccess::ACCESS_USERDATA;
	const bool project_logs = !cli.project_manager && !cli.editor && GET_PROJECT_SETTING("debug/file_logging/enable_file_logging");
	if (!FileAccess::get_create_func(access) || !(named_on_command_line || project_logs)) {
		return;
	}

	String path = cli.log_file;
	int max_files = 1; // One file, so rotation cannot rename the path the user chose.
	if (!named_on_command_line) {
		path = GET_PROJECT_SETTING("debug/file_logging/log_path");
		max_files = GET_PROJECT_SETTING("debug/file_logging/max_log_files");
	}
	OS::get_singleton()->add_logger(heap_new(RotatedFileLogger(path, max_files)));
}

static Error check_main_scene_is_set() {
	if (!cli.main_args.is_empty() || String(GET_PROJECT_SETTING("application/run/main_scene")) != "") {
		return OK;
	}
#ifdef TOOLS_ENABLED
	if (cli.editor || cli.project_manager) {
		return OK;
	}
#endif
	const String message = "Error: Can't run project: no main scene defined in the project.\n";
	OS::get_singleton()->print("%s", message.utf8().get_data());
	OS::get_singleton()->alert(message);
	return ERR_INVALID_PARAMETER;
}

void Main::configure_input_and_output() {
	if (cli.editor || cli.project_manager) {
		engine->set_editor_hint(true);
		use_custom_res = false;
		input_map->load_default(); // The editor's own keys.
	} else {
		input_map->load_from_project_settings();
	}

	if (bool(GET_PROJECT_SETTING("application/run/disable_stdout"))) {
		cli.quiet_stdout = true;
	}
	if (bool(GET_PROJECT_SETTING("application/run/disable_stderr"))) {
		CoreGlobals::print_error_enabled = false;
	}
	if (!bool(GET_PROJECT_SETTING("application/run/print_header"))) {
		engine->_print_header = false;
	}
	if (cli.quiet_stdout) {
		CoreGlobals::print_line_enabled = false;
	}
	Logger::set_flush_stdout_on_print(GET_PROJECT_SETTING("application/run/flush_stdout_on_print"));
}

// Window settings from the project, for what the command line left open.

struct WindowFlagSetting {
	const char *setting;
	uint32_t flag_bit;
	// The flag is set when the setting has this value.
	bool set_when;
};

static const WindowFlagSetting WINDOW_FLAG_SETTINGS[] = {
	{ "display/window/size/resizable", DisplaySystemEnums::WINDOW_FLAG_RESIZE_DISABLED_BIT, false },
	{ "display/window/size/minimize_disabled", DisplaySystemEnums::WINDOW_FLAG_MINIMIZE_DISABLED_BIT, true },
	{ "display/window/size/maximize_disabled", DisplaySystemEnums::WINDOW_FLAG_MAXIMIZE_DISABLED_BIT, true },
	{ "display/window/size/borderless", DisplaySystemEnums::WINDOW_FLAG_BORDERLESS_BIT, true },
	{ "display/window/size/always_on_top", DisplaySystemEnums::WINDOW_FLAG_ALWAYS_ON_TOP_BIT, true },
	{ "display/window/size/transparent", DisplaySystemEnums::WINDOW_FLAG_TRANSPARENT_BIT, true },
	{ "display/window/size/extend_to_title", DisplaySystemEnums::WINDOW_FLAG_EXTEND_TO_TITLE_BIT, true },
	{ "display/window/size/no_focus", DisplaySystemEnums::WINDOW_FLAG_NO_FOCUS_BIT, true },
	{ "display/window/size/sharp_corners", DisplaySystemEnums::WINDOW_FLAG_SHARP_CORNERS_BIT, true },
};

// A screen from the command line wins over the project.
static void request_screen(int in_screen) {
	if (!cli.init_use_custom_screen) {
		cli.init_screen = in_screen;
		cli.init_use_custom_screen = true;
	}
}

static void read_initial_window_position() {
	const int position_type = GET_PROJECT_SETTING("display/window/size/initial_position_type").operator int();
	switch (position_type) {
		case Window::WINDOW_INITIAL_POSITION_ABSOLUTE:
			if (!cli.init_use_custom_pos) {
				cli.init_custom_pos = GET_PROJECT_SETTING("display/window/size/initial_position").operator Vector2i();
				cli.init_use_custom_pos = true;
			}
			break;
		case Window::WINDOW_INITIAL_POSITION_CENTER_PRIMARY_SCREEN:
		case Window::WINDOW_INITIAL_POSITION_CENTER_MAIN_WINDOW_SCREEN:
			request_screen(DisplaySystemEnums::SCREEN_PRIMARY);
			break;
		case Window::WINDOW_INITIAL_POSITION_CENTER_OTHER_SCREEN:
			request_screen(GET_PROJECT_SETTING("display/window/size/initial_screen").operator int());
			break;
		case Window::WINDOW_INITIAL_POSITION_CENTER_SCREEN_WITH_MOUSE_FOCUS:
			request_screen(DisplaySystemEnums::SCREEN_WITH_MOUSE_FOCUS);
			break;
		case Window::WINDOW_INITIAL_POSITION_CENTER_SCREEN_WITH_KEYBOARD_FOCUS:
			request_screen(DisplaySystemEnums::SCREEN_WITH_KEYBOARD_FOCUS);
			break;
		default:
			break;
	}
}

static void read_window_settings() {
#ifdef TOOLS_ENABLED
	if (!cli.force_res && cli.project_manager) {
		// The splash has to match the project manager window.
		cli.window_size.width = ProjectManager::DEFAULT_WINDOW_WIDTH;
		cli.window_size.height = ProjectManager::DEFAULT_WINDOW_HEIGHT;
	}
#endif
	if (!use_custom_res) {
		return;
	}
	if (!cli.force_res) {
		cli.window_size.width = GET_PROJECT_SETTING("display/window/size/viewport_width");
		cli.window_size.height = GET_PROJECT_SETTING("display/window/size/viewport_height");

		// An override applies only when both halves are in the project.
		if (globals->has_setting("display/window/size/window_width_override") && globals->has_setting("display/window/size/window_height_override")) {
			const int override_width = GET_PROJECT_SETTING("display/window/size/window_width_override");
			if (override_width > 0) {
				cli.window_size.width = override_width;
			}
			const int override_height = GET_PROJECT_SETTING("display/window/size/window_height_override");
			if (override_height > 0) {
				cli.window_size.height = override_height;
			}
		}
	}

	for (const WindowFlagSetting &entry : WINDOW_FLAG_SETTINGS) {
		if (bool(GET_PROJECT_SETTING(entry.setting)) == entry.set_when) {
			window_flags |= entry.flag_bit;
		}
	}
	cli.window_mode = (DisplaySystemEnums::WindowMode)(GET_PROJECT_SETTING("display/window/size/mode").operator int());
	read_initial_window_position();
}

// Settings the platform layer reads: DPI, transparency, the shell environment and the render thread.
void Main::configure_platform_options() {
	OS *os = OS::get_singleton();
	os->_allow_hidpi = DEFINE_PROJECT_SETTING("display/window/dpi/allow_hidpi", true);
	os->_allow_layered = DEFINE_PROJECT_SETTING_RESTART("display/window/per_pixel_transparency/allowed", false);
	bool load_shell_environment = DEFINE_PROJECT_SETTING("application/run/load_shell_environment", false);

#ifdef TOOLS_ENABLED
	if (cli.editor || cli.project_manager) {
		// The editor and the project manager always use hiDPI. A rounded menu or switcher card
		// needs a window with transparent corners.
		os->_allow_hidpi = true;
		os->_allow_layered = true;
		load_shell_environment = true;
	}
#endif
	if (load_shell_environment) {
		os->start_shell_environment_load();
	}

	int render_thread = cli.separate_thread_render;
	if (render_thread == -1) {
		render_thread = (int)DEFINE_PROJECT_SETTING("rendering/driver/threads/thread_model", OS::RENDER_THREAD_SAFE) == OS::RENDER_SEPARATE_THREAD;
	}
	// The editor and the project manager crash on start when rendering runs in its own thread.
	if (cli.editor || cli.project_manager) {
		render_thread = 0;
	}
#if !defined(THREADS_ENABLED)
	render_thread = 0;
#endif
	os->_separate_thread_render = render_thread;
}

static void choose_audio_driver() {
	// The headless display driver and the dummy audio driver are always last.
	ASSERT_IN_DEV_BUILD(NULL_AUDIO_DRIVER == AudioDriverManager::get_driver(AudioDriverManager::get_driver_count() - 1)->get_name());
	DEFINE_PROJECT_SETTING_RESTART_NO_VALUE("audio/driver/driver", AudioDriverManager::get_driver(0)->get_name());
	if (cli.audio_driver.is_empty()) {
		if (cli.project_manager) {
			// The project manager plays no sound. Text to speech comes from the system. With the dummy driver
			// it stays off the OS list of apps playing audio and, on macOS, does not hold off sleep.
			cli.audio_driver = "Dummy";
		} else {
			cli.audio_driver = GET_PROJECT_SETTING("audio/driver/driver");
		}
	}

	// The first entry stands in for a driver that is not found.
	audio_driver_idx = 0;
	for (int i = 0; i < AudioDriverManager::get_driver_count(); i++) {
		if (cli.audio_driver == AudioDriverManager::get_driver(i)->get_name()) {
			audio_driver_idx = i;
			break;
		}
	}

	if (engine->get_write_movie_path() != String()) {
		// A recording needs the dummy driver, which is the last one, and no audio thread.
		audio_driver_idx = AudioDriverManager::get_driver_count() - 1;
		AudioDriverDummy::get_dummy_singleton()->set_use_threads(false);
	}
}

void Main::configure_audio_and_pacing() {
	window_orientation = DisplaySystemEnums::ScreenOrientation(int(DEFINE_PROJECT_SETTING_BASIC("display/window/handheld/orientation", DisplaySystemEnums::ScreenOrientation::SCREEN_LANDSCAPE)));
	window_vsync_mode = DisplaySystemEnums::VSyncMode(int(DEFINE_PROJECT_SETTING_BASIC("display/window/vsync/vsync_mode", DisplaySystemEnums::VSyncMode::VSYNC_ENABLED)));
	if (cli.disable_vsync) {
		window_vsync_mode = DisplaySystemEnums::VSyncMode::VSYNC_DISABLED;
	}

	DEFINE_PROJECT_SETTING_RESTART(PropertyInfo(Variant::INT, "audio/driver/output_latency", PROPERTY_HINT_RANGE, "1,100,1"), 15);
	// Low-end handhelds crackle at the usual latency, so the web default is higher.
	DEFINE_PROJECT_SETTING_RESTART("audio/driver/output_latency.web", 50);
	engine->set_audio_output_latency(GET_PROJECT_SETTING("audio/driver/output_latency"));
#if defined(MACOS_ENABLED) || defined(IOS_ENABLED)
	// MoltenVK logs errors only, or everything with verbose output.
	OS::get_singleton()->set_environment("MVK_CONFIG_LOG_LEVEL", OS::get_singleton()->_verbose_stdout ? "3" : "1");
#endif

	if (cli.frame_delay == 0) {
		cli.frame_delay = DEFINE_PROJECT_SETTING(PropertyInfo(Variant::INT, "application/run/frame_delay_msec", PROPERTY_HINT_RANGE, "0,100,1,or_greater"), 0);
		if (engine->is_editor_hint()) {
			cli.frame_delay = 0;
		}
	}
	if (cli.audio_output_latency >= 1) {
		engine->set_audio_output_latency(cli.audio_output_latency);
	}

	define_ios_window_settings();
	define_xr_settings();
	engine->set_frame_delay(cli.frame_delay);
}

// The index of a name in a list of drivers. The first entry stands in for a name that is not found.
template <typename NameAt>
static int driver_index_for(const String &in_name, int in_count, NameAt in_name_at) {
	if (in_name.is_empty() || in_name == "default") {
		return 0;
	}
	for (int i = 0; i < in_count; i++) {
		if (in_name == in_name_at(i)) {
			return i;
		}
	}
	return 0;
}

// Early setup is needed for Android.
static void create_accessibility_system() {
	String driver_name = cli.accessibility_driver_name;
	if (driver_name.is_empty()) {
		const bool is_tool = cli.editor || cli.project_manager;
		driver_name = is_tool ? String("accesskit") : String(GET_PROJECT_SETTING("accessibility/general/accessibility_driver"));
	}
	const bool windowless = cli.display_driver == NULL_DISPLAY_DRIVER || cli.display_driver == EMBEDDED_DISPLAY_DRIVER;
	if (windowless || cli.accessibility_mode == AccessibilitySystemEnums::AccessibilityMode::ACCESSIBILITY_DISABLED) {
		driver_name = "dummy";
	}

	const int first_choice = driver_index_for(driver_name, AccessibilitySystem::get_create_function_count(), [](int i) { return String(AccessibilitySystem::get_create_function_name(i)); });
	Error err = OK;
	accessibility_system = AccessibilitySystem::create(first_choice, err);
	if (err == OK && accessibility_system != nullptr) {
		return;
	}

	const String failed_name = AccessibilitySystem::get_create_function_name(first_choice);
	for (int i = 0; i < AccessibilitySystem::get_create_function_count(); i++) {
		if (i == first_choice) {
			continue;
		}
		PRINT_WARNING_VERBOSE(vformat("Accessibility driver %s failed, falling back to %s.", failed_name, AccessibilitySystem::get_create_function_name(i)));
		heap_delete(accessibility_system);
		accessibility_system = AccessibilitySystem::create(i, err);
		if (err == OK && accessibility_system != nullptr) {
			break;
		}
	}
}

// Finds the project and puts the engine in the mode the arguments ask for.
Error Main::open_project() {
	apply_command_line_flags();
	Error err = check_option_combinations();
#if defined(DEBUG_ENABLED) || defined(TOOLS_ENABLED)
	if (err == OK) {
		err = connect_remote_filesystem();
	}
#endif
	if (err == OK) {
		err = load_project();
	}
	if (err != OK) {
		return err;
	}
	clear_shader_cache_if_asked();
	start_worker_threads();
#ifdef TOOLS_ENABLED
	err = prepare_tool_mode();
	if (err == OK) {
		err = apply_editor_hints();
	}
#endif
	return err;
}

// The settings, the debugger, the log and the input that every run needs.
Error Main::start_core_services(const char *in_execpath) {
	OS::get_singleton()->set_cmdline(in_execpath, cli.main_args, cli.user_args);
	define_run_settings();
	start_core_layer();
	Error err = start_debugger();
	if (err != OK) {
		return err;
	}
#ifdef TOOLS_ENABLED
	if (cli.editor) {
		packed_data->set_disabled(true);
	}
#endif
	add_file_logger();
	err = check_main_scene_is_set();
	if (err == OK) {
		configure_input_and_output();
	}
	return err;
}

// Picks the rendering method and the display, audio and window settings.
Error Main::choose_drivers() {
	define_renderer_driver_settings();
	const Error err = select_renderer(cli);
	if (err != OK) {
		return err;
	}
	read_window_settings();
	configure_platform_options();
	// The headless display system is registered last.
	ASSERT_IN_DEV_BUILD(NULL_DISPLAY_DRIVER == DisplaySystem::get_create_function_name(DisplaySystem::get_create_function_count() - 1));
	define_display_driver_settings();
	choose_audio_driver();
	configure_audio_and_pacing();
	return OK;
}

// Everything after the command line: project settings, drivers and the first systems.
Error Main::configure_engine(const char *in_execpath, bool in_second_phase) {
	Error err = open_project();
	if (err == OK) {
		err = start_core_services(in_execpath);
	}
	if (err == OK) {
		err = choose_drivers();
	}
	if (err != OK) {
		return err;
	}

	message_queue = heap_new(MessageQueue);
	create_accessibility_system();
#if defined(STEAMAPI_ENABLED)
	if (cli.editor || cli.project_manager) {
		// The editor tells Steam it is running, so Steam counts the time spent in it and in the projects it opens.
		steam->initialize();
	}
#endif

	OS::get_singleton()->benchmark_end_measure("Startup", "Main::Setup");
	return in_second_phase ? setup2() : OK;
}

// Undoes what setup() did, so main() can exit with the error. ERR_HELP means a successful early exit.
void Main::abort_setup(const char *in_execpath) {
	cli.text_driver = String();
	cli.display_driver = String();
	cli.audio_driver = String();
	cli.tablet_driver = String();
	engine->set_write_movie_path(String());
	cli.project_path = String();
	cli.args.clear();
	cli.main_args.clear();

	if (cli.show_help) {
		print_help(in_execpath);
	}
	if (cli.editor) {
		OS::get_singleton()->remove_lock_file();
	}

	EngineDebugger::deinitialize();
	destroy_and_clear(steam);
	destroy_and_clear(performance);
	destroy_and_clear(input_map);
	destroy_and_clear(translation_system);
	destroy_and_clear(globals);
	destroy_and_clear(packed_data);

	unregister_core_driver_types();
	unregister_core_extensions();
	destroy_and_clear(engine);
	unregister_core_types();

	OS::get_singleton()->_cmdline.clear();
	OS::get_singleton()->_user_args.clear();
	destroy_and_clear(message_queue);
	OS::get_singleton()->benchmark_end_measure("Startup", "Main::Setup");
	OS::get_singleton()->finalize_core();
	cli.locale = String();
	Thread::release_main_thread();
}

Error Main::setup(const char *execpath, int argc, char *argv[], bool in_second_phase) {
	OrblitProfileZone("setup");
	Thread::make_main_thread();
	set_current_thread_safe_for_nodes(true);
	OS::get_singleton()->initialize();
	CoreGlobals::print_ready = true;

	cli = StartupOptions();
	enter_executable_directory();
	// The benchmark waits for OS::initialize(), which sets up the time utilities on some platforms.
	OS::get_singleton()->benchmark_begin_measure("Startup", "Main::Setup");

	create_core_services();
	register_pack_sources();

	MAIN_PRINT("Main: Parse CMDLine");
	Error exit_error = parse_command_line(argc, argv, cli);
	if (exit_error == OK) {
		exit_error = configure_engine(execpath, in_second_phase);
	}
	if (exit_error != OK) {
		abort_setup(execpath);
	}
	return exit_error;
}

// What setup2() reads from the editor's settings file before the editor exists.
struct EditorStartupHints {
	int accessibility_mode = 0;
	int tablet_driver = -1;
};
static EditorStartupHints editor_hints;

#ifdef TOOLS_ENABLED
static void restore_remembered_editor_window() {
	Ref<ConfigFile> config;
	config.instantiate();
	if (config->load(EditorPaths::get_singleton()->get_project_settings_dir().path_join("editor_layout.cfg")) != OK) {
		return;
	}
	cli.init_screen = config->get_value("EditorWindow", "screen", cli.init_screen);
	const String mode = config->get_value("EditorWindow", "mode", "maximized");
	cli.window_size = config->get_value("EditorWindow", "size", cli.window_size);
	if (mode == "windowed") {
		cli.window_mode = DisplaySystemEnums::WINDOW_MODE_WINDOWED;
		cli.init_windowed = true;
	} else if (mode == "fullscreen") {
		cli.window_mode = DisplaySystemEnums::WINDOW_MODE_FULLSCREEN;
		cli.init_fullscreen = true;
	} else {
		cli.window_mode = DisplaySystemEnums::WINDOW_MODE_MAXIMIZED;
		cli.init_maximized = true;
	}
	if (cli.init_windowed) {
		cli.init_use_custom_pos = true;
		cli.init_custom_pos = config->get_value("EditorWindow", "position", Vector2i(0, 0));
	}
}

static Error read_editor_settings_early() {
	EarlySettingsRequest request;
	request.editor = cli.editor;
	request.project_manager = cli.project_manager;
	request.display_driver_given = !cli.display_driver.is_empty();
	EarlyEditorSettings found;
	const Error err = read_early_editor_settings(request, found);
	if (err != OK) {
		return err;
	}

	if (found.has_screen) {
		cli.init_screen = found.screen;
	}
	restore_editor_window_layout = found.restore_window_layout;
	editor_hints.accessibility_mode = found.accessibility_mode;
	editor_hints.tablet_driver = found.tablet_driver;
	init_expand_to_title = found.expand_to_title;
	init_display_scale = found.display_scale;
	init_custom_scale = found.custom_scale;
	if (found.file_read && cli.display_driver.is_empty()) {
		cli.display_driver = found.prefer_wayland ? "wayland" : "default";
	}
	return OK;
}

// A screen given on the command line wins over the one in the editor's settings.
static bool should_read_editor_settings() {
	return !cli.init_use_custom_screen && (cli.editor || cli.project_manager) && EditorPaths::get_singleton()->are_paths_valid();
}

// A self-contained editor keeps its files next to the executable. A project there would mix with them.
static bool is_self_contained_editor_in_project() {
	return found_project && EditorPaths::get_singleton()->is_self_contained() && ProjectSettings::get_singleton()->get_resource_path() == OS::get_singleton()->get_executable_path().get_base_dir();
}

// The editor and the project manager keep their window and screen in their own settings.
static Error load_editor_window_state() {
	if (!(cli.editor || cli.project_manager || cli.cmdline_tool)) {
		return OK;
	}
	BenchmarkZone zone("Startup", "Initialize Early Settings");
	EditorPaths::create();

	if (should_read_editor_settings()) {
		const Error err = read_editor_settings_early();
		if (err != OK) {
			return err;
		}
	}

	if (is_self_contained_editor_in_project()) {
		PRINT_ERROR("You are trying to run a self-contained editor at the same location as a project. This is not allowed, since editor files will mix with project files.");
		OS::get_singleton()->set_exit_code(EXIT_FAILURE);
		return FAILED;
	}

	const bool window_given_on_command_line = cli.init_use_custom_pos || cli.init_use_custom_screen || cli.init_windowed;
	if (cli.editor && !window_given_on_command_line && restore_editor_window_layout) {
		restore_remembered_editor_window();
	}
	if (cli.init_screen == EditorSettings::InitialScreen::INITIAL_SCREEN_AUTO) {
		cli.init_screen = DisplaySystemEnums::SCREEN_PRIMARY;
	}
	return OK;
}

static float ui_scale_for_choice(int in_choice) {
	switch (in_choice) {
		case 0:
			return EditorSettings::get_auto_display_scale();
		case 1:
			return 0.75;
		case 2:
			return 1.0;
		case 3:
			return 1.25;
		case 4:
			return 1.5;
		case 5:
			return 1.75;
		case 6:
			return 2.0;
		default:
			return init_custom_scale;
	}
}

// The project manager has a fixed size in units of its own scale, and opens in the middle of its screen.
static void size_and_center_project_manager() {
	if (!cli.project_manager) {
		return;
	}
	DisplaySystem *display = DisplaySystem::get_singleton();
	if (!(cli.force_res || use_custom_res)) {
		display->window_set_size(Size2(cli.window_size) * ui_scale_for_choice(init_display_scale), DisplaySystemEnums::MAIN_WINDOW_ID);
	}
	if (display->has_feature(DisplaySystemEnums::FEATURE_SUBWINDOWS) && !display->has_feature(DisplaySystemEnums::FEATURE_SELF_FITTING_WINDOWS)) {
		const Size2 real_size = display->window_get_size();
		const Rect2i screen_rect = display->screen_get_usable_rect(cli.init_screen);
		display->window_set_position(screen_rect.position + (screen_rect.size - real_size) / 2, DisplaySystemEnums::MAIN_WINDOW_ID);
	}
}

// A screen may have gone or moved since the last run. Pull the window back inside it.
static void fit_editor_window_to_screen() {
	DisplaySystem *display = DisplaySystem::get_singleton();
	// Some platforms allow only one fullscreen window, so the mode has to be checked again.
	if (!(cli.editor && cli.init_windowed) || display->window_get_mode() != DisplaySystemEnums::WINDOW_MODE_WINDOWED) {
		return;
	}
	const Vector2i size = display->window_get_size();
	const Vector2i position = display->window_get_position();
	const Rect2i screen_rect = display->screen_get_usable_rect(display->window_get_current_screen());

	const Vector2i end = screen_rect.get_end().min(position + size);
	const Vector2i new_position = screen_rect.get_position().max(end - size);
	const Vector2i new_size = display->window_get_min_size().max(end - new_position);
	if (position != end || size != new_size) {
		display->window_set_position(new_position);
		display->window_set_size(new_size);
	}
}
#endif // TOOLS_ENABLED

struct DisplayRequest {
	String rendering_driver;
	DisplaySystemEnums::Context context;
	bool has_position;
	Vector2i position;
};

static DisplaySystem *create_display_at(int in_index, const DisplayRequest &in_request, Error &out_err) {
	Vector2i position = in_request.position;
	return DisplaySystem::create(in_index, in_request.rendering_driver, cli.window_mode, window_vsync_mode, window_flags, in_request.has_position ? &position : nullptr, cli.window_size, cli.init_screen, in_request.context, cli.init_embed_parent_window_id, out_err);
}

// Tries the preferred display system, then the others. Headless is registered last and not a fallback,
// because nobody who did not ask for it wants it.
static Error create_display_system(int in_first_choice, const DisplayRequest &in_request) {
	Error err = OK;
	display_system = create_display_at(in_first_choice, in_request, err);
	if (err == OK && display_system != nullptr) {
		return OK;
	}

	const String failed_name = DisplaySystem::get_create_function_name(in_first_choice);
	for (int i = 0; i < DisplaySystem::get_create_function_count() - 1; i++) {
		if (i == in_first_choice) {
			continue;
		}
		PRINT_WARNING(vformat("Display driver %s failed, falling back to %s.", failed_name, DisplaySystem::get_create_function_name(i)));
		heap_delete(display_system);
		display_system = create_display_at(i, in_request, err);
		if (err == OK && display_system != nullptr) {
			return OK;
		}
	}

	PRINT_ERROR("Unable to create DisplaySystem, all display drivers failed.\nUse \"--headless\" command line argument to run the engine in headless mode if this is desired (e.g. for continuous integration).");
	destroy_and_clear(display_system);
	// A create function that gave no system and no error is still a failure.
	return err == OK ? FAILED : err;
}

// Takes down what setup2() built before the display, so setup() can report the failure.
static void abandon_systems() {
	end_init_level(NativeExtension::INITIALIZATION_LEVEL_SYSTEMS);
	unregister_system_types();
	destroy_and_clear(input);
	destroy_and_clear(tsman);
	destroy_physics_managers();
}

static DisplaySystemEnums::Context display_context() {
	if (cli.editor) {
		return DisplaySystemEnums::CONTEXT_EDITOR;
	}
	return cli.project_manager ? DisplaySystemEnums::CONTEXT_PROJECTMAN : DisplaySystemEnums::CONTEXT_ENGINE;
}

static void apply_embedded_window_settings() {
	// A window embedded in the editor has no border and is not maximized. Its position and size
	// came from --position and --resolution.
	cli.window_mode = DisplaySystemEnums::WINDOW_MODE_WINDOWED;
	window_flags = DisplaySystemEnums::WINDOW_FLAG_BORDERLESS_BIT;
	if (bool(GET_PROJECT_SETTING("display/window/size/transparent"))) {
		window_flags |= DisplaySystemEnums::WINDOW_FLAG_TRANSPARENT_BIT;
	}
}

static void choose_accessibility_mode() {
	if (cli.accessibility_mode_set) {
		return;
	}
	bool from_editor_settings = false;
#ifdef TOOLS_ENABLED
	from_editor_settings = cli.editor || cli.project_manager || cli.cmdline_tool;
#endif
	if (from_editor_settings) {
		cli.accessibility_mode = (AccessibilitySystemEnums::AccessibilityMode)editor_hints.accessibility_mode;
	} else {
		cli.accessibility_mode = (AccessibilitySystemEnums::AccessibilityMode)GET_PROJECT_SETTING("accessibility/general/accessibility_support").operator int64_t();
	}
}

static int display_driver_index() {
	if (cli.display_driver.is_empty()) {
		cli.display_driver = GET_PROJECT_SETTING("display/display_system/driver");
	}
	return driver_index_for(cli.display_driver, DisplaySystem::get_create_function_count(), [](int i) { return String(DisplaySystem::get_create_function_name(i)); });
}

static Error create_display_and_window() {
	BenchmarkZone zone("Systems", "Display");
	const int driver_index = display_driver_index();

	DisplayRequest request;
	request.has_position = cli.init_use_custom_pos;
	request.position = cli.init_custom_pos;
	request.context = display_context();
	request.rendering_driver = OS::get_singleton()->get_current_rendering_driver_name();

	const Color boot_color = DEFINE_PROJECT_SETTING_BASIC("application/boot_splash/bg_color", boot_splash_bg_color);
	DisplaySystem::set_early_window_clear_color_override(true, boot_color);
	DEFINE_PROJECT_SETTING_BASIC(PropertyInfo(Variant::PACKED_STRING_ARRAY, "application/boot_splash/startup_screens", PROPERTY_HINT_TYPE_STRING, vformat("%d/%d:*.ogv,*.png,*.jpg,*.jpeg,*.webp,*.svg", Variant::STRING, PROPERTY_HINT_FILE_PATH)), PackedStringArray());

	if (cli.init_embed_parent_window_id) {
		apply_embedded_window_settings();
	}
#ifdef TOOLS_ENABLED
	if ((cli.project_manager || cli.editor) && init_expand_to_title) {
		window_flags |= DisplaySystemEnums::WINDOW_FLAG_EXTEND_TO_TITLE_BIT;
	}
#endif
	choose_accessibility_mode();
	accessibility_system->set_mode(cli.accessibility_mode);

	const Error err = create_display_system(driver_index, request);
	if (err != OK) {
		return err;
	}
#ifdef TOOLS_ENABLED
	size_and_center_project_manager();
#endif
	if (display_system->has_feature(DisplaySystemEnums::FEATURE_SUBWINDOWS)) {
		display_system->show_window(DisplaySystemEnums::MAIN_WINDOW_ID);
	}
	if (display_system->has_feature(DisplaySystemEnums::FEATURE_ORIENTATION)) {
		display_system->screen_set_orientation(window_orientation);
	}
	return OK;
}

static const char *vsync_description(DisplaySystemEnums::VSyncMode in_mode) {
	switch (in_mode) {
		case DisplaySystemEnums::VSyncMode::VSYNC_DISABLED:
			return "Disabled";
		case DisplaySystemEnums::VSyncMode::VSYNC_ENABLED:
			return "Enabled - FPS will likely be capped to the monitor refresh rate.";
		case DisplaySystemEnums::VSyncMode::VSYNC_ADAPTIVE:
			return "Adaptive";
		case DisplaySystemEnums::VSyncMode::VSYNC_MAILBOX:
			return "Mailbox";
	}
	return "";
}

static void select_tablet_driver() {
	BenchmarkZone zone("Systems", "Tablet Driver");
	DEFINE_PROJECT_SETTING_RESTART_NO_VALUE("input_devices/pen_tablet/driver", "");
	DEFINE_PROJECT_SETTING_RESTART_NO_VALUE(PropertyInfo(Variant::STRING, "input_devices/pen_tablet/driver.windows", PROPERTY_HINT_ENUM, "auto,winink,wintab,dummy"), "");

	DisplaySystem *display = DisplaySystem::get_singleton();
#ifdef TOOLS_ENABLED
	if (cli.tablet_driver.is_empty() && editor_hints.tablet_driver != -1) {
		cli.tablet_driver = display->tablet_get_driver_name(editor_hints.tablet_driver);
	}
#endif
	if (cli.tablet_driver.is_empty()) {
		cli.tablet_driver = GET_PROJECT_SETTING("input_devices/pen_tablet/driver");
		if (cli.tablet_driver.is_empty()) {
			cli.tablet_driver = display->tablet_get_driver_name(0);
		}
	}

	for (int i = 0; i < display->tablet_get_driver_count(); i++) {
		if (cli.tablet_driver == display->tablet_get_driver_name(i)) {
			display->tablet_set_current_driver(display->tablet_get_driver_name(i));
			break;
		}
	}
	if (display->tablet_get_current_driver().is_empty()) {
		display->tablet_set_current_driver(display->tablet_get_driver_name(0));
	}
	print_verbose("Using \"" + display->tablet_get_current_driver() + "\" pen tablet driver...");
}

static void create_rendering_system() {
	BenchmarkZone zone("Systems", "Rendering");
	rendering_system = heap_new(RenderingSystemDefault(OS::get_singleton()->is_separate_thread_rendering_enabled()));
	rendering_system->init();
	rendering_system->set_render_loop_enabled(!cli.disable_render_loop);
	if (cli.profile_gpu || (!cli.editor && bool(GET_PROJECT_SETTING("debug/settings/stdout/print_gpu_profile")))) {
		rendering_system->set_print_gpu_profile(true);
	}
}

static void create_audio_system() {
	BenchmarkZone zone("Systems", "Audio");
	AudioDriverManager::initialize(audio_driver_idx);
	audio_system = heap_new(AudioSystem);
	audio_system->init();
}

static void report_startup_notices() {
	if (GET_PROJECT_SETTING("debug/settings/stdout/print_fps") || cli.print_fps) {
		// Printed so that an FPS figure stuck at the monitor's refresh rate can be explained.
		print_line(String("Requested V-Sync mode: ") + vsync_description(window_vsync_mode));
	}
	if (OS::get_singleton()->is_separate_thread_rendering_enabled()) {
		PRINT_WARNING("The separate rendering thread feature is experimental. Feel free to try it since it will eventually become a stable feature.\n"
					  "However, bear in mind that at the moment it can lead to project crashes or instability.\n"
					  "So, unless you want to test the engine, set the \"rendering/driver/threads/thread_model\" project setting to 'Safe'.");
	}
}

// The systems that need no project, in the order they depend on each other.
Error Main::create_systems() {
	BenchmarkZone zone("Startup", "Systems");

	add_dummy_text_system();
	create_system_managers();
	register_system_types();
	{
		BenchmarkZone modules("Systems", "Modules and Extensions");
		begin_init_level(NativeExtension::INITIALIZATION_LEVEL_SYSTEMS);
	}
	{
		BenchmarkZone input_zone("Systems", "Input");
		input = heap_new(Input);
		OS::get_singleton()->initialize_joypads();
	}

	const Error display_error = create_display_and_window();
	if (display_error != OK) {
		abandon_systems();
		return display_error;
	}

#ifdef RD_ENABLED
	// The frame cap reaches the rendering device only once the display exists.
	if (RenderingDevice *device = RenderingDevice::get_singleton()) {
		device->_set_max_fps(engine->get_max_fps());
	}
#endif
#ifdef TOOLS_ENABLED
	fit_editor_window_to_screen();
#endif
	report_startup_notices();
	select_tablet_driver();
	create_rendering_system();
#ifdef UNIX_ENABLED
	// The warning comes after the renderer and before the audio, which a root user may not reach.
	if (OS::get_singleton()->get_environment("USER") == "root" && !OS::get_singleton()->has_environment("ORBLIT_SILENCE_ROOT_WARNING")) {
		PRINT_WARNING("Started the engine as `root`/superuser. This is a security risk, and subsystems like audio may not work correctly.\nSet the environment variable `ORBLIT_SILENCE_ROOT_WARNING` to 1 to silence this warning.");
	}
#endif
	create_audio_system();
#ifndef XR_DISABLED
	{
		BenchmarkZone xr_zone("Systems", "XR");
		xr_system = heap_new(XRSystem);
	}
#endif
	return OK;
}

// The window opens in the mode asked for on the command line, unless the editor embeds it.
static void apply_requested_window_mode() {
	if (cli.init_embed_parent_window_id || cli.init_windowed) {
		return;
	}
	DisplaySystem *display = DisplaySystem::get_singleton();
	if (cli.init_maximized) {
		display->window_set_mode(DisplaySystemEnums::WINDOW_MODE_MAXIMIZED);
	} else if (cli.init_fullscreen) {
		display->window_set_mode(DisplaySystemEnums::WINDOW_MODE_FULLSCREEN);
	}
}

static void define_icon_settings() {
	DEFINE_PROJECT_SETTING_BASIC(PropertyInfo(Variant::STRING, "application/config/icon", PROPERTY_HINT_FILE, "*.png,*.bmp,*.hdr,*.jpg,*.jpeg,*.svg,*.tga,*.exr,*.webp"), String());
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::STRING, "application/config/macos_native_icon", PROPERTY_HINT_FILE, "*.icns"), String());
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::STRING, "application/config/windows_native_icon", PROPERTY_HINT_FILE, "*.ico"), String());
}

static void configure_pointer_emulation() {
	Input *pointer_input = Input::get_singleton();
	if (!pointer_input) {
		return;
	}
	const bool agile_flushing = DEFINE_PROJECT_SETTING("input_devices/buffering/agile_event_flushing", false);
	pointer_input->set_agile_input_event_flushing(agile_flushing);

	const bool is_tool = cli.editor || cli.project_manager;
	// A touchscreen that exists is the better source of touches than a mouse that pretends.
	if (bool(DEFINE_PROJECT_SETTING_BASIC("input_devices/pointing/emulate_touch_from_mouse", false)) && !is_tool && !DisplaySystem::get_singleton()->is_touchscreen_available()) {
		pointer_input->set_emulate_touch_from_mouse(true);
	}
	pointer_input->set_emulate_mouse_from_touch(bool(DEFINE_PROJECT_SETTING_BASIC("input_devices/pointing/emulate_mouse_from_touch", true)));
	if (cli.editor) {
		pointer_input->set_emulate_mouse_from_touch(true);
	}
}

// The hint lists the drivers a user can pick. Dummy cannot draw text, so choosing it would break the editor.
// Only one separator is ever added, so a third driver is joined without a comma.
static String text_driver_choices() {
	String choices;
	for (int i = 0; i < TextSystemManager::get_singleton()->get_interface_count(); i++) {
		const String driver_name = TextSystemManager::get_singleton()->get_interface(i)->get_name();
		if (driver_name == "Dummy") {
			continue;
		}
		if (!choices.is_empty() && !choices.contains_char(',')) {
			choices += ",";
		}
		choices += driver_name;
	}
	return choices;
}

static Error setup_text_systems() {
	BenchmarkZone zone("Startup", "Text Server");
	DEFINE_PROJECT_SETTING_RESTART("internationalization/rendering/text_driver", "");
	ProjectSettings::get_singleton()->set_custom_property_info(PropertyInfo(Variant::STRING, "internationalization/rendering/text_driver", PROPERTY_HINT_ENUM, text_driver_choices()));
	if (cli.text_driver.is_empty()) {
		cli.text_driver = GET_PROJECT_SETTING("internationalization/rendering/text_driver");
	}
	return activate_text_system(cli.text_driver);
}

// The movie writer has to exist before the scene layer is done, because
// an extension may bring its own writer for the file type.
static void open_movie_writer() {
	const String path = Engine::get_singleton()->get_write_movie_path();
	if (path.is_empty()) {
		return;
	}
	movie_writer = MovieWriter::find_writer_for_file(path);
	if (movie_writer == nullptr) {
		PRINT_ERROR("Can't find movie writer for file type, aborting: " + path);
		Engine::get_singleton()->set_write_movie_path(String());
	}
}

static void start_scene_layer() {
	BenchmarkZone zone("Startup", "Scene");
	// The theme database comes first so that scene types can register their theme items.
	// The default theme waits for the modules and the script system.
	initialize_theme_db();
	start_navigation_systems();

	register_scene_types();
	register_backend_types();
	register_scene_singletons();
	{
		BenchmarkZone modules("Scene", "Modules and Extensions");
		begin_init_level(NativeExtension::INITIALIZATION_LEVEL_SCENE);
	}
	open_movie_writer();
}

static void register_platform_layer() {
	BenchmarkZone zone("Startup", "Platforms");
	register_platform_apis();
}

static void apply_custom_mouse_cursor() {
	DEFINE_PROJECT_SETTING_BASIC(PropertyInfo(Variant::STRING, "display/mouse_cursor/custom_image", PROPERTY_HINT_FILE, "*.png,*.bmp,*.hdr,*.jpg,*.jpeg,*.svg,*.tga,*.exr,*.webp"), String());
	DEFINE_PROJECT_SETTING_BASIC("display/mouse_cursor/custom_image_hotspot", Vector2());
	DEFINE_PROJECT_SETTING_BASIC("display/mouse_cursor/tooltip_position_offset", Point2(10, 10));

	const String image_path = GET_PROJECT_SETTING("display/mouse_cursor/custom_image");
	if (image_path.is_empty()) {
		return;
	}
	Ref<Texture2D> cursor = ResourceLoader::load(image_path);
	if (cursor.is_valid()) {
		const Vector2 hotspot = GET_PROJECT_SETTING("display/mouse_cursor/custom_image_hotspot");
		Input::get_singleton()->set_custom_mouse_cursor(cursor, Input::CursorShape::CURSOR_ARROW, hotspot);
	}
}

static void start_physics_systems() {
#ifndef PHYSICS_PLANAR_DISABLED
	PhysicsSystem2DManager::initialize_system();
#endif
#ifndef PHYSICS_SPATIAL_DISABLED
	PhysicsSystem3DManager::initialize_system();
#endif
}

// What needs the modules and the scripts to be ready.
static void finish_setup() {
	BenchmarkZone zone("Startup", "Finalize Setup");
	camera_system = CameraSystem::create();
	start_physics_systems();
	register_system_singletons();

	// This loads the global classes, so it comes before custom loaders and savers are registered.
	ScriptSystem::init_languages();

#ifdef TOOLS_ENABLED
	// A project without a UID cache, or with a bad one, would print invalid UID errors
	// on startup. The editor scans the disk for the missing UID instead.
	if (cli.editor) {
		ResourceUID::scan_for_uid_on_startup = EditorFileSystem::scan_for_uid;
	}
#endif

	theme_db->initialize_theme();
	audio_system->load_default_bus_layout();

#ifdef DEBUG_ENABLED
	if (cli.use_debug_profiler && EngineDebugger::is_active()) {
		// The "scripts" profiler is the one local debugging uses.
		EngineDebugger::get_singleton()->profiler_enable("scripts", true);
	}
#endif

	if (!cli.project_manager) {
		// The editor imports the textures itself and reloads them later, so it does not load them now.
		rendering_system->global_shader_parameters_load_settings(!cli.editor);
	}
}

void Main::prepare_window(bool in_show_boot_logo) {
	BenchmarkZone zone("Startup", "Setup Window and Boot");
	MAIN_PRINT("Main: Setup Logo");

	apply_requested_window_mode();
	const Color clear = DEFINE_PROJECT_SETTING_BASIC("rendering/environment/defaults/default_clear_color", Color(0.3, 0.3, 0.3));
	RenderingSystem::get_singleton()->set_default_clear_color(clear);
	if (in_show_boot_logo) {
		setup_boot_logo();
	}
	DisplaySystem::set_early_window_clear_color_override(false);

	define_icon_settings();
	configure_pointer_emulation();
}

Error Main::setup2(bool in_show_boot_logo) {
	OrblitProfileZone("setup2");
	BenchmarkZone zone("Startup", "Main::Setup2");

	Thread::make_main_thread(); // Whichever thread calls this becomes the main thread.
	set_current_thread_safe_for_nodes(true);

	// Rich formatting would write ANSI escape codes into log files.
	print_header(false);

	Error err = OK;
#ifdef TOOLS_ENABLED
	err = load_editor_window_state();
	if (err != OK) {
		return err;
	}
#endif
	err = create_systems();
	if (err != OK) {
		return err;
	}
#ifndef WEB_ENABLED
	// A blank line for readability.
	Engine::get_singleton()->print_header("");
#endif
	register_core_singletons();

	prepare_window(in_show_boot_logo);

	MAIN_PRINT("Main: Load Translations and Remaps");
	{
		BenchmarkZone translations("Startup", "Translations and Remaps");
		setup_translations();
	}

	MAIN_PRINT("Main: Load TextSystem");
	err = setup_text_systems();
	if (err != OK) {
		return err;
	}

	MAIN_PRINT("Main: Load Scene Types");
	start_scene_layer();
#ifdef TOOLS_ENABLED
	begin_editor_layer();
#endif
	MAIN_PRINT("Main: Load Platforms");
	register_platform_layer();
	apply_custom_mouse_cursor();

	MAIN_PRINT("Main: Load Physics");
	finish_setup();

	_start_success = true;
	ClassRegistry::set_current_api(ClassRegistry::API_NONE); // No more APIs are registered from here on.
	print_verbose("CORE API HASH: " + uitos(ClassRegistry::get_api_hash(ClassRegistry::API_CORE)));
	print_verbose("EDITOR API HASH: " + uitos(ClassRegistry::get_api_hash(ClassRegistry::API_EDITOR)));
	MAIN_PRINT("Main: Done");
	return OK;
}

#if defined(TOOLS_ENABLED) || !defined(WEB_ENABLED)
// The boot image is the project's own, a transparent pixel, or the default.
static String custom_boot_logo_path() {
	String path = DEFINE_PROJECT_SETTING_BASIC(PropertyInfo(Variant::STRING, "application/boot_splash/image", PROPERTY_HINT_FILE, "*.png"), String());
	if (!path.begins_with("uid://")) {
		return path;
	}
	// The UID cache may be missing or bad, so the UID can be unknown. The project files cannot be
	// scanned yet because the importers are not loaded, so the custom logo is skipped this time
	// and no error is printed.
	const ResourceUID::ID logo_id = ResourceUID::get_singleton()->text_to_id(path);
	if (!ResourceUID::get_singleton()->has_id(logo_id)) {
		return String();
	}
	return ResourceUID::get_singleton()->get_id_path(logo_id).strip_edges();
}

static Ref<Image> hidden_boot_logo() {
	Ref<Image> logo;
	logo.instantiate();
	logo->initialize_data(1, 1, false, Image::FORMAT_RGBA8);
	logo->set_pixel(0, 0, Color(0, 0, 0, 0));
	return logo;
}

// An invalid reference means the default splash is shown.
static Ref<Image> load_boot_logo(bool in_show_image, const String &in_path) {
#ifdef TOOLS_ENABLED
	const bool show_image = in_show_image;
#else
	// An exported game fades its launch screens in from the plain boot color.
	const bool show_image = in_show_image && !in_path.is_empty();
#endif
	if (!show_image) {
		return hidden_boot_logo();
	}
	Ref<Image> logo;
	if (in_path.is_empty()) {
		return logo;
	}
	logo.instantiate();
	if (ImageLoader::load_image(in_path, logo)) {
		const String hint = in_path.ends_with(".png") ? "" : "The only supported format is PNG.";
		PRINT_ERROR("Non-existing or invalid boot splash at '" + in_path + "'. " + hint + " Loading default splash.");
	}
	return logo;
}

static Color boot_background_color() {
	Color color = GET_PROJECT_SETTING("application/boot_splash/bg_color");
#if defined(TOOLS_ENABLED) && !defined(NO_EDITOR_SPLASH)
	const bool is_tool = cli.editor || cli.project_manager;
	color = DEFINE_PROJECT_SETTING_BASIC("application/boot_splash/bg_color", is_tool ? boot_splash_editor_bg_color : boot_splash_bg_color);
#endif
	return color;
}

#ifndef NO_DEFAULT_BOOT_LOGO
static void show_default_splash(const Color &in_background) {
	MAIN_PRINT("Main: Create bootsplash");
#if defined(TOOLS_ENABLED) && !defined(NO_EDITOR_SPLASH)
	Ref<Image> splash = (cli.editor || cli.project_manager) ? heap_new(Image(boot_splash_editor_png)) : heap_new(Image(boot_splash_png));
#else
	Ref<Image> splash = heap_new(Image(boot_splash_png));
#endif
	RenderingSystem::get_singleton()->set_default_clear_color(in_background);
	RenderingSystem::get_singleton()->set_boot_image_with_stretch(splash, in_background, RenderingSystemEnums::SPLASH_STRETCH_MODE_DISABLED);
}
#endif

static void show_boot_screen() {
	const bool show_image = DEFINE_PROJECT_SETTING_BASIC("application/boot_splash/show_image", true);
	const RenderingSystemEnums::SplashStretchMode stretch_mode = DEFINE_PROJECT_SETTING_BASIC(PropertyInfo(Variant::INT, "application/boot_splash/stretch_mode", PROPERTY_HINT_ENUM, "Disabled,Keep,Keep Width,Keep Height,Cover,Ignore"), 1);
	const bool use_filter = DEFINE_PROJECT_SETTING_BASIC("application/boot_splash/use_filter", true);
	const String logo_path = custom_boot_logo_path();

	Ref<Image> logo = load_boot_logo(show_image, logo_path);
	const Color background = boot_background_color();
	if (logo.is_valid()) {
		RenderingSystem::get_singleton()->set_boot_image_with_stretch(logo, background, stretch_mode, use_filter);
	} else {
#ifndef NO_DEFAULT_BOOT_LOGO
		show_default_splash(background);
#endif
	}

#if defined(TOOLS_ENABLED) && defined(MACOS_ENABLED)
	if (DisplaySystem::get_singleton()->has_feature(DisplaySystemEnums::FEATURE_ICON) && OS::get_singleton()->get_bundle_icon_path().is_empty()) {
		Ref<Image> icon = heap_new(Image(app_icon_png));
		DisplaySystem::get_singleton()->set_icon(icon);
	}
#endif
}
#endif

void Main::setup_boot_logo() {
	OrblitProfileZone("setup_boot_logo");
	MAIN_PRINT("Main: Load Boot Image");
#if defined(TOOLS_ENABLED) || !defined(WEB_ENABLED)
	show_boot_screen();
#endif
	RenderingSystem::get_singleton()->set_default_clear_color(GET_PROJECT_SETTING("rendering/environment/defaults/default_clear_color"));
}

// Only an exported game with a window shows the launch screens.
static bool shows_launch_splash() {
	// Asked at run time. An #ifdef here drops the only use of LaunchSplash from
	// editor builds, and GNU ld then cannot link the class for its tests.
	return OS::get_singleton()->has_feature("template") && DisplaySystem::get_singleton()->get_name() != "headless";
}

// Everything the main loop needs to know about frame timings.
static MainTimerSync main_timer_sync;

#ifdef TOOLS_ENABLED
struct ExportRequest {
	String preset;
	bool debug = false;
	bool pack_only = false;
	bool patch = false;
	bool install_android_build_template = false;
	Vector<String> patches;
};
#endif

// What start() reads from the arguments the command line parser left over.
struct StartRequest {
	String positional_arg;
	String game_path;
	String script;
	String main_loop_type;
	bool check_only = false;
	bool has_icon = false;
#ifdef TOOLS_ENABLED
	String doc_tool_path;
	bool doc_tool_path_is_implicit = false;
	BitField<DocTools::GenerateFlags> doc_flags = {};
	ExportRequest export_request;
#endif

	void clear_run_overrides() {
		script = String();
		game_path = String();
		main_loop_type = String();
	}
};

// Whether an argument was a start() option, and how many of the arguments after it it took.
enum class StartArg {
	NOT_MATCHED,
	TAKEN,
	TAKEN_WITH_VALUE,
	FAILED,
};

#ifdef TOOLS_ENABLED
static bool read_tool_flag(const String &in_arg, StartRequest &io_request) {
	if (in_arg == "--no-docbase") {
		io_request.doc_flags.set_flag(DocTools::GENERATE_FLAG_SKIP_BASIC_TYPES);
	} else if (in_arg == "--native-extension-docs") {
		io_request.doc_flags.set_flag(DocTools::GENERATE_FLAG_SKIP_BASIC_TYPES);
		io_request.doc_flags.set_flag(DocTools::GENERATE_FLAG_EXTENSION_CLASSES_ONLY);
	} else if (in_arg == "-e" || in_arg == "--editor") {
		cli.editor = true;
	} else if (in_arg == "-p" || in_arg == "--project-manager") {
		cli.project_manager = true;
	} else if (in_arg == "--recovery-mode") {
		cli.recovery_mode = true;
	} else if (in_arg == "--install-android-build-template") {
		io_request.export_request.install_android_build_template = true;
	} else {
		return false;
	}
	return true;
}

// --doctool takes a path, unless the next argument is another option. Then the working folder is meant.
static StartArg read_doc_tool_option(const String &in_value, bool in_has_value, StartRequest &io_request) {
	const bool takes_value = in_has_value && !in_value.begins_with("-");
	io_request.doc_tool_path = takes_value ? in_value : String(".");
	if (!takes_value) {
		io_request.doc_tool_path_is_implicit = true;
	}
	return takes_value ? StartArg::TAKEN_WITH_VALUE : StartArg::TAKEN;
}

static StartArg read_export_option(const String &in_arg, const String &in_value, StartRequest &io_request) {
	const bool exports_pack = in_arg == "--export-pack" || in_arg == "--export-patch";
	if (!(in_arg == "--export-release" || in_arg == "--export-debug" || exports_pack)) {
		return StartArg::NOT_MATCHED;
	}
	RETURN_VALUE_IF_MSG(!cli.editor && !found_project, StartArg::FAILED, "Please provide a valid project path when exporting, aborting.");
	cli.editor = true; // Exporting runs in the editor.
	ExportRequest &request = io_request.export_request;
	request.preset = in_value;
	request.debug = request.debug || in_arg == "--export-debug";
	request.pack_only = request.pack_only || exports_pack;
	request.patch = request.patch || in_arg == "--export-patch";
	return StartArg::TAKEN_WITH_VALUE;
}
#endif // TOOLS_ENABLED

static StartArg read_scene_option([[maybe_unused]] const String &in_value, [[maybe_unused]] bool in_has_value, [[maybe_unused]] StartRequest &io_request) {
#if defined(OVERRIDE_PATH_ENABLED)
	if (!in_has_value) {
		RETURN_VALUE_AFTER_ERROR_MSG(StartArg::FAILED, "Missing scene path, aborting.");
	}
	io_request.game_path = ResourceUID::ensure_path(in_value);
	return StartArg::TAKEN_WITH_VALUE;
#else
	PRINT_ERROR(
			"`--scene` was specified on the command line, but this Orblit binary was compiled without support for path overrides. Aborting.\n"
			"To be able to use it, use the `disable_path_overrides=no` SCons option when compiling Orblit.\n");
	return StartArg::FAILED;
#endif
}

static bool is_scene_file_name(const String &in_path) {
	return in_path.ends_with(".oscnb") || in_path.ends_with(".oscn") || in_path.ends_with(".oresb") || in_path.ends_with(".ores");
}

// The first argument that is not an option may name a scene to run.
static StartArg read_positional_argument(const String &in_arg, StartRequest &io_request) {
	io_request.positional_arg = in_arg;
	const String scene_path = ResourceUID::ensure_path(in_arg);
	// Only a file name that belongs to scenes counts. A project can then use other arguments for
	// itself, for example to open a file dropped on the executable.
	if (!is_scene_file_name(scene_path)) {
		return StartArg::TAKEN;
	}
#if defined(OVERRIDE_PATH_ENABLED)
	io_request.game_path = scene_path;
	return StartArg::TAKEN;
#else
	PRINT_ERROR(
			"Scene path was specified on the command line, but this Orblit binary was compiled without support for path overrides. Aborting.\n"
			"To be able to use it, use the `disable_path_overrides=no` SCons option when compiling Orblit.\n");
	return StartArg::FAILED;
#endif
}

static StartArg read_valued_option(const String &in_arg, const String &in_value, StartRequest &io_request) {
	if (in_arg == "-s" || in_arg == "--script") {
		io_request.script = in_value;
		return StartArg::TAKEN_WITH_VALUE;
	}
	if (in_arg == "--main-loop") {
		io_request.main_loop_type = in_value;
		return StartArg::TAKEN_WITH_VALUE;
	}
#ifdef TOOLS_ENABLED
	if (in_arg == "--doctool") {
		return read_doc_tool_option(in_value, true, io_request);
	}
	if (in_arg == "--patches") {
		io_request.export_request.patches = in_value.split(",", false);
		return StartArg::TAKEN_WITH_VALUE;
	}
	return read_export_option(in_arg, in_value, io_request);
#else
	return StartArg::NOT_MATCHED;
#endif
}

static StartArg read_start_argument(const String &in_arg, const String &in_next, bool in_has_next, StartRequest &io_request) {
#ifdef TOOLS_ENABLED
	if (read_tool_flag(in_arg, io_request)) {
		return StartArg::TAKEN;
	}
#endif
	if (in_arg == "--check-only") {
		io_request.check_only = true;
		return StartArg::TAKEN;
	}
	if (in_arg == "--scene") {
		return read_scene_option(in_next, in_has_next, io_request);
	}
	if (in_arg.length() && in_arg[0] != '-' && io_request.positional_arg.is_empty() && io_request.game_path.is_empty()) {
		return read_positional_argument(in_arg, io_request);
	}
	if (in_has_next) {
		return read_valued_option(in_arg, in_next, io_request);
	}
	if (in_arg.begins_with("--export-")) {
		RETURN_VALUE_AFTER_ERROR_MSG(StartArg::FAILED, "Missing export preset name, aborting.");
	}
#ifdef TOOLS_ENABLED
	if (in_arg == "--doctool") {
		return read_doc_tool_option(String(), false, io_request);
	}
#endif
	return StartArg::NOT_MATCHED;
}

static bool read_start_arguments(StartRequest &out_request) {
	Vector<String> args;
	for (const String &arg : OS::get_singleton()->get_cmdline_args()) {
		args.push_back(arg);
	}
	for (int i = 0; i < args.size(); i++) {
		const bool has_next = i + 1 < args.size();
		const StartArg outcome = read_start_argument(args[i], has_next ? args[i + 1] : String(), has_next, out_request);
		if (outcome == StartArg::FAILED) {
			return false;
		}
		if (outcome == StartArg::TAKEN_WITH_VALUE) {
			i++;
		}
	}
	return true;
}

#ifdef TOOLS_ENABLED
// The documentation and API tools run instead of the engine, and end the process.
static std::optional<int> run_tool_request(const StartRequest &in_request) {
	if (!in_request.doc_tool_path.is_empty()) {
		return run_doc_tool(in_request.doc_tool_path, in_request.doc_tool_path_is_implicit, in_request.doc_flags);
	}
	int exit_code = EXIT_SUCCESS;
	if (run_extension_dump(cli, exit_code)) {
		return exit_code;
	}
	return std::nullopt;
}
#endif

// A project can ignore what the command line asks to run. A build without path overrides always does.
static void drop_run_overrides_if_disabled(StartRequest &io_request) {
#if defined(OVERRIDE_PATH_ENABLED)
#ifndef TOOLS_ENABLED
	if (bool(GET_PROJECT_SETTING("application/config/disable_project_settings_override"))) {
		io_request.clear_run_overrides();
	}
#endif
#else
	io_request.clear_run_overrides();
#endif
}

static bool pick_main_scene(StartRequest &io_request) {
	if (!io_request.script.is_empty() || !io_request.game_path.is_empty()) {
		return true;
	}
	const String main_scene = GET_PROJECT_SETTING("application/run/main_scene");
	if (!main_scene.begins_with("uid://")) {
		io_request.game_path = main_scene;
		return true;
	}
	const ResourceUID::ID id = ResourceUID::get_singleton()->text_to_id(main_scene);
	if (!cli.editor && !ResourceUID::get_singleton()->has_id(id) && !FileAccess::exists(ResourceUID::get_singleton()->get_cache_file())) {
		const String message = "Main scene's path could not be resolved from UID. Make sure the project is imported first. Aborting.";
		OS::get_singleton()->alert(message);
		RETURN_VALUE_AFTER_ERROR_MSG(false, message);
	}
	io_request.game_path = ResourceUID::get_singleton()->get_id_path(id);
	return true;
}

#ifdef TOOLS_ENABLED
// Reaching this far with nothing to run means the arguments were not understood.
// It is a brittle check. If valid usage triggers it, it needs more care.
static bool has_something_to_run(const StartRequest &in_request) {
	const bool names_a_loop = !in_request.script.is_empty() || !in_request.main_loop_type.is_empty();
	if (cli.editor || cli.project_manager || cli.cmdline_tool || names_a_loop || !in_request.game_path.is_empty()) {
		return true;
	}
	const String message = "Couldn't detect whether to run the editor, the project manager or a specific project. Aborting.";
	OS::get_singleton()->alert(message);
	RETURN_VALUE_AFTER_ERROR_MSG(false, message);
}
#endif

// A script gives the loop its type through its base class.
static MainLoop *instantiate_script_loop(const Ref<Script> &in_script) {
	Object *object = ClassRegistry::instantiate(in_script->get_instance_base_type());
	MainLoop *loop = Object::cast_to<MainLoop>(object);
	if (!loop) {
		heap_delete(object);
		return nullptr;
	}
	loop->set_script(in_script);
	return loop;
}

static std::optional<int> load_script_main_loop(const StartRequest &in_request, MainLoop *&out_loop) {
	Ref<Script> script_res = ResourceLoader::load(in_request.script);
	RETURN_VALUE_IF_MSG(script_res.is_null(), EXIT_FAILURE, "Can't load script: " + in_request.script);
	if (in_request.check_only) {
		return script_res->is_script_valid() ? EXIT_SUCCESS : EXIT_FAILURE;
	}
	if (!script_res->can_instantiate()) {
		return EXIT_FAILURE;
	}
	MainLoop *loop = instantiate_script_loop(script_res);
	if (!loop) {
		const String message = vformat("Can't load the script \"%s\" as it doesn't inherit from Stage or MainLoop.", in_request.script);
		OS::get_singleton()->alert(message);
		RETURN_VALUE_AFTER_ERROR_MSG(EXIT_FAILURE, message);
	}
	out_loop = loop;
	return std::nullopt;
}

static std::optional<int> load_global_class_main_loop(const String &in_class_name, MainLoop *&out_loop) {
	Ref<Script> script_res = ResourceLoader::load(ScriptSystem::get_global_class_path(in_class_name));
	if (script_res.is_null()) {
		OS::get_singleton()->alert("Error: Could not load MainLoop script type: " + in_class_name);
		RETURN_VALUE_AFTER_ERROR_MSG(EXIT_FAILURE, vformat("Could not load global class %s.", in_class_name));
	}
	MainLoop *loop = instantiate_script_loop(script_res);
	if (!loop) {
		OS::get_singleton()->alert("Error: Invalid MainLoop script base type: " + script_res->get_instance_base_type());
		RETURN_VALUE_AFTER_ERROR_MSG(EXIT_FAILURE, vformat("The global class %s does not inherit from Stage or MainLoop.", in_class_name));
	}
	out_loop = loop;
	return std::nullopt;
}

static std::optional<int> instantiate_main_loop_class(const String &in_class_name, MainLoop *&out_loop) {
	if (!ClassRegistry::class_exists(in_class_name)) {
		OS::get_singleton()->alert("Error: MainLoop type doesn't exist: " + in_class_name);
		return EXIT_FAILURE;
	}
	Object *object = ClassRegistry::instantiate(in_class_name);
	RETURN_VALUE_IF_NULL_MSG(object, EXIT_FAILURE, "Can't instance MainLoop type.");
	out_loop = Object::cast_to<MainLoop>(object);
	if (!out_loop) {
		heap_delete(object);
		RETURN_VALUE_AFTER_ERROR_MSG(EXIT_FAILURE, "Invalid MainLoop type.");
	}
	return std::nullopt;
}

// The loop is the editor's stage, a script, a global class from the project, or a class by name.
static std::optional<int> create_main_loop(StartRequest &io_request, MainLoop *&out_loop) {
	if (cli.editor) {
		out_loop = heap_new(Stage);
	}
	if (io_request.main_loop_type.is_empty()) {
		io_request.main_loop_type = GET_PROJECT_SETTING("application/run/main_loop_type");
	}
	if (!io_request.script.is_empty()) {
		return load_script_main_loop(io_request, out_loop);
	}

	const String &type = io_request.main_loop_type;
	if (!cli.editor && !ClassRegistry::class_exists(type) && ScriptSystem::is_global_class(type)) {
		const std::optional<int> failure = load_global_class_main_loop(type, out_loop);
		if (failure) {
			return failure;
		}
	}
	if (out_loop) {
		return std::nullopt;
	}
	if (type.is_empty()) {
		io_request.main_loop_type = "Stage";
	}
	return instantiate_main_loop_class(io_request.main_loop_type, out_loop);
}

#ifdef DEBUG_ENABLED
template <typename NavigationSystemType>
static void enable_navigation_debug(NavigationSystemType *in_navigation, bool in_show_navigation, bool in_show_avoidance) {
	if (in_show_navigation) {
		in_navigation->set_debug_navigation_enabled(true);
	}
	if (in_show_avoidance) {
		in_navigation->set_debug_avoidance_enabled(true);
	}
	in_navigation->set_active(true);
	in_navigation->set_debug_enabled(true);
}

static void apply_debug_hints(Stage &io_stage) {
	if (cli.debug_collisions) {
#ifndef PHYSICS_PLANAR_DISABLED
		PhysicsSystem2D::get_singleton()->debug_set_enabled(true);
#endif
#ifndef PHYSICS_SPATIAL_DISABLED
		PhysicsSystem3D::get_singleton()->debug_set_enabled(true);
#endif
	}
	if (cli.debug_paths) {
		io_stage.set_debug_paths_hint(true);
	}
	if (cli.debug_navigation) {
		io_stage.set_debug_navigation_hint(true);
	}
	if (cli.debug_navigation || cli.debug_avoidance) {
#ifndef NAVIGATION_PLANAR_DISABLED
		enable_navigation_debug(NavigationSystem2D::get_singleton(), cli.debug_navigation, cli.debug_avoidance);
#endif
#ifndef NAVIGATION_SPATIAL_DISABLED
		enable_navigation_debug(NavigationSystem3D::get_singleton(), cli.debug_navigation, cli.debug_avoidance);
#endif
	}
	if (cli.debug_canvas_item_redraw) {
		RenderingSystem::get_singleton()->canvas_item_set_debug_redraw(true);
	}
	if (cli.debug_mute_audio) {
		AudioSystem::get_singleton()->set_debug_mute(true);
	}
}
#endif // DEBUG_ENABLED

static void apply_content_scale(Window &io_root) {
	const String mode = GET_PROJECT_SETTING("display/window/stretch/mode");
	const String aspect = GET_PROJECT_SETTING("display/window/stretch/aspect");
	const Size2i size = Size2i(GET_PROJECT_SETTING("display/window/size/viewport_width"), GET_PROJECT_SETTING("display/window/size/viewport_height"));
	const real_t scale = GET_PROJECT_SETTING("display/window/stretch/scale");
	const String scale_mode = GET_PROJECT_SETTING("display/window/stretch/scale_mode");

	Window::ContentScaleMode content_mode = Window::CONTENT_SCALE_MODE_DISABLED;
	if (mode == "canvas_items") {
		content_mode = Window::CONTENT_SCALE_MODE_CANVAS_ITEMS;
	} else if (mode == "viewport") {
		content_mode = Window::CONTENT_SCALE_MODE_VIEWPORT;
	}

	static const struct {
		const char *name;
		Window::ContentScaleAspect aspect;
	} ASPECTS[] = {
		{ "keep", Window::CONTENT_SCALE_ASPECT_KEEP },
		{ "keep_width", Window::CONTENT_SCALE_ASPECT_KEEP_WIDTH },
		{ "keep_height", Window::CONTENT_SCALE_ASPECT_KEEP_HEIGHT },
		{ "expand", Window::CONTENT_SCALE_ASPECT_EXPAND },
	};
	Window::ContentScaleAspect content_aspect = Window::CONTENT_SCALE_ASPECT_IGNORE;
	for (const auto &entry : ASPECTS) {
		if (aspect == entry.name) {
			content_aspect = entry.aspect;
		}
	}

	io_root.set_content_scale_mode(content_mode);
	io_root.set_content_scale_aspect(content_aspect);
	io_root.set_content_scale_stretch(scale_mode == "integer" ? Window::CONTENT_SCALE_STRETCH_INTEGER : Window::CONTENT_SCALE_STRETCH_FRACTIONAL);
	io_root.set_content_scale_size(size);
	io_root.set_content_scale_factor(scale);
}

// Window settings that a running project takes from its own project settings.
static void apply_game_window_settings(Stage &io_stage) {
	Window *root = io_stage.get_root();
	apply_content_scale(*root);

	String app_name = GET_PROJECT_SETTING("application/config/name");
	app_name = TranslationSystem::get_singleton()->translate(app_name);
#ifdef DEBUG_ENABLED
	// The suffix tells the user that a debug build runs the project, which is slower.
	DisplaySystem::get_singleton()->window_set_title(vformat("%s (DEBUG)", app_name));
#else
	DisplaySystem::get_singleton()->window_set_title(app_name);
#endif

	root->set_snap_controls_to_pixels(bool(GET_PROJECT_SETTING("gui/common/snap_controls_to_pixels")));
	root->set_drag_threshold(int(GET_PROJECT_SETTING("gui/common/drag_threshold")));
	root->set_use_oversampling(bool(GET_PROJECT_SETTING("gui/fonts/dynamic_fonts/use_oversampling")));
	root->set_default_canvas_item_texture_filter(Viewport::DefaultCanvasItemTextureFilter(int(GET_PROJECT_SETTING("rendering/textures/canvas_textures/default_texture_filter"))));
	root->set_default_canvas_item_texture_repeat(Viewport::DefaultCanvasItemTextureRepeat(int(GET_PROJECT_SETTING("rendering/textures/canvas_textures/default_texture_repeat"))));
}

#ifdef TOOLS_ENABLED
static void use_editor_translation_domain(Stage &io_stage) {
	io_stage.get_root()->set_translation_domain("orblit.editor");
	if (cli.editor_pseudolocalization) {
		translation_system->get_editor_domain()->set_pseudolocalization_enabled(true);
	}
}

// Creates the editor, and runs the export when one was asked for. An export loads no scene.
static EditorNode *start_editor(Stage &io_stage, StartRequest &io_request) {
	BenchmarkZone zone("Startup", "Editor");
	use_editor_translation_domain(io_stage);

	EditorNode *editor_node = heap_new(EditorNode);
	io_stage.get_root()->add_child(editor_node);

	const ExportRequest &request = io_request.export_request;
	if (!request.preset.is_empty()) {
		editor_node->export_preset(request.preset, io_request.positional_arg, request.debug, request.pack_only, request.install_android_build_template, request.patch, request.patches);
		io_request.game_path = "";
	}
	return editor_node;
}

static void start_project_manager(Stage &io_stage) {
	BenchmarkZone zone("Startup", "Project Manager");
	Engine::get_singleton()->set_editor_hint(true);
	use_editor_translation_domain(io_stage);

	ProjectManager *manager = heap_new(ProjectManager);
	manager->add_child(heap_new(ProgressDialog));
	io_stage.get_root()->add_child(manager);
}

static void open_game_in_editor(EditorNode &io_editor, const StartRequest &in_request, const String &in_local_game_path) {
	const bool is_main_scene = in_request.game_path == ResourceUID::ensure_path(String(GET_PROJECT_SETTING("application/run/main_scene")));
	if (!cli.recovery_mode && (!is_main_scene || !io_editor.has_scenes_in_session())) {
		if (io_editor.open_scene(in_local_game_path) != OK) {
			PRINT_ERROR("Failed to load scene");
		}
	}
	if (!cli.debug_server_uri.is_empty()) {
		EditorDebuggerNode::get_singleton()->start(cli.debug_server_uri);
		EditorDebuggerNode::get_singleton()->set_keep_open(true);
	}
}
#endif // TOOLS_ENABLED

// A path from the command line is relative to the working folder, or to a folder of the data pack.
static bool make_game_path_absolute(String &io_path) {
	if (io_path.begins_with("res://")) {
		return true;
	}
	const bool absolute = (io_path.size() > 1) && (io_path[0] == '/' || io_path[1] == ':');
	if (absolute) {
		return true;
	}
	if (ProjectSettings::get_singleton()->is_using_datapack()) {
		io_path = "res://" + io_path;
		return true;
	}

	const int separator = io_path.rfind_char('/');
	if (separator == -1) {
		Ref<DirAccess> dir = DirAccess::create(DirAccess::ACCESS_FILESYSTEM);
		RETURN_VALUE_IF(dir.is_null(), false);
		io_path = dir->get_current_dir().path_join(io_path);
		return true;
	}
	Ref<DirAccess> dir = DirAccess::open(io_path.substr(0, separator));
	if (dir.is_valid()) {
		io_path = dir->get_current_dir().path_join(io_path.substr(separator + 1));
	}
	return true;
}

static bool localize_game_path(const String &in_game_path, String &out_local_path) {
	out_local_path = in_game_path.replace_char('\\', '/');
	if (!make_game_path_absolute(out_local_path)) {
		return false;
	}
	out_local_path = ProjectSettings::get_singleton()->localize_path(out_local_path);
	return true;
}

// The icon of the project, unless the bundle has its own. Returns whether an icon was set or found.
static bool set_project_icon() {
	DisplaySystem *display = DisplaySystem::get_singleton();
	bool has_icon = false;
#if defined(MACOS_ENABLED) && !defined(TOOLS_ENABLED)
	// The bundle has an icon of its own, which the project's icon must not replace.
	OS *os = OS::get_singleton();
	has_icon = (FileAccess::exists(os->get_bundle_resource_dir().path_join("Assets.car")) && !os->get_bundle_icon_name().is_empty()) || !os->get_bundle_icon_path().is_empty();
#endif
#ifdef MACOS_ENABLED
	const String mac_icon_path = GET_PROJECT_SETTING("application/config/macos_native_icon");
	if (display->has_feature(DisplaySystemEnums::FEATURE_NATIVE_ICON) && !mac_icon_path.is_empty() && !has_icon) {
		display->set_native_icon(mac_icon_path);
		has_icon = true;
	}
#endif
#ifdef WINDOWS_ENABLED
	const String win_icon_path = GET_PROJECT_SETTING("application/config/windows_native_icon");
	if (display->has_feature(DisplaySystemEnums::FEATURE_NATIVE_ICON) && !win_icon_path.is_empty()) {
		display->set_native_icon(win_icon_path);
		has_icon = true;
	}
#endif
	const String icon_path = GET_PROJECT_SETTING("application/config/icon");
	if (display->has_feature(DisplaySystemEnums::FEATURE_ICON) && !icon_path.is_empty() && !has_icon) {
		Ref<Image> icon;
		icon.instantiate();
		if (ImageLoader::load_image(icon_path, icon) == OK) {
			display->set_icon(icon);
			has_icon = true;
		}
	}
	return has_icon;
}

static std::optional<int> load_game(Stage &io_stage, StartRequest &io_request, const String &in_local_game_path) {
	BenchmarkZone zone("Startup", "Load Game");
	// The certificates come from the project settings, or are the built-in ones.
	Crypto::load_default_certificates(GET_PROJECT_SETTING("network/tls/certificate_bundle_override"));
	if (io_request.game_path.is_empty()) {
		return std::nullopt;
	}

	Entity *scene = nullptr;
	Ref<Prefab> scene_data = ResourceLoader::load(in_local_game_path);
	if (scene_data.is_valid()) {
		scene = scene_data->instantiate();
	}
	RETURN_VALUE_IF_NULL_MSG(scene, EXIT_FAILURE, "Failed loading scene: " + in_local_game_path + ".");

	if (shows_launch_splash()) {
		io_stage.get_root()->add_child(heap_new(LaunchSplash(scene, GET_PROJECT_SETTING("application/boot_splash/startup_screens"))));
	} else {
		io_stage.add_current_scene(scene);
	}
	io_request.has_icon = set_project_icon();
	return std::nullopt;
}

#ifdef TOOLS_ENABLED
static void apply_editor_stage_settings(Stage &io_stage) {
	if (bool(GET_EDITOR_SETTING("interface/editor/display/single_window_mode"))) {
		io_stage.get_root()->set_embedding_subwindows(true);
	}
	restore_editor_window_layout = GET_EDITOR_SETTING("interface/editor/appearance/editor_screen").operator int() == EditorSettings::InitialScreen::INITIAL_SCREEN_AUTO;
}
#endif

// What the stage needs before and apart from its scene.
static void configure_stage(Stage &io_stage) {
#ifdef DEBUG_ENABLED
	apply_debug_hints(io_stage);
#endif
	if (cli.single_threaded_scene) {
		io_stage.set_disable_node_threading(true);
	}
	const bool embed_subwindows = GET_PROJECT_SETTING("display/window/subwindows/embed_subwindows");
	const bool runs_project = !cli.project_manager && !cli.editor;
	if (cli.single_window || (runs_project && embed_subwindows) || !DisplaySystem::get_singleton()->has_feature(DisplaySystemEnums::FEATURE_SUBWINDOWS)) {
		io_stage.get_root()->set_embedding_subwindows(true);
	}
	ResourceLoader::add_custom_loaders();
	ResourceSaver::add_custom_savers();
}

#ifdef TOOLS_ENABLED
// The editor and the project manager, which only a tool build has.
static std::optional<int> start_editor_stage(Stage &io_stage, StartRequest &io_request) {
	EditorNode *editor_node = nullptr;
	if (cli.editor) {
		editor_node = start_editor(io_stage, io_request);
	}
	io_stage.set_auto_accept_quit(GET_PROJECT_SETTING("application/config/auto_accept_quit"));
	io_stage.set_quit_on_go_back(GET_PROJECT_SETTING("application/config/quit_on_go_back"));
	if (cli.editor) {
		apply_editor_stage_settings(io_stage);
	}

	String local_game_path;
	if (!io_request.game_path.is_empty() && !cli.project_manager) {
		RETURN_VALUE_IF(!localize_game_path(io_request.game_path, local_game_path), EXIT_FAILURE);
		if (cli.editor) {
			open_game_in_editor(*editor_node, io_request, local_game_path);
		}
	}
	if (cli.project_manager) {
		start_project_manager(io_stage);
	}
	if (cli.project_manager || cli.editor) {
		Crypto::load_default_certificates(EditorSettings::get_singleton()->get_setting("network/tls/editor_tls_certificates").operator String());
	}
	return std::nullopt;
}
#endif

// A game is the project run as it is.
static std::optional<int> start_game_stage(Stage &io_stage, StartRequest &io_request) {
	if (!io_request.game_path.is_empty() || !io_request.script.is_empty()) {
		add_autoloads(&io_stage);
	}
	io_stage.set_auto_accept_quit(GET_PROJECT_SETTING("application/config/auto_accept_quit"));
	io_stage.set_quit_on_go_back(GET_PROJECT_SETTING("application/config/quit_on_go_back"));
	apply_game_window_settings(io_stage);

	String local_game_path;
	if (!io_request.game_path.is_empty()) {
		RETURN_VALUE_IF(!localize_game_path(io_request.game_path, local_game_path), EXIT_FAILURE);
	}
	return load_game(io_stage, io_request, local_game_path);
}

static std::optional<int> start_stage(Stage &io_stage, StartRequest &io_request) {
	configure_stage(io_stage);
#ifdef TOOLS_ENABLED
	const bool is_tool = cli.editor || cli.project_manager;
	const std::optional<int> failure = is_tool ? start_editor_stage(io_stage, io_request) : start_game_stage(io_stage, io_request);
	if (!failure && cli.recovery_mode) {
		Engine::get_singleton()->set_recovery_mode_hint(true);
	}
	return failure;
#else
	return start_game_stage(io_stage, io_request);
#endif
}

static Size2i movie_resolution() {
	Size2i size = Size2i(GET_PROJECT_SETTING("display/window/size/viewport_width"), GET_PROJECT_SETTING("display/window/size/viewport_height"));
	const String stretch_mode = GET_PROJECT_SETTING("display/window/stretch/mode");
	if (stretch_mode == "viewport") {
		return size;
	}
	// The other modes use the window size override. It allows a higher resolution
	// for 2D elements that were designed for a lower one.
	const int width_override = GET_PROJECT_SETTING("display/window/size/window_width_override");
	if (width_override > 0) {
		size.width = width_override;
	}
	const int height_override = GET_PROJECT_SETTING("display/window/size/window_height_override");
	if (height_override > 0) {
		size.height = height_override;
	}
	return size;
}

// Events are processed so that a full screen splash draws on macOS. Elsewhere, and
// before the main loop is ready, this has no effect or breaks Wayland.
static void wait_for_minimum_display_time(uint64_t in_minimum_msec) {
#ifdef MACOS_ENABLED
	if (!in_minimum_msec) {
		DisplaySystem::get_singleton()->process_events();
		return;
	}
	int64_t remaining = 1000 * in_minimum_msec;
	uint64_t previous = OS::get_singleton()->get_ticks_usec();
	while (remaining > 0) {
		DisplaySystem::get_singleton()->process_events();
		OS::get_singleton()->delay_usec(100);

		const uint64_t now = OS::get_singleton()->get_ticks_usec();
		remaining -= (now - previous);
		previous = now;
	}
#else
	if (!in_minimum_msec) {
		return;
	}
	const uint64_t minimum = 1000 * in_minimum_msec;
	const uint64_t elapsed = OS::get_singleton()->get_ticks_usec();
	if (elapsed < minimum) {
		OS::get_singleton()->delay_usec(minimum - elapsed);
	}
#endif
}

// The project decides what runs when the command line does not.
static bool decide_what_to_run(StartRequest &io_request) {
	drop_run_overrides_if_disabled(io_request);
	if (!pick_main_scene(io_request)) {
		return false;
	}
#ifdef TOOLS_ENABLED
	return has_something_to_run(io_request);
#else
	return true;
#endif
}

// What is left once the stage runs: the icon, the movie, the extensions and the minimum splash time.
static void finish_start(const StartRequest &in_request, uint64_t in_minimum_time_msec) {
	if (DisplaySystem::get_singleton()->has_feature(DisplaySystemEnums::FEATURE_ICON) && !in_request.has_icon && OS::get_singleton()->get_bundle_icon_path().is_empty()) {
		Ref<Image> icon = heap_new(Image(app_icon_png));
		DisplaySystem::get_singleton()->set_icon(icon);
	}
	if (movie_writer) {
		movie_writer->begin(movie_resolution(), cli.fixed_fps, Engine::get_singleton()->get_write_movie_path());
	}
	NativeExtensionManager::get_singleton()->startup();
	wait_for_minimum_display_time(in_minimum_time_msec);
}

// Return value should be EXIT_SUCCESS if we start successfully
// and should move on to `OS::run`, and EXIT_FAILURE otherwise for
// an early exit with that error code.
int Main::start() {
	OrblitProfileZone("start");
	OS::get_singleton()->benchmark_begin_measure("Startup", "Main::Start");

	RETURN_VALUE_IF(!_start_success, EXIT_FAILURE);

	// The display and renderer start up while the shell runs. Nothing before this line launches a tool.
	OS::get_singleton()->finish_shell_environment_load();

	main_timer_sync.init(OS::get_singleton()->get_ticks_usec());
	StartRequest request;
	if (!read_start_arguments(request)) {
		return EXIT_FAILURE;
	}

	uint64_t minimum_time_msec = DEFINE_PROJECT_SETTING(PropertyInfo(Variant::INT, "application/boot_splash/minimum_display_time", PROPERTY_HINT_RANGE, "0,100,1,or_greater,suffix:ms"), 0);
	if (Engine::get_singleton()->is_editor_hint()) {
		minimum_time_msec = 0;
	}

#ifdef TOOLS_ENABLED
	if (const std::optional<int> tool_exit = run_tool_request(request)) {
		return *tool_exit;
	}
#endif
	if (!decide_what_to_run(request)) {
		return EXIT_FAILURE;
	}

	MainLoop *main_loop = nullptr;
	if (const std::optional<int> loop_exit = create_main_loop(request, main_loop)) {
		return *loop_exit;
	}
	OS::get_singleton()->set_main_loop(main_loop);

	if (Stage *stage = Object::cast_to<Stage>(main_loop)) {
		if (const std::optional<int> stage_exit = start_stage(*stage, request)) {
			return *stage_exit;
		}
	}

	finish_start(request, minimum_time_msec);

	OS::get_singleton()->benchmark_end_measure("Startup", "Main::Start");
	OS::get_singleton()->benchmark_dump();
	return EXIT_SUCCESS;
}

/* Main iteration
 *
 * One turn of the game loop: physics, scripts, rendering and audio, in that order.
 * The platform's OS::run calls it in a loop and watches the result.
 * The OS can change how a frame is drawn with Main::force_redraw().
 */

uint64_t Main::last_ticks = 0;
uint32_t Main::frames = 0;
uint32_t Main::hide_print_fps_attempts = 3;
uint32_t Main::frame = 0;
bool Main::force_redraw_requested = false;
int Main::iterating = 0;

bool Main::is_iterating() {
	return iterating > 0;
}

// The slowest times in the last second, for the performance monitors.
static uint64_t physics_process_max = 0;
static uint64_t process_max = 0;
static uint64_t navigation_process_max = 0;

static void flush_agile_input() {
	if (Input::get_singleton()->is_agile_input_event_flushing()) {
		Input::get_singleton()->flush_buffered_events();
	}
}

static void sync_physics_systems() {
#ifndef PHYSICS_SPATIAL_DISABLED
	PhysicsSystem3D::get_singleton()->sync();
	PhysicsSystem3D::get_singleton()->flush_queries();
#endif
#ifndef PHYSICS_PLANAR_DISABLED
	PhysicsSystem2D::get_singleton()->sync();
	PhysicsSystem2D::get_singleton()->flush_queries();
#endif
}

static void end_physics_sync() {
#ifndef PHYSICS_SPATIAL_DISABLED
	PhysicsSystem3D::get_singleton()->end_sync();
#endif
#ifndef PHYSICS_PLANAR_DISABLED
	PhysicsSystem2D::get_singleton()->end_sync();
#endif
}

static void step_physics_systems(double in_step) {
#ifndef PHYSICS_SPATIAL_DISABLED
	PhysicsSystem3D::get_singleton()->end_sync();
	PhysicsSystem3D::get_singleton()->step(in_step);
#endif
#ifndef PHYSICS_PLANAR_DISABLED
	PhysicsSystem2D::get_singleton()->end_sync();
	PhysicsSystem2D::get_singleton()->step(in_step);
#endif
}

static void step_navigation_systems([[maybe_unused]] double in_step) {
#if !defined(NAVIGATION_PLANAR_DISABLED) || !defined(NAVIGATION_SPATIAL_DISABLED)
	const uint64_t begin = OS::get_singleton()->get_ticks_usec();
#ifndef NAVIGATION_PLANAR_DISABLED
	NavigationSystem2D::get_singleton()->physics_process(in_step);
#endif
#ifndef NAVIGATION_SPATIAL_DISABLED
	NavigationSystem3D::get_singleton()->physics_process(in_step);
#endif
	navigation_process_max = MAX(OS::get_singleton()->get_ticks_usec() - begin, navigation_process_max);
	message_queue->flush();
#endif
}

static void process_navigation_systems([[maybe_unused]] double in_step) {
#ifndef NAVIGATION_PLANAR_DISABLED
	NavigationSystem2D::get_singleton()->process(in_step);
#endif
#ifndef NAVIGATION_SPATIAL_DISABLED
	NavigationSystem3D::get_singleton()->process(in_step);
#endif
}

// One fixed step of the physics. Returns true when the main loop asks to quit.
// io_largest_ticks keeps the slowest step of the frame.
bool Main::run_physics_step(double in_step, double in_time_scale, uint64_t &io_largest_ticks) {
	OrblitProfileZone("Physics Step");
	OrblitProfileZoneGroupedFirst(_physics_zone, "setup");
	flush_agile_input();

	Engine::get_singleton()->_in_physics = true;
	Engine::get_singleton()->_physics_frames++;
	const uint64_t begin = OS::get_singleton()->get_ticks_usec();
	const double scaled_step = in_step * in_time_scale;

	// The nodes that interpolate between fixed steps are prepared BEFORE the physics systems update
	// them. Otherwise the current and the previous transform may be the same, and nothing is interpolated.
	OrblitProfileZoneGrouped(_physics_zone, "main loop iteration prepare");
	OS::get_singleton()->get_main_loop()->iteration_prepare();

	OrblitProfileZoneGrouped(_physics_zone, "physics systems sync");
	sync_physics_systems();

	OrblitProfileZoneGrouped(_physics_zone, "physics_process");
	if (OS::get_singleton()->get_main_loop()->physics_process(scaled_step)) {
		end_physics_sync();
		Engine::get_singleton()->_in_physics = false;
		return true;
	}

	OrblitProfileZoneGrouped(_physics_zone, "navigation physics_process");
	step_navigation_systems(scaled_step);

	OrblitProfileZoneGrouped(_physics_zone, "physics step");
	step_physics_systems(scaled_step);
	message_queue->flush();

	OrblitProfileZoneGrouped(_physics_zone, "main loop iteration end");
	OS::get_singleton()->get_main_loop()->iteration_end();

	const uint64_t elapsed = OS::get_singleton()->get_ticks_usec() - begin;
	io_largest_ticks = MAX(io_largest_ticks, elapsed);
	physics_process_max = MAX(elapsed, physics_process_max);
	Engine::get_singleton()->_in_physics = false;
	return false;
}

// Draws when a window can show the frame, or when resources are waiting. In low processor mode a frame
// is drawn only if something changed, unless the OS forced a redraw.
void Main::draw_frame(double in_scaled_step) {
	RenderingSystem *rendering = RenderingSystem::get_singleton();
	DisplaySystem *display = DisplaySystem::get_singleton();
#ifdef RD_ENABLED
	const bool has_pending_resources_for_processing = RenderingDevice::get_singleton() && RenderingDevice::get_singleton()->has_pending_resources_for_processing();
#else
	const bool has_pending_resources_for_processing = false;
#endif
	bool wants_present = (display->can_any_window_draw() || display->has_additional_outputs()) && rendering->is_render_loop_enabled();
	if (!wants_present && !has_pending_resources_for_processing) {
		return;
	}

	wants_present |= force_redraw_requested;
	if (!force_redraw_requested && OS::get_singleton()->is_in_low_processor_usage_mode()) {
		if (rendering->has_changed()) {
			rendering->draw(wants_present, in_scaled_step); // Flushes the visual commands.
			Engine::get_singleton()->increment_frames_drawn();
		}
		return;
	}
	rendering->draw(wants_present, in_scaled_step);
	Engine::get_singleton()->increment_frames_drawn();
	force_redraw_requested = false;
}

static void print_frame_rate(uint32_t in_frames) {
	const bool is_tool = cli.editor || cli.project_manager;
	const bool wanted = cli.print_fps || (!is_tool && bool(GET_PROJECT_SETTING("debug/settings/stdout/print_fps")));
	if (wanted) {
		print_line(vformat("%s FPS: %d (%s mspf)", is_tool ? "Editor" : "Project", in_frames, rtos(1000.0 / in_frames).pad_decimals(2)));
	}
}

// Every second of frame time, the frame rate is published and the slowest times start over.
void Main::update_frame_statistics() {
	if (frame <= 1000000) {
		return;
	}
	// Right after the start the frame rate is inaccurate, so the first reports are skipped.
	if (hide_print_fps_attempts == 0) {
		print_frame_rate(frames);
	} else {
		hide_print_fps_attempts--;
	}

	Engine::get_singleton()->_fps = frames;
	performance->set_process_time(USEC_TO_SEC(process_max));
	performance->set_physics_process_time(USEC_TO_SEC(physics_process_max));
	performance->set_navigation_process_time(USEC_TO_SEC(navigation_process_max));
	process_max = 0;
	physics_process_max = 0;
	navigation_process_max = 0;

	frame %= 1000000;
	frames = 0;
}

// The frame limit and the wait for the import can override the main loop's own wish to quit.
static bool apply_exit_limits(bool in_exit, bool &out_quit_after_timeout) {
	bool exit = in_exit;
	out_quit_after_timeout = false;
	if (cli.quit_after > 0 && Engine::get_singleton()->get_process_frames() >= cli.quit_after) {
		out_quit_after_timeout = true;
		exit = true;
	}
#ifdef TOOLS_ENABLED
	if (cli.wait_for_import && EditorFileSystem::get_singleton() && EditorFileSystem::get_singleton()->doing_first_scan()) {
		exit = false;
	}
#endif
	return exit;
}

static void run_language_frames() {
	for (int i = 0; i < ScriptSystem::get_language_count(); i++) {
		ScriptSystem::get_language(i)->frame();
	}
}

// What follows the work of a frame: the movie, the limits that can end the run, and the wait for the next frame.
static bool finish_frame(bool in_exit) {
	if (movie_writer) {
		OrblitProfileZone("movie_writer->add_frame");
		movie_writer->add_frame();
	}

	bool quit_after_timeout = false;
	const bool exit = apply_exit_limits(in_exit, quit_after_timeout);
	if (cli.fixed_fps != -1) {
		return exit;
	}

	const Stage *scene_tree = Stage::get_singleton();
	const bool wake_for_events = scene_tree && scene_tree->is_accessibility_enabled();
	{
		OrblitProfileZone("OS::add_frame_delay");
		OS::get_singleton()->add_frame_delay(DisplaySystem::get_singleton()->window_can_draw(), wake_for_events);
	}

#ifdef TOOLS_ENABLED
	if (exit && quit_after_timeout && EditorNode::get_singleton()) {
		EditorNode::get_singleton()->unload_editor_addons();
	}
#endif
	return exit;
}

// The lengths of this frame, in seconds of game time.
struct FrameStep {
	uint64_t ticks = 0;
	double physics_step = 0;
	double time_scale = 1;
	double process_step = 0;
	// Drawing keeps the step from before the cap on the physics steps.
	double draw_step = 0;
	int physics_steps = 0;
};

// Reads the clock, and works out how many physics steps this frame runs.
FrameStep Main::begin_frame() {
	FrameStep step;
	step.ticks = OS::get_singleton()->get_ticks_usec();
	Engine::get_singleton()->_frame_ticks = step.ticks;
	main_timer_sync.set_cpu_ticks_usec(step.ticks);
	main_timer_sync.set_fixed_fps(cli.fixed_fps);

	const int physics_ticks_per_second = Engine::get_singleton()->get_user_physics_ticks_per_second();
	step.physics_step = 1.0 / physics_ticks_per_second;
	step.time_scale = Engine::get_singleton()->get_effective_time_scale();

	MainFrameTime advance = main_timer_sync.advance(step.physics_step, physics_ticks_per_second);
	step.process_step = advance.process_step;
	step.draw_step = step.process_step * step.time_scale;
	Engine::get_singleton()->_process_step = step.process_step;
	Engine::get_singleton()->_physics_interpolation_fraction = advance.interpolation_fraction;

	frame += step.ticks - last_ticks;
	last_ticks = step.ticks;

	const int max_physics_steps = Engine::get_singleton()->get_user_max_physics_steps_per_frame();
	if (cli.fixed_fps == -1 && advance.physics_steps > max_physics_steps) {
		step.process_step -= (advance.physics_steps - max_physics_steps) * step.physics_step;
		advance.physics_steps = max_physics_steps;
	}
	step.physics_steps = advance.physics_steps;
	return step;
}

// Return false means iterating further, returning true means `OS::run`
// will terminate the program. In case of failure, the OS exit code needs
// to be set explicitly here (defaults to EXIT_SUCCESS).
bool Main::iteration() {
	OrblitProfileZone("Main::iteration");
	OrblitProfileZoneGroupedFirst(_profile_zone, "prepare");
	iterating++;
	const FrameStep step = begin_frame();

#ifndef XR_DISABLED
	// All the active interfaces are processed.
	OrblitProfileZoneGrouped(_profile_zone, "xr_system->_process");
	XRSystem::get_singleton()->_process();
#endif

	OrblitProfileZoneGrouped(_profile_zone, "physics");
	bool exit = false;
	uint64_t physics_process_ticks = 0;
	for (int i = 0; i < step.physics_steps && !exit; ++i) {
		exit = run_physics_step(step.physics_step, step.time_scale, physics_process_ticks);
	}
	flush_agile_input();

	const double scaled_step = step.process_step * step.time_scale;
	const uint64_t process_begin = OS::get_singleton()->get_ticks_usec();
	OrblitProfileZoneGrouped(_profile_zone, "process");
	if (OS::get_singleton()->get_main_loop()->process(scaled_step)) {
		exit = true;
	}
	message_queue->flush();

	OrblitProfileZoneGrouped(_profile_zone, "process navigation");
	process_navigation_systems(scaled_step);

	OrblitProfileZoneGrouped(_profile_zone, "RenderingSystem::sync");
	RenderingSystem::get_singleton()->sync(); // Waits for the drawing that is still going on from earlier frames.

	OrblitProfileZoneGrouped(_profile_zone, "RenderingSystem::draw");
	draw_frame(step.draw_step);

	const uint64_t process_ticks = OS::get_singleton()->get_ticks_usec() - process_begin;
	process_max = MAX(process_ticks, process_max);
	const uint64_t frame_time = OS::get_singleton()->get_ticks_usec() - step.ticks;

	OrblitProfileZoneGrouped(_profile_zone, "NativeExtensionManager::frame");
	NativeExtensionManager::get_singleton()->frame();

	OrblitProfileZoneGrouped(_profile_zone, "ScriptSystem::frame");
	run_language_frames();

	OrblitProfileZoneGrouped(_profile_zone, "AudioSystem::update");
	AudioSystem::get_singleton()->update();

	if (EngineDebugger::is_active()) {
		EngineDebugger::get_singleton()->iteration(frame_time, process_ticks, physics_process_ticks, step.physics_step);
	}

	frames++;
	Engine::get_singleton()->_process_frames++;
	update_frame_statistics();
	iterating--;
	return finish_frame(exit);
}

void Main::force_redraw() {
	force_redraw_requested = true;
}

// Stops what runs project code, and the loading that may still be under way.
static void stop_project_code() {
#ifdef DEBUG_ENABLED
	if (input) {
		input->flush_frame_parsed_events();
	}
#endif
	if (movie_writer) {
		movie_writer->end();
		movie_writer = nullptr;
	}
	NativeExtensionManager::get_singleton()->shutdown();
	cleanup_text_systems();

	ResourceLoader::clear_thread_load_tasks();
	ResourceLoader::remove_custom_loaders();
	ResourceSaver::remove_custom_savers();
	PropertyListHelper::clear_base_helpers();
}

static void stop_scripts_and_rendering_state() {
	ResourceLoader::clear_translation_remaps();
	WorkerThreadPool::get_singleton()->exit_languages_threads();
	ScriptSystem::finish_languages();

	if (rendering_system) {
		// The script system may have queued commands from another thread while it finished.
		RenderingSystem::get_singleton()->sync();
		// The global shader variables go before the scene and the other graphics code.
		rendering_system->global_shader_parameters_clear();
	}
#ifndef XR_DISABLED
	if (xr_system) {
		// Plugins unregister themselves now, so xr_system has to stay reachable a little longer.
		// Only its primary interface is dropped.
		xr_system->set_primary_interface(Ref<XRInterface>());
	}
#endif
}

static void end_scene_layer() {
#ifdef TOOLS_ENABLED
	end_editor_layer();
#endif
	ImageLoader::cleanup();
	end_init_level(NativeExtension::INITIALIZATION_LEVEL_SCENE);
	unregister_platform_apis();
	unregister_backend_types();
	unregister_scene_types();
	destroy_and_clear(theme_db);
}

// The servers that may have been loaded as extensions are finalized before the extensions are.
static void end_systems_layer() {
	stop_navigation_systems();
#ifndef PHYSICS_PLANAR_DISABLED
	PhysicsSystem2DManager::finalize_system();
#endif
#ifndef PHYSICS_SPATIAL_DISABLED
	PhysicsSystem3DManager::finalize_system();
#endif
	end_init_level(NativeExtension::INITIALIZATION_LEVEL_SYSTEMS);
	unregister_system_types();
}

void Main::delete_systems() {
	EngineDebugger::deinitialize();
#ifndef XR_DISABLED
	destroy_and_clear(xr_system);
#endif
	if (audio_system) {
		audio_system->finish();
	}
	destroy_and_clear(audio_system);
	destroy_and_clear(camera_system);

	OS::get_singleton()->finalize();
	finalize_display();

	destroy_and_clear(input);
	destroy_and_clear(packed_data);
	destroy_and_clear(steam);
	destroy_and_clear(performance);
	destroy_and_clear(input_map);
	destroy_and_clear(translation_system);
	destroy_and_clear(tsman);
	destroy_physics_managers();
	destroy_and_clear(globals);
}

static void restart_if_asked() {
	if (!OS::get_singleton()->is_restart_on_exit_set()) {
		return;
	}
	List<String> args = OS::get_singleton()->get_restart_on_exit_arguments();
	OS::get_singleton()->create_instance(args);
	OS::get_singleton()->set_restart_on_exit(false, List<String>()); // Clears the list, which uses memory.
}

static void delete_core_services() {
	// The queue outlives the other services, so that what they leave behind can still be flushed.
	message_queue->flush();
	destroy_and_clear(message_queue);

	unregister_core_driver_types();
	unregister_core_extensions();
	uninitialize_modules(MODULE_INITIALIZATION_LEVEL_CORE);
	destroy_and_clear(engine);
	unregister_core_types();
}

/* Engine deinitialization
 *
 * Frees what the setup steps allocated, so that the engine closes cleanly
 * without leaks or crashes. The order matters, because the steps depend on each other.
 */
void Main::cleanup(bool in_force) {
	Thread::make_main_thread();

	OrblitProfileZone("cleanup");
	OS::get_singleton()->benchmark_begin_measure("Shutdown", "Main::Cleanup");
	if (!in_force) {
		RETURN_IF(!_start_success);
	}

	// Printing in the usual way can become problematic during and after cleanup.
	CoreGlobals::print_ready = false;
	stop_project_code();

	// The lock file is removed when the engine exits well. Some automated runs, such as
	// --export or --import, can finish before the check that usually removes it.
	if (OS::get_singleton()->get_exit_code() == EXIT_SUCCESS) {
		OS::get_singleton()->remove_lock_file();
	}

	// Flush before the scene goes, but delete the MessageQueue as late as possible.
	message_queue->flush();
	OS::get_singleton()->delete_main_loop();

	OS::get_singleton()->_cmdline.clear();
	OS::get_singleton()->_user_args.clear();
	OS::get_singleton()->_execpath = "";
	OS::get_singleton()->_local_clipboard = "";

	stop_scripts_and_rendering_state();
	end_scene_layer();
	end_systems_layer();
	delete_systems();
	restart_if_asked();
	delete_core_services();

	OS::get_singleton()->benchmark_end_measure("Shutdown", "Main::Cleanup");
	OS::get_singleton()->benchmark_dump();
	OS::get_singleton()->finalize_core();
	Thread::release_main_thread();
}
