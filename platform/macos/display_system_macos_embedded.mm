/**************************************************************************/
/*  display_system_macos_embedded.mm                                      */

#import "display_system_macos_embedded.h"

#import "embedded_debugger.h"

#import "core/config/project_settings.h"
#import "core/debugger/engine_debugger.h"
#import "core/input/input.h"
#import "core/input/input_event.h"
#import "core/io/marshalls.h"
#import "core/os/main_loop.h"
#import "core/os/os.h"
#import "systems/display/native_menu.h"

#if defined(GLES3_ENABLED)
#import "embedded_gl_manager.h"

#import "backends/opengl/rasterizer_opengl.h"

#import <platform_gl.h>
#endif

#if defined(RD_ENABLED)
#import "systems/rendering/renderer_rendering_device/renderer_compositor_rendering_device.h"
#import "systems/rendering/rendering_device.h"

#if defined(VULKAN_ENABLED)
#import "rendering_context_driver_vulkan_macos.h"
#endif // VULKAN_ENABLED
#if defined(METAL_ENABLED)
#import "backends/metal/rendering_context_driver_metal.h"
#endif
#endif // RD_ENABLED

// Keep Quartz after rendering includes, as it includes system GL.h
// which clashes with GLAD.
#import "macos_quartz_core_spi.h"

DisplaySystemMacOSEmbedded::DisplaySystemMacOSEmbedded(const String &in_rendering_driver, DisplaySystemEnums::WindowMode in_mode, DisplaySystemEnums::VSyncMode in_vsync_mode, uint32_t in_flags_arg, const Vector2i *in_position, const Vector2i &in_resolution, int in_screen, DisplaySystemEnums::Context in_context_arg, Error &out_error_arg) {
	EmbeddedDebugger::initialize(this);

	out_error_arg = OK; // default to OK

	native_menu = heap_new(NativeMenu);

	Input::get_singleton()->set_event_dispatch_function(_dispatch_input_events);

	rendering_driver = in_rendering_driver;

#if defined(RD_ENABLED)
#if defined(VULKAN_ENABLED)
#if defined(__x86_64__)
	bool fallback_to_vulkan = GET_PROJECT_SETTING("rendering/rendering_device/fallback_to_vulkan");
	if (!fallback_to_vulkan) {
		PRINT_WARNING("Metal is not supported on Intel Macs, switching to Vulkan.");
	}
	// Metal rendering driver not available on Intel.
	if (rendering_driver == "metal") {
		rendering_driver = "vulkan";
		OS::get_singleton()->set_current_rendering_driver_name(rendering_driver, OS::RENDERING_SOURCE_FALLBACK);
	}
#endif
	if (rendering_driver == "vulkan") {
		rendering_context = heap_new(RenderingContextDriverVulkanMacOS);
	}
#endif
#if defined(METAL_ENABLED)
	if (rendering_driver == "metal") {
		rendering_context = heap_new(RenderingContextDriverMetal);
	}
#endif

	if (rendering_context) {
		if (rendering_context->initialize() != OK) {
			heap_delete(rendering_context);
			rendering_context = nullptr;
#if defined(GLES3_ENABLED)
			bool fallback_to_opengl3 = GET_PROJECT_SETTING("rendering/rendering_device/fallback_to_opengl3");
			if (fallback_to_opengl3 && rendering_driver != "opengl3") {
				PRINT_WARNING("Your device does not seem to support MoltenVK or Metal, switching to OpenGL 3.");
				rendering_driver = "opengl3";
				OS::get_singleton()->set_current_rendering_method("gl_compatibility", OS::RENDERING_SOURCE_FALLBACK);
				OS::get_singleton()->set_current_rendering_driver_name(rendering_driver, OS::RENDERING_SOURCE_FALLBACK);
			} else
#endif
			{
				out_error_arg = ERR_CANT_CREATE;
				RETURN_AFTER_ERROR_MSG("Could not initialize " + rendering_driver);
			}
		}
	}
#endif

#if defined(GLES3_ENABLED)
	if (rendering_driver == "opengl3_angle") {
		PRINT_WARNING("ANGLE not supported for embedded display, switching to native OpenGL.");
		rendering_driver = "opengl3";
		OS::get_singleton()->set_current_rendering_driver_name(rendering_driver, OS::RENDERING_SOURCE_FALLBACK);
	}

	if (rendering_driver == "opengl3") {
		gl_manager = heap_new(GLManagerEmbedded);
		if (gl_manager->initialize() != OK) {
			heap_delete(gl_manager);
			gl_manager = nullptr;
			out_error_arg = ERR_UNAVAILABLE;
			RETURN_AFTER_ERROR_MSG("Could not initialize native OpenGL.");
		}
		layer = [CALayer new];
		// OpenGL content is flipped, so it must be transformed.
		layer.anchorPoint = CGPointMake(0, 0);
		layer.transform = CATransform3DMakeScale(1.0, -1.0, 1.0);

		Size2i render_size = _source_to_render_size(in_resolution);
		Error err = gl_manager->window_create(window_id_counter, layer, render_size.width, render_size.height);
		if (err != OK) {
			RETURN_AFTER_ERROR_MSG("Could not create OpenGL context.");
		}
		gl_manager->set_vsync_enabled(in_vsync_mode != DisplaySystemEnums::VSYNC_DISABLED);
	}
#endif

#if defined(RD_ENABLED)
	if (rendering_context) {
		layer = [CAMetalLayer new];
		layer.anchorPoint = CGPointMake(0, 1);

		union {
#ifdef VULKAN_ENABLED
			RenderingContextDriverVulkanMacOS::WindowPlatformData vulkan;
#endif
#ifdef METAL_ENABLED
			RenderingContextDriverMetal::WindowPlatformData metal;
#endif
		} wpd;
#ifdef VULKAN_ENABLED
		if (rendering_driver == "vulkan") {
			wpd.vulkan.layer_ptr = (CAMetalLayer *const *)&layer;
		}
#endif
#ifdef METAL_ENABLED
		if (rendering_driver == "metal") {
			wpd.metal.layer = (__bridge CA::MetalLayer *)layer;
		}
#endif
		Error err = rendering_context->window_create(window_id_counter, &wpd);
		RETURN_IF_MSG(err != OK, vformat("Can't create a %s context", rendering_driver));

		Size2i render_size = _source_to_render_size(in_resolution);
		rendering_context->window_set_size(window_id_counter, render_size.width, render_size.height);
		rendering_context->window_set_vsync_mode(window_id_counter, in_vsync_mode);
	}
#endif

#if defined(GLES3_ENABLED)
	if (rendering_driver == "opengl3") {
		RasterizerGLES3::make_current(true);
	}
	if (rendering_driver == "opengl3_angle") {
		RasterizerGLES3::make_current(false);
	}
#endif
#if defined(RD_ENABLED)
	if (rendering_context) {
		rendering_device = heap_new(RenderingDevice);
		rendering_device->initialize(rendering_context, DisplaySystemEnums::MAIN_WINDOW_ID);
		rendering_device->screen_create(DisplaySystemEnums::MAIN_WINDOW_ID);

		RendererCompositorRD::make_current();
	}
#endif

	CGFloat display_scale = state.screen_max_scale;
	CGFloat render_scale = screen_get_max_scale();
	layer.contentsScale = render_scale;
	layer.magnificationFilter = kCAFilterNearest;
	layer.minificationFilter = kCAFilterNearest;
	transparent = ((in_flags_arg & DisplaySystemEnums::WINDOW_FLAG_TRANSPARENT_BIT) == DisplaySystemEnums::WINDOW_FLAG_TRANSPARENT_BIT);
	layer.opaque = !(OS::get_singleton()->is_layered_allowed() && transparent);
	layer.actions = @{ @"contents" : [NSNull null] }; // Disable implicit animations for contents.
	// AppKit frames, bounds and positions are always in points.
	CGRect bounds = CGRectMake(0, 0, in_resolution.width, in_resolution.height);
	bounds = CGRectApplyAffineTransform(bounds, CGAffineTransformInvert(CGAffineTransformMakeScale(display_scale, display_scale)));
	layer.bounds = bounds;

	CGSConnectionID connection_id = CGSMainConnectionID();
	ca_context = [CAContext contextWithCGSConnection:connection_id options:@{ kCAContextCIFilterBehavior : @"ignore" }];
	ca_context.layer = layer;

	{
		Array arr = { ca_context.contextId };
		EngineDebugger::get_singleton()->send_message("game_view:set_context_id", arr);
	}
}

DisplaySystemMacOSEmbedded::~DisplaySystemMacOSEmbedded() {
	if (native_menu) {
		heap_delete(native_menu);
		native_menu = nullptr;
	}

	EmbeddedDebugger::deinitialize();

#if defined(GLES3_ENABLED)
	if (gl_manager) {
		heap_delete(gl_manager);
		gl_manager = nullptr;
	}
#endif

#if defined(RD_ENABLED)
	if (rendering_device) {
		heap_delete(rendering_device);
		rendering_device = nullptr;
	}

	if (rendering_context) {
		heap_delete(rendering_context);
		rendering_context = nullptr;
	}
#endif
}

DisplaySystem *DisplaySystemMacOSEmbedded::create_func(const String &in_rendering_driver, DisplaySystemEnums::WindowMode in_mode, DisplaySystemEnums::VSyncMode in_vsync_mode, uint32_t in_flags_arg, const Vector2i *in_position, const Vector2i &in_resolution, int in_screen, DisplaySystemEnums::Context in_context_arg, int64_t /* in_parent_window */, Error &out_error_arg) {
	return heap_new(DisplaySystemMacOSEmbedded(in_rendering_driver, in_mode, in_vsync_mode, in_flags_arg, in_position, in_resolution, in_screen, in_context_arg, out_error_arg));
}

Vector<String> DisplaySystemMacOSEmbedded::get_rendering_drivers_func() {
	Vector<String> drivers;

#if defined(VULKAN_ENABLED)
	drivers.push_back("vulkan");
#endif
#if defined(METAL_ENABLED)
	drivers.push_back("metal");
#endif
#if defined(GLES3_ENABLED)
	drivers.push_back("opengl3");
#endif

	return drivers;
}

void DisplaySystemMacOSEmbedded::register_embedded_driver() {
	register_create_function("embedded", create_func, get_rendering_drivers_func);
}

// MARK: - Mouse

void DisplaySystemMacOSEmbedded::_mouse_apply_mode(DisplaySystemEnums::MouseMode in_prev_mode, DisplaySystemEnums::MouseMode in_new_mode) {
	EngineDebugger::get_singleton()->send_message("game_view:mouse_set_mode", { in_new_mode });
}

void DisplaySystemMacOSEmbedded::warp_mouse(const Point2i &in_position) {
	_THREAD_SAFE_METHOD_
	Input::get_singleton()->set_mouse_position(in_position);
	// Convert from game pixels to points for the editor.
	float inv_scale = 1.0f / screen_get_max_scale();
	EngineDebugger::get_singleton()->send_message("game_view:warp_mouse", { Point2i(Vector2(in_position) * inv_scale) });
}

Point2i DisplaySystemMacOSEmbedded::mouse_get_position() const {
	_THREAD_SAFE_METHOD_

	const NSPoint mouse_pos = [NSEvent mouseLocation];
	const float scale = screen_get_max_scale();

	for (NSScreen *screen in [NSScreen screens]) {
		NSRect frame = [screen frame];
		if (NSMouseInRect(mouse_pos, frame, NO)) {
			Vector2i pos = Vector2i((int)mouse_pos.x, (int)mouse_pos.y);
			pos *= scale;
			// TODO(sgc): fix this
			// pos -= _get_screens_origin();
			pos.y *= -1;
			return pos;
		}
	}
	return Vector2i();
}

BitField<MouseButtonMask> DisplaySystemMacOSEmbedded::mouse_get_button_state() const {
	BitField<MouseButtonMask> last_button_state = MouseButtonMask::NONE;

	NSUInteger buttons = [NSEvent pressedMouseButtons];
	if (buttons & (1 << 0)) {
		last_button_state.set_flag(MouseButtonMask::LEFT);
	}
	if (buttons & (1 << 1)) {
		last_button_state.set_flag(MouseButtonMask::RIGHT);
	}
	if (buttons & (1 << 2)) {
		last_button_state.set_flag(MouseButtonMask::MIDDLE);
	}
	if (buttons & (1 << 3)) {
		last_button_state.set_flag(MouseButtonMask::MB_XBUTTON1);
	}
	if (buttons & (1 << 4)) {
		last_button_state.set_flag(MouseButtonMask::MB_XBUTTON2);
	}
	return last_button_state;
}

// MARK: Events

void DisplaySystemMacOSEmbedded::window_set_rect_changed_callback(const Callable &in_callable, DisplaySystemEnums::WindowID in_window_arg) {
	window_resize_callbacks[in_window_arg] = in_callable;
}

void DisplaySystemMacOSEmbedded::window_set_window_event_callback(const Callable &in_callable, DisplaySystemEnums::WindowID in_window_arg) {
	window_event_callbacks[in_window_arg] = in_callable;
}
void DisplaySystemMacOSEmbedded::window_set_input_event_callback(const Callable &in_callable, DisplaySystemEnums::WindowID in_window_arg) {
	input_event_callbacks[in_window_arg] = in_callable;
}

void DisplaySystemMacOSEmbedded::window_set_input_text_callback(const Callable &in_callable, DisplaySystemEnums::WindowID in_window_arg) {
	input_text_callbacks[in_window_arg] = in_callable;
}

void DisplaySystemMacOSEmbedded::window_set_drop_files_callback(const Callable &in_callable, DisplaySystemEnums::WindowID in_window_arg) {
	// Not supported
}

void DisplaySystemMacOSEmbedded::process_events() {
	Input *input = Input::get_singleton();
	input->flush_buffered_events();
}

void DisplaySystemMacOSEmbedded::_dispatch_input_events(const Ref<InputEvent> &in_event) {
	Ref<InputEventFromWindow> event_from_window = in_event;
	DisplaySystemEnums::WindowID window_id = DisplaySystemEnums::INVALID_WINDOW_ID;
	if (event_from_window.is_valid()) {
		window_id = event_from_window->get_window_id();
	}
	DisplaySystemMacOSEmbedded *ds = (DisplaySystemMacOSEmbedded *)DisplaySystem::get_singleton();
	ds->send_input_event(in_event, window_id);
}

void DisplaySystemMacOSEmbedded::send_input_event(const Ref<InputEvent> &in_event, DisplaySystemEnums::WindowID in_id_arg) const {
	if (in_id_arg != DisplaySystemEnums::INVALID_WINDOW_ID) {
		const Callable *cb = input_event_callbacks.getptr(in_id_arg);
		if (cb) {
			_window_callback(*cb, in_event);
		}
	} else {
		for (const KeyValue<DisplaySystemEnums::WindowID, Callable> &E : input_event_callbacks) {
			_window_callback(E.value, in_event);
		}
	}
}

void DisplaySystemMacOSEmbedded::send_input_text(const String &in_text, DisplaySystemEnums::WindowID in_id_arg) const {
	const Callable *cb = input_text_callbacks.getptr(in_id_arg);
	if (cb) {
		_window_callback(*cb, in_text);
	}
}

void DisplaySystemMacOSEmbedded::send_window_event_by_id(DisplaySystemEnums::WindowEvent in_event, DisplaySystemEnums::WindowID in_id_arg) const {
	const Callable *cb = window_event_callbacks.getptr(in_id_arg);
	if (cb) {
		_window_callback(*cb, int(in_event));
	}
}

void DisplaySystemMacOSEmbedded::_window_callback(const Callable &in_callable, const Variant &in_arg) const {
	if (in_callable.is_valid()) {
		in_callable.call(in_arg);
	}
}

// MARK: -

bool DisplaySystemMacOSEmbedded::has_feature(DisplaySystemEnums::Feature in_feature) const {
	switch (in_feature) {
		case DisplaySystemEnums::FEATURE_CURSOR_SHAPE:
		case DisplaySystemEnums::FEATURE_IME:
		case DisplaySystemEnums::FEATURE_CUSTOM_CURSOR_SHAPE:
			// case DisplaySystemEnums::FEATURE_HIDPI:
			// case DisplaySystemEnums::FEATURE_ICON:
		case DisplaySystemEnums::FEATURE_MOUSE:
		case DisplaySystemEnums::FEATURE_HDR_OUTPUT:
		case DisplaySystemEnums::FEATURE_MOUSE_WARP:
			// case DisplaySystemEnums::FEATURE_NATIVE_DIALOG:
			// case DisplaySystemEnums::FEATURE_NATIVE_ICON:
			// case DisplaySystemEnums::FEATURE_WINDOW_TRANSPARENCY:
		case DisplaySystemEnums::FEATURE_CLIPBOARD:
			// case DisplaySystemEnums::FEATURE_KEEP_SCREEN_ON:
			// case DisplaySystemEnums::FEATURE_ORIENTATION:
			// case DisplaySystemEnums::FEATURE_VIRTUAL_KEYBOARD:
		case DisplaySystemEnums::FEATURE_TEXT_TO_SPEECH:
			// case DisplaySystemEnums::FEATURE_TOUCHSCREEN:
		case DisplaySystemEnums::FEATURE_EMBEDDED:
			return true;
		default:
			return false;
	}
}

String DisplaySystemMacOSEmbedded::get_name() const {
	return "embedded";
}

int DisplaySystemMacOSEmbedded::get_screen_count() const {
	return 1;
}

Point2i DisplaySystemMacOSEmbedded::screen_get_position(int in_screen) const {
	_THREAD_SAFE_METHOD_

	in_screen = _get_screen_index(in_screen);
	int screen_count = get_screen_count();
	RETURN_VALUE_IF_BAD_INDEX(in_screen, screen_count, Point2i());

	return Point2i(0, 0);
}

Size2i DisplaySystemMacOSEmbedded::screen_get_size(int in_screen) const {
	_THREAD_SAFE_METHOD_

	in_screen = _get_screen_index(in_screen);
	int screen_count = get_screen_count();
	RETURN_VALUE_IF_BAD_INDEX(in_screen, screen_count, Size2i());

	return window_get_size(DisplaySystemEnums::MAIN_WINDOW_ID);
}

Rect2i DisplaySystemMacOSEmbedded::screen_get_usable_rect(int in_screen) const {
	_THREAD_SAFE_METHOD_

	in_screen = _get_screen_index(in_screen);
	int screen_count = get_screen_count();
	RETURN_VALUE_IF_BAD_INDEX(in_screen, screen_count, Rect2i());

	return Rect2i(screen_get_position(in_screen), screen_get_size(in_screen));
}

int DisplaySystemMacOSEmbedded::screen_get_dpi(int in_screen) const {
	_THREAD_SAFE_METHOD_

	in_screen = _get_screen_index(in_screen);
	int screen_count = get_screen_count();
	RETURN_VALUE_IF_BAD_INDEX(in_screen, screen_count, 72);

	return 96;
}

float DisplaySystemMacOSEmbedded::screen_get_scale(int in_screen) const {
	_THREAD_SAFE_METHOD_

	if (!OS::get_singleton()->is_hidpi_allowed()) {
		return 1.0f;
	}

	switch (in_screen) {
		case DisplaySystemEnums::SCREEN_WITH_MOUSE_FOCUS:
		case DisplaySystemEnums::SCREEN_WITH_KEYBOARD_FOCUS:
		case DisplaySystemEnums::SCREEN_PRIMARY:
		case DisplaySystemEnums::SCREEN_OF_MAIN_WINDOW:
		case 0:
			return state.screen_window_scale;
		default:
			return 1.0f;
	}
}

Vector<DisplaySystemEnums::WindowID> DisplaySystemMacOSEmbedded::get_window_list() const {
	Vector<DisplaySystemEnums::WindowID> list;
	list.push_back(DisplaySystemEnums::MAIN_WINDOW_ID);
	return list;
}

DisplaySystemEnums::WindowID DisplaySystemMacOSEmbedded::get_window_at_screen_position(const Point2i &in_position) const {
	return DisplaySystemEnums::MAIN_WINDOW_ID;
}

void DisplaySystemMacOSEmbedded::window_attach_instance_id(ObjectID in_instance, DisplaySystemEnums::WindowID in_window_arg) {
	window_attached_instance_id[in_window_arg] = in_instance;
}

ObjectID DisplaySystemMacOSEmbedded::window_get_attached_instance_id(DisplaySystemEnums::WindowID in_window_arg) const {
	return window_attached_instance_id[in_window_arg];
}

void DisplaySystemMacOSEmbedded::window_set_title(const String &in_title, DisplaySystemEnums::WindowID in_window_arg) {
	// Not supported
}

int DisplaySystemMacOSEmbedded::window_get_current_screen(DisplaySystemEnums::WindowID in_window_arg) const {
	_THREAD_SAFE_METHOD_
	RETURN_VALUE_IF(in_window_arg != DisplaySystemEnums::MAIN_WINDOW_ID, DisplaySystemEnums::INVALID_SCREEN);

	return 0;
}

void DisplaySystemMacOSEmbedded::window_set_current_screen(int in_screen, DisplaySystemEnums::WindowID in_window_arg) {
	// Not supported
}

Point2i DisplaySystemMacOSEmbedded::window_get_position(DisplaySystemEnums::WindowID in_window_arg) const {
	return Point2i();
}

Point2i DisplaySystemMacOSEmbedded::window_get_position_with_decorations(DisplaySystemEnums::WindowID in_window_arg) const {
	return Point2i();
}

void DisplaySystemMacOSEmbedded::window_set_position(const Point2i &in_position, DisplaySystemEnums::WindowID in_window_arg) {
	// Probably not supported for single window iOS app
}

void DisplaySystemMacOSEmbedded::window_set_transient(DisplaySystemEnums::WindowID in_window_arg, DisplaySystemEnums::WindowID in_parent) {
	// Not supported
}

void DisplaySystemMacOSEmbedded::window_set_max_size(const Size2i in_size_arg, DisplaySystemEnums::WindowID in_window_arg) {
	// Not supported
}

Size2i DisplaySystemMacOSEmbedded::window_get_max_size(DisplaySystemEnums::WindowID in_window_arg) const {
	return Size2i();
}

void DisplaySystemMacOSEmbedded::window_set_min_size(const Size2i in_size_arg, DisplaySystemEnums::WindowID in_window_arg) {
	// Not supported
}

Size2i DisplaySystemMacOSEmbedded::window_get_min_size(DisplaySystemEnums::WindowID in_window_arg) const {
	return Size2i();
}

void DisplaySystemMacOSEmbedded::window_set_size(const Size2i in_size_arg, DisplaySystemEnums::WindowID in_window_arg) {
	print_line("Embedded window can't be resized.");
}

void DisplaySystemMacOSEmbedded::_window_set_size(const Size2i in_size_arg, DisplaySystemEnums::WindowID in_window_arg) {
	[CATransaction begin];
	[CATransaction setDisableActions:YES];

	CGFloat display_scale = state.screen_max_scale;
	CGFloat render_scale = screen_get_max_scale();
	CGRect bounds = CGRectMake(0, 0, in_size_arg.width, in_size_arg.height);
	bounds = CGRectApplyAffineTransform(bounds, CGAffineTransformInvert(CGAffineTransformMakeScale(display_scale, display_scale)));
	layer.bounds = bounds;
	layer.contentsScale = render_scale;

	Size2i render_size = _source_to_render_size(in_size_arg);
#if defined(RD_ENABLED)
	if (rendering_context) {
		rendering_context->window_set_size(in_window_arg, render_size.width, render_size.height);
	}
#endif
#if defined(GLES3_ENABLED)
	if (gl_manager) {
		gl_manager->window_resize(in_window_arg, render_size.width, render_size.height);
	}
#endif
	[CATransaction commit];

	Callable *cb = window_resize_callbacks.getptr(in_window_arg);
	if (cb) {
		Variant resize_rect = Rect2i(Point2i(), render_size);
		_window_callback(window_resize_callbacks[in_window_arg], resize_rect);
	}
}

Size2i DisplaySystemMacOSEmbedded::window_get_size(DisplaySystemEnums::WindowID in_window_arg) const {
#if defined(RD_ENABLED)
	if (rendering_context) {
		RenderingContextDriver::SurfaceID surface = rendering_context->surface_get_from_window(in_window_arg);
		RETURN_VALUE_IF_MSG(surface == 0, Size2i(), "Invalid window ID");
		uint32_t width = rendering_context->surface_get_width(surface);
		uint32_t height = rendering_context->surface_get_height(surface);
		return Size2i(width, height);
	}
#endif
#ifdef GLES3_ENABLED
	if (gl_manager) {
		return gl_manager->window_get_size(in_window_arg);
	}
#endif
	return Size2i();
}

Size2i DisplaySystemMacOSEmbedded::window_get_size_with_decorations(DisplaySystemEnums::WindowID in_window_arg) const {
	return window_get_size(in_window_arg);
}

void DisplaySystemMacOSEmbedded::window_set_mode(DisplaySystemEnums::WindowMode in_mode, DisplaySystemEnums::WindowID in_window_arg) {
	// Not supported
}

DisplaySystemEnums::WindowMode DisplaySystemMacOSEmbedded::window_get_mode(DisplaySystemEnums::WindowID in_window_arg) const {
	return DisplaySystemEnums::WindowMode::WINDOW_MODE_WINDOWED;
}

bool DisplaySystemMacOSEmbedded::window_is_maximize_allowed(DisplaySystemEnums::WindowID in_window_arg) const {
	return false;
}

void DisplaySystemMacOSEmbedded::window_set_flag(DisplaySystemEnums::WindowFlags p_flag, bool in_enabled, DisplaySystemEnums::WindowID in_window_arg) {
	if (p_flag == DisplaySystemEnums::WINDOW_FLAG_TRANSPARENT && in_window_arg == DisplaySystemEnums::MAIN_WINDOW_ID) {
		transparent = in_enabled;
		layer.opaque = !(OS::get_singleton()->is_layered_allowed() && transparent);
	}
}

bool DisplaySystemMacOSEmbedded::window_get_flag(DisplaySystemEnums::WindowFlags p_flag, DisplaySystemEnums::WindowID in_window_arg) const {
	if (p_flag == DisplaySystemEnums::WINDOW_FLAG_TRANSPARENT && in_window_arg == DisplaySystemEnums::MAIN_WINDOW_ID) {
		return transparent;
	}
	return false;
}

void DisplaySystemMacOSEmbedded::window_request_attention(DisplaySystemEnums::WindowID in_window_arg) {
	// Not supported
}

void DisplaySystemMacOSEmbedded::window_set_taskbar_progress_value(float in_value, DisplaySystemEnums::WindowID in_window_arg) {
	// Not supported.
}

void DisplaySystemMacOSEmbedded::window_set_taskbar_progress_state(DisplaySystemEnums::ProgressState in_state_arg, DisplaySystemEnums::WindowID in_window_arg) {
	// Not supported.
}

void DisplaySystemMacOSEmbedded::window_move_to_foreground(DisplaySystemEnums::WindowID in_window_arg) {
	// Not supported
}

bool DisplaySystemMacOSEmbedded::window_is_focused(DisplaySystemEnums::WindowID in_window_arg) const {
	return true;
}

float DisplaySystemMacOSEmbedded::screen_get_max_scale() const {
	if (!OS::get_singleton()->is_hidpi_allowed()) {
		return 1.0f;
	}
	return state.screen_max_scale;
}

Size2i DisplaySystemMacOSEmbedded::_source_to_render_size(const Size2i &in_source_size) const {
	CGFloat display_scale = state.screen_max_scale;
	CGFloat render_scale = screen_get_max_scale();
	return Size2i((int)(in_source_size.width / display_scale * render_scale),
			(int)(in_source_size.height / display_scale * render_scale));
}

bool DisplaySystemMacOSEmbedded::window_can_draw(DisplaySystemEnums::WindowID in_window_arg) const {
	return true;
}

bool DisplaySystemMacOSEmbedded::can_any_window_draw() const {
	return true;
}

void DisplaySystemMacOSEmbedded::window_set_ime_active(const bool in_active, DisplaySystemEnums::WindowID in_window_arg) {
	EngineDebugger::get_singleton()->send_message("game_view:window_set_ime_active", { in_active });
}

void DisplaySystemMacOSEmbedded::window_set_ime_position(const Point2i &in_pos_arg, DisplaySystemEnums::WindowID in_window_arg) {
	if (in_pos_arg == ime_last_position) {
		return;
	}
	EngineDebugger::get_singleton()->send_message("game_view:window_set_ime_position", { in_pos_arg });
	ime_last_position = in_pos_arg;
}

DisplaySystemMacOSBase::HDROutput &DisplaySystemMacOSEmbedded::_get_hdr_output(DisplaySystemEnums::WindowID in_window_arg) {
	return hdr_output;
}

const DisplaySystemMacOSBase::HDROutput &DisplaySystemMacOSEmbedded::_get_hdr_output(DisplaySystemEnums::WindowID in_window_arg) const {
	return hdr_output;
}

void DisplaySystemMacOSEmbedded::window_get_edr_values(DisplaySystemEnums::WindowID in_window_arg, CGFloat *out_max_potential_edr_value, CGFloat *out_max_edr_value) const {
	_THREAD_SAFE_METHOD_

#define SET_VAL(v, val) \
	if (v) { \
		*v = val; \
	}

	SET_VAL(out_max_potential_edr_value, state.screen_max_edr);
	SET_VAL(out_max_edr_value, state.screen_max_potential_edr);

#undef SET_VAL
}

void DisplaySystemMacOSEmbedded::update_screen_parameters() {
	if (hdr_output.requested) {
		_update_hdr_output(DisplaySystemEnums::MAIN_WINDOW_ID, hdr_output);
	}
}

void DisplaySystemMacOSEmbedded::set_state(const DisplaySystemMacOSEmbeddedState &in_state_arg) {
	if (state == in_state_arg) {
		return;
	}

	uint32_t old_display_id = state.display_id;
	float old_scale = state.screen_max_scale;

	state = in_state_arg;

	if (state.display_id != old_display_id) {
#if defined(GLES3_ENABLED)
		if (gl_manager) {
			gl_manager->set_display_id(state.display_id);
		}
#endif
	}
	if (state.screen_max_scale != old_scale) {
		// Recover source pixel size from current bounds using the old display scale.
		CGSize bounds_size = layer.bounds.size;
		Size2i source_size((int)(bounds_size.width * old_scale), (int)(bounds_size.height * old_scale));
		_window_set_size(source_size, DisplaySystemEnums::MAIN_WINDOW_ID);
	}
	if (hdr_output.requested) {
		_update_hdr_output(DisplaySystemEnums::MAIN_WINDOW_ID, hdr_output);
	}
}

void DisplaySystemMacOSEmbedded::window_set_vsync_mode(DisplaySystemEnums::VSyncMode in_vsync_mode, DisplaySystemEnums::WindowID in_window_arg) {
#if defined(GLES3_ENABLED)
	if (gl_manager) {
		gl_manager->set_vsync_enabled(in_vsync_mode != DisplaySystemEnums::VSYNC_DISABLED);
	}
#endif

#if defined(RD_ENABLED)
	if (rendering_context) {
		rendering_context->window_set_vsync_mode(in_window_arg, in_vsync_mode);
	}
#endif
}

DisplaySystemEnums::VSyncMode DisplaySystemMacOSEmbedded::window_get_vsync_mode(DisplaySystemEnums::WindowID in_window_arg) const {
	_THREAD_SAFE_METHOD_
#if defined(GLES3_ENABLED)
	if (gl_manager) {
		return (gl_manager->is_vsync_enabled() ? DisplaySystemEnums::VSyncMode::VSYNC_ENABLED : DisplaySystemEnums::VSyncMode::VSYNC_DISABLED);
	}
#endif
#if defined(RD_ENABLED)
	if (rendering_context) {
		return rendering_context->window_get_vsync_mode(in_window_arg);
	}
#endif
	return DisplaySystemEnums::VSYNC_ENABLED;
}

void DisplaySystemMacOSEmbedded::cursor_set_shape(DisplaySystemEnums::CursorShape in_shape) {
	cursor_shape = in_shape;
	EngineDebugger::get_singleton()->send_message("game_view:cursor_set_shape", { in_shape });
}

void DisplaySystemMacOSEmbedded::cursor_set_custom_image(const Ref<Resource> &in_cursor, DisplaySystemEnums::CursorShape in_shape, const Vector2 &in_hotspot) {
	PackedByteArray data;
	if (in_cursor.is_valid()) {
		Ref<Image> image = _get_cursor_image_from_resource(in_cursor, in_hotspot);
		if (image.is_valid()) {
			data = image->save_png_to_buffer();
		}
	}
	EngineDebugger::get_singleton()->send_message("game_view:cursor_set_custom_image", { data, in_shape, in_hotspot });
}

void DisplaySystemMacOSEmbedded::swap_buffers() {
#ifdef GLES3_ENABLED
	if (gl_manager) {
		gl_manager->swap_buffers();
	}
#endif
}

void DisplaySystemMacOSEmbeddedState::serialize(PackedByteArray &out_data_arg) {
	out_data_arg.resize(32);

	uint8_t *data = out_data_arg.ptrw();
	data += encode_float(screen_max_scale, data);
	data += encode_float(screen_dpi, data);
	data += encode_float(screen_window_scale, data);
	data += encode_uint32(display_id, data);
	data += encode_double(screen_max_edr, data);
	data += encode_double(screen_max_potential_edr, data);

	// Assert we had enough space.
	ASSERT_IN_DEV_BUILD(out_data_arg.size() >= (data - out_data_arg.ptrw()));
}

Error DisplaySystemMacOSEmbeddedState::deserialize(const PackedByteArray &in_data_arg) {
	const uint8_t *data = in_data_arg.ptr();

	screen_max_scale = decode_float(data);
	data += sizeof(float);
	screen_dpi = decode_float(data);
	data += sizeof(float);
	screen_window_scale = decode_float(data);
	data += sizeof(float);
	display_id = decode_uint32(data);
	data += sizeof(uint32_t);
	screen_max_edr = decode_double(data);
	data += sizeof(double);
	screen_max_potential_edr = decode_double(data);

	return OK;
}
