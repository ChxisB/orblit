/**************************************************************************/
/*  display_system_web.cpp                                                */

#include "display_system_web.h"

#include "dom_keys.inc"
#include "js.h"
#include "os_web.h"

#include "core/config/project_settings.h"
#include "core/input/input.h"
#include "core/input/input_event.h"
#include "core/io/dir_access.h"
#include "core/os/main_loop.h"
#include "core/os/os.h"
#include "systems/display/native_menu.h"
#include "systems/rendering/dummy/rasterizer_dummy.h"

#ifdef PROXY_TO_PTHREAD_ENABLED
#include "core/object/callable_mp.h"
#endif

#ifdef GLES3_ENABLED
#include "backends/opengl/rasterizer_opengl.h"
#endif

#ifdef WEBGPU_ENABLED
#include "backends/webgpu/rendering_context_driver_webgpu.h"
#include "systems/rendering/renderer_rendering_device/renderer_compositor_rendering_device.h"
#include "systems/rendering/rendering_device.h"
#endif

#include <emscripten.h>
#include <png.h>

#define DOM_BUTTON_LEFT 0
#define DOM_BUTTON_MIDDLE 1
#define DOM_BUTTON_RIGHT 2
#define DOM_BUTTON_XBUTTON1 3
#define DOM_BUTTON_XBUTTON2 4

DisplaySystemWeb *DisplaySystemWeb::get_singleton() {
	return static_cast<DisplaySystemWeb *>(DisplaySystem::get_singleton());
}

// Window (canvas)
bool DisplaySystemWeb::check_size_force_redraw() {
	bool size_changed = orblit_js_display_size_update() != 0;
	if (size_changed && rect_changed_callback.is_valid()) {
		Size2i window_size = window_get_size();
		Variant size = Rect2i(Point2i(), window_size); // TODO use window_get_position if implemented.
		rect_changed_callback.call(size);
		emscripten_set_canvas_element_size(canvas_id, window_size.x, window_size.y);
#ifdef WEBGPU_ENABLED
		if (rendering_context) {
			rendering_context->window_set_size(DisplaySystemEnums::MAIN_WINDOW_ID, window_size.x, window_size.y);
		}
#endif
	}
	return size_changed;
}

void DisplaySystemWeb::fullscreen_change_callback(int in_fullscreen) {
#ifdef PROXY_TO_PTHREAD_ENABLED
	if (!Thread::is_main_thread()) {
		static_callable(DisplaySystemWeb::_fullscreen_change_callback).call_deferred(in_fullscreen);
		return;
	}
#endif

	_fullscreen_change_callback(in_fullscreen);
}

void DisplaySystemWeb::_fullscreen_change_callback(int in_fullscreen) {
	DisplaySystemWeb *display = get_singleton();
	if (in_fullscreen) {
		display->window_mode = DisplaySystemEnums::WINDOW_MODE_FULLSCREEN;
	} else {
		display->window_mode = DisplaySystemEnums::WINDOW_MODE_WINDOWED;
	}
}

// Drag and drop callback.
void DisplaySystemWeb::drop_files_js_callback(const char **in_filev, int in_filec) {
	Vector<String> files;
	for (int i = 0; i < in_filec; i++) {
		files.push_back(String::utf8(in_filev[i]));
	}

#ifdef PROXY_TO_PTHREAD_ENABLED
	if (!Thread::is_main_thread()) {
		static_callable(DisplaySystemWeb::_drop_files_js_callback).call_deferred(files);
		return;
	}
#endif

	_drop_files_js_callback(files);
}

void DisplaySystemWeb::_drop_files_js_callback(const Vector<String> &in_files_arg) {
	// Dropped files on the web are copied in memory, into a temporary folder.
	// The first element from the callback is expected to be the temporary folder.
	RETURN_IF(in_files_arg.is_empty());
	DisplaySystemWeb *ds = get_singleton();
	if (likely(ds && ds->drop_files_callback.is_valid())) {
		Variant v_files = in_files_arg.slice(1); // Without the temporary folder name.
		const Variant *v_args[1] = { &v_files };
		Variant ret;
		Callable::CallError ce;
		ds->drop_files_callback.callp((const Variant **)&v_args, 1, ret, ce);
		if (ce.error != Callable::CallError::CALL_OK) {
			PRINT_ERROR(vformat("Failed to execute drop files callback: %s.", Variant::get_callable_error_text(ds->drop_files_callback, v_args, 1, ce)));
		}
	}
	// Remove the temporary folder recursively.
	Ref<DirAccess> dir = DirAccess::open(in_files_arg[0]);
	RETURN_IF(dir.is_null());
	dir->erase_contents_recursive();
	dir.unref();
	DirAccess::remove_absolute(in_files_arg[0]);
}

// Web quit request callback.
void DisplaySystemWeb::request_quit_callback() {
#ifdef PROXY_TO_PTHREAD_ENABLED
	if (!Thread::is_main_thread()) {
		static_callable(DisplaySystemWeb::_request_quit_callback).call_deferred();
		return;
	}
#endif

	_request_quit_callback();
}

void DisplaySystemWeb::_request_quit_callback() {
	DisplaySystemWeb *ds = get_singleton();
	if (ds && ds->window_event_callback.is_valid()) {
		Variant event = int(DisplaySystemEnums::WINDOW_EVENT_CLOSE_REQUEST);
		ds->window_event_callback.call(event);
	}
}

// Keys

void DisplaySystemWeb::dom2orblit_mod(Ref<InputEventWithModifiers> ev, int in_mod, Key in_keycode) {
	if (in_keycode != Key::SHIFT) {
		ev->set_shift_pressed(in_mod & 1);
	}
	if (in_keycode != Key::ALT) {
		ev->set_alt_pressed(in_mod & 2);
	}
	if (in_keycode != Key::CTRL) {
		ev->set_ctrl_pressed(in_mod & 4);
	}
	if (in_keycode != Key::META) {
		ev->set_meta_pressed(in_mod & 8);
	}
}

void DisplaySystemWeb::key_callback(int in_pressed, int in_repeat, int in_modifiers) {
	DisplaySystemWeb *ds = get_singleton();
	JSKeyEvent &key_event = ds->key_event;

	const String code = String::utf8(key_event.code);
	const String key = String::utf8(key_event.key);

#ifdef PROXY_TO_PTHREAD_ENABLED
	if (!Thread::is_main_thread()) {
		static_callable(DisplaySystemWeb::_key_callback).call_deferred(code, key, in_pressed, in_repeat, in_modifiers);
		return;
	}
#endif

	_key_callback(code, key, in_pressed, in_repeat, in_modifiers);
}

void DisplaySystemWeb::_key_callback(const String &in_key_event_code, const String &in_key_event_key, int in_pressed, int in_repeat, int in_modifiers) {
	// Resume audio context after input in case autoplay was denied.
	OS_Web::get_singleton()->resume_audio();

	DisplaySystemWeb *ds = get_singleton();
	if (ds->ime_started) {
		return;
	}

	char32_t c = 0x00;
	String unicode = in_key_event_key;
	if (unicode.length() == 1) {
		c = unicode[0];
	}

	Key keycode = dom_code2orblit_scancode(in_key_event_code.utf8().get_data(), in_key_event_key.utf8().get_data(), false);
	Key scancode = dom_code2orblit_scancode(in_key_event_code.utf8().get_data(), in_key_event_key.utf8().get_data(), true);
	KeyLocation location = dom_code2orblit_key_location(in_key_event_code.utf8().get_data());

	DisplaySystemWeb::KeyEvent ke;

	ke.pressed = in_pressed;
	ke.echo = in_repeat;
	ke.raw = true;
	ke.keycode = fix_keycode(c, keycode);
	ke.physical_keycode = scancode;
	ke.key_label = fix_key_label(c, keycode);
	ke.unicode = fix_unicode(c);
	ke.location = location;
	ke.mod = in_modifiers;

	if (ds->key_event_pos >= ds->key_event_buffer.size()) {
		ds->key_event_buffer.resize(1 + ds->key_event_pos);
	}
	ds->key_event_buffer.write[ds->key_event_pos++] = ke;

	// Make sure to flush all events so we can call restricted APIs inside the event.
	Input::get_singleton()->flush_buffered_events();
}

// Mouse

int DisplaySystemWeb::mouse_button_callback(int in_pressed, int in_button, double in_x_arg, double in_y_arg, int in_modifiers) {
#ifdef PROXY_TO_PTHREAD_ENABLED
	if (!Thread::is_main_thread()) {
		static_callable(DisplaySystemWeb::_mouse_button_callback).call_deferred(in_pressed, in_button, in_x_arg, in_y_arg, in_modifiers);
		return true;
	}
#endif

	return _mouse_button_callback(in_pressed, in_button, in_x_arg, in_y_arg, in_modifiers);
}

int DisplaySystemWeb::_mouse_button_callback(int in_pressed, int in_button, double in_x_arg, double in_y_arg, int in_modifiers) {
	DisplaySystemWeb *ds = get_singleton();

	Point2 pos(in_x_arg, in_y_arg);
	Ref<InputEventMouseButton> ev;
	ev.instantiate();
	ev->set_position(pos);
	ev->set_global_position(pos);
	ev->set_pressed(in_pressed);
	dom2orblit_mod(ev, in_modifiers, Key::NONE);

	switch (in_button) {
		case DOM_BUTTON_LEFT:
			ev->set_button_index(MouseButton::LEFT);
			break;
		case DOM_BUTTON_MIDDLE:
			ev->set_button_index(MouseButton::MIDDLE);
			break;
		case DOM_BUTTON_RIGHT:
			ev->set_button_index(MouseButton::RIGHT);
			break;
		case DOM_BUTTON_XBUTTON1:
			ev->set_button_index(MouseButton::MB_XBUTTON1);
			break;
		case DOM_BUTTON_XBUTTON2:
			ev->set_button_index(MouseButton::MB_XBUTTON2);
			break;
		default:
			return false;
	}

	if (in_pressed) {
		uint64_t diff = (OS::get_singleton()->get_ticks_usec() / 1000) - ds->last_click_ms;

		if (ev->get_button_index() == ds->last_click_button_index) {
			if (diff < 400 && Point2(ds->last_click_pos).distance_to(ev->get_position()) < 5) {
				ds->last_click_ms = 0;
				ds->last_click_pos = Point2(-100, -100);
				ds->last_click_button_index = MouseButton::NONE;
				ev->set_double_click(true);
			}

		} else {
			ds->last_click_button_index = ev->get_button_index();
		}

		if (!ev->is_double_click()) {
			ds->last_click_ms += diff;
			ds->last_click_pos = ev->get_position();
		}
	}

	BitField<MouseButtonMask> mask = Input::get_singleton()->get_mouse_button_mask();
	MouseButtonMask button_flag = mouse_button_to_mask(ev->get_button_index());
	if (ev->is_pressed()) {
		mask.set_flag(button_flag);
	} else if (mask.has_flag(button_flag)) {
		mask.clear_flag(button_flag);
	} else {
		// Received release event, but press was outside the canvas, so ignore.
		return false;
	}
	ev->set_button_mask(mask);

	Input::get_singleton()->parse_input_event(ev);
	// Resume audio context after input in case autoplay was denied.
	OS_Web::get_singleton()->resume_audio();

	// Make sure to flush all events so we can call restricted APIs inside the event.
	Input::get_singleton()->flush_buffered_events();

	// Prevent multi-click text selection and wheel-click scrolling anchor.
	// Context menu is prevented through contextmenu event.
	return true;
}

void DisplaySystemWeb::mouse_move_callback(double in_x_arg, double in_y_arg, double in_rel_x, double in_rel_y, int in_modifiers, double in_pressure) {
#ifdef PROXY_TO_PTHREAD_ENABLED
	if (!Thread::is_main_thread()) {
		static_callable(DisplaySystemWeb::_mouse_move_callback).call_deferred(in_x_arg, in_y_arg, in_rel_x, in_rel_y, in_modifiers, in_pressure);
		return;
	}
#endif

	_mouse_move_callback(in_x_arg, in_y_arg, in_rel_x, in_rel_y, in_modifiers, in_pressure);
}

void DisplaySystemWeb::_mouse_move_callback(double in_x_arg, double in_y_arg, double in_rel_x, double in_rel_y, int in_modifiers, double in_pressure) {
	BitField<MouseButtonMask> input_mask = Input::get_singleton()->get_mouse_button_mask();
	// For motion outside the canvas, only read mouse movement if dragging
	// started inside the canvas; imitating desktop app behavior.
	if (!get_singleton()->cursor_inside_canvas && input_mask.is_empty()) {
		return;
	}

	Point2 pos(in_x_arg, in_y_arg);
	Ref<InputEventMouseMotion> ev;
	ev.instantiate();
	dom2orblit_mod(ev, in_modifiers, Key::NONE);
	ev->set_button_mask(input_mask);

	ev->set_position(pos);
	ev->set_global_position(pos);
	ev->set_pressure((float)in_pressure);

	ev->set_relative(Vector2(in_rel_x, in_rel_y));
	ev->set_relative_screen_position(ev->get_relative());
	ev->set_velocity(Input::get_singleton()->get_last_mouse_velocity());
	ev->set_screen_velocity(ev->get_velocity());

	Input::get_singleton()->parse_input_event(ev);
}

// Cursor
const char *DisplaySystemWeb::orblit2dom_cursor(DisplaySystemEnums::CursorShape in_shape) {
	switch (in_shape) {
		case DisplaySystemEnums::CURSOR_ARROW:
			return "default";
		case DisplaySystemEnums::CURSOR_IBEAM:
			return "text";
		case DisplaySystemEnums::CURSOR_POINTING_HAND:
			return "pointer";
		case DisplaySystemEnums::CURSOR_CROSS:
			return "crosshair";
		case DisplaySystemEnums::CURSOR_WAIT:
			return "wait";
		case DisplaySystemEnums::CURSOR_BUSY:
			return "progress";
		case DisplaySystemEnums::CURSOR_DRAG:
			return "grab";
		case DisplaySystemEnums::CURSOR_CAN_DROP:
			return "grabbing";
		case DisplaySystemEnums::CURSOR_FORBIDDEN:
			return "no-drop";
		case DisplaySystemEnums::CURSOR_VSIZE:
			return "ns-resize";
		case DisplaySystemEnums::CURSOR_HSIZE:
			return "ew-resize";
		case DisplaySystemEnums::CURSOR_BDIAGSIZE:
			return "nesw-resize";
		case DisplaySystemEnums::CURSOR_FDIAGSIZE:
			return "nwse-resize";
		case DisplaySystemEnums::CURSOR_MOVE:
			return "move";
		case DisplaySystemEnums::CURSOR_VSPLIT:
			return "row-resize";
		case DisplaySystemEnums::CURSOR_HSPLIT:
			return "col-resize";
		case DisplaySystemEnums::CURSOR_HELP:
			return "help";
		default:
			return "default";
	}
}

bool DisplaySystemWeb::tts_is_speaking() const {
	return orblit_js_tts_is_speaking();
}

bool DisplaySystemWeb::tts_is_paused() const {
	return orblit_js_tts_is_paused();
}

void DisplaySystemWeb::update_voices_callback(int in_size_arg, const char **in_voice) {
	Vector<String> voices;
	for (int i = 0; i < in_size_arg; i++) {
		voices.append(String::utf8(in_voice[i]));
	}

#ifdef PROXY_TO_PTHREAD_ENABLED
	if (!Thread::is_main_thread()) {
		static_callable(DisplaySystemWeb::_update_voices_callback).call_deferred(voices);
		return;
	}
#endif

	_update_voices_callback(voices);
}

void DisplaySystemWeb::_update_voices_callback(const Vector<String> &in_voices) {
	get_singleton()->voices.clear();
	for (int i = 0; i < in_voices.size(); i++) {
		Vector<String> tokens = in_voices[i].split(";", true, 2);
		if (tokens.size() == 2) {
			Dictionary voice_d;
			voice_d["name"] = tokens[1];
			voice_d["id"] = tokens[1];
			voice_d["language"] = tokens[0];
			get_singleton()->voices.push_back(voice_d);
		}
	}
}

TypedArray<Dictionary> DisplaySystemWeb::tts_get_voices() const {
	orblit_js_tts_get_voices(update_voices_callback);
	return voices;
}

void DisplaySystemWeb::tts_speak(const String &in_text, const String &in_voice, int in_volume, float in_pitch, float in_rate, int64_t in_utterance_id, bool in_interrupt) {
	if (in_interrupt) {
		tts_stop();
	}

	if (in_text.is_empty()) {
		tts_post_utterance_event(DisplaySystemEnums::TTS_UTTERANCE_CANCELED, in_utterance_id);
		return;
	}

	CharString string = in_text.utf8();
	utterance_ids[in_utterance_id] = string;

	orblit_js_tts_speak(string.get_data(), in_voice.utf8().get_data(), CLAMP(in_volume, 0, 100), CLAMP(in_pitch, 0.f, 2.f), CLAMP(in_rate, 0.1f, 10.f), in_utterance_id, DisplaySystemWeb::js_utterance_callback);
}

void DisplaySystemWeb::tts_pause() {
	orblit_js_tts_pause();
}

void DisplaySystemWeb::tts_resume() {
	orblit_js_tts_resume();
}

void DisplaySystemWeb::tts_stop() {
	for (const KeyValue<int64_t, CharString> &E : utterance_ids) {
		tts_post_utterance_event(DisplaySystemEnums::TTS_UTTERANCE_CANCELED, E.key);
	}
	utterance_ids.clear();
	orblit_js_tts_stop();
}

void DisplaySystemWeb::js_utterance_callback(int in_event, int64_t in_id_arg, int in_pos_arg) {
#ifdef PROXY_TO_PTHREAD_ENABLED
	if (!Thread::is_main_thread()) {
		static_callable(DisplaySystemWeb::_js_utterance_callback).call_deferred(in_event, in_id_arg, in_pos_arg);
		return;
	}
#endif

	_js_utterance_callback(in_event, in_id_arg, in_pos_arg);
}

void DisplaySystemWeb::_js_utterance_callback(int in_event, int64_t in_id_arg, int in_pos_arg) {
	DisplaySystemWeb *ds = (DisplaySystemWeb *)DisplaySystem::get_singleton();
	if (ds->utterance_ids.has(in_id_arg)) {
		int pos = 0;
		if ((DisplaySystemEnums::TTSUtteranceEvent)in_event == DisplaySystemEnums::TTS_UTTERANCE_BOUNDARY) {
			// Convert position from UTF-8 to UTF-32.
			const CharString &string = ds->utterance_ids[in_id_arg];
			for (int i = 0; i < MIN(in_pos_arg, string.length()); i++) {
				uint8_t c = string[i];
				if ((c & 0xe0) == 0xc0) {
					i += 1;
				} else if ((c & 0xf0) == 0xe0) {
					i += 2;
				} else if ((c & 0xf8) == 0xf0) {
					i += 3;
				}
				pos++;
			}
		} else if ((DisplaySystemEnums::TTSUtteranceEvent)in_event != DisplaySystemEnums::TTS_UTTERANCE_STARTED) {
			ds->utterance_ids.erase(in_id_arg);
		}
		ds->tts_post_utterance_event((DisplaySystemEnums::TTSUtteranceEvent)in_event, in_id_arg, pos);
	}
}

void DisplaySystemWeb::cursor_set_shape(DisplaySystemEnums::CursorShape in_shape) {
	RETURN_IF_BAD_INDEX(in_shape, DisplaySystemEnums::CURSOR_MAX);
	if (cursor_shape == in_shape) {
		return;
	}
	cursor_shape = in_shape;
	orblit_js_display_cursor_set_shape(orblit2dom_cursor(cursor_shape));
}

DisplaySystemEnums::CursorShape DisplaySystemWeb::cursor_get_shape() const {
	return cursor_shape;
}

void DisplaySystemWeb::cursor_set_custom_image(const Ref<Resource> &in_cursor, DisplaySystemEnums::CursorShape in_shape, const Vector2 &in_hotspot) {
	RETURN_IF_BAD_INDEX(in_shape, DisplaySystemEnums::CURSOR_MAX);
	if (in_cursor.is_valid()) {
		Ref<Image> image = _get_cursor_image_from_resource(in_cursor, in_hotspot);
		RETURN_IF(image.is_null());
		Vector2i texture_size = image->get_size();

		if (image->get_format() != Image::FORMAT_RGBA8) {
			image->convert(Image::FORMAT_RGBA8);
		}

		png_image png_meta;
		memset(&png_meta, 0, sizeof png_meta);
		png_meta.version = PNG_IMAGE_VERSION;
		png_meta.width = texture_size.width;
		png_meta.height = texture_size.height;
		png_meta.format = PNG_FORMAT_RGBA;

		PackedByteArray png;
		size_t len;
		PackedByteArray data = image->get_data();
		RETURN_IF(!png_image_write_get_memory_size(png_meta, len, 0, data.ptr(), 0, nullptr));

		png.resize(len);
		RETURN_IF(!png_image_write_to_memory(&png_meta, png.ptrw(), &len, 0, data.ptr(), 0, nullptr));

		orblit_js_display_cursor_set_custom_shape(orblit2dom_cursor(in_shape), png.ptr(), len, in_hotspot.x, in_hotspot.y);

	} else {
		orblit_js_display_cursor_set_custom_shape(orblit2dom_cursor(in_shape), nullptr, 0, 0, 0);
	}

	cursor_set_shape(cursor_shape);
}

// Mouse mode
void DisplaySystemWeb::_mouse_update_mode() {
	DisplaySystemEnums::MouseMode wanted_mouse_mode = mouse_mode_override_enabled
			? mouse_mode_override
			: mouse_mode_base;

	RETURN_IF_MSG(wanted_mouse_mode == DisplaySystemEnums::MOUSE_MODE_CONFINED || wanted_mouse_mode == DisplaySystemEnums::MOUSE_MODE_CONFINED_HIDDEN, "DisplaySystemEnums::MOUSE_MODE_CONFINED is not supported for the Web platform.");
	if (wanted_mouse_mode == mouse_get_mode()) {
		return;
	}

	if (wanted_mouse_mode == DisplaySystemEnums::MOUSE_MODE_VISIBLE) {
		orblit_js_display_cursor_set_visible(1);
		orblit_js_display_cursor_lock_set(0);

	} else if (wanted_mouse_mode == DisplaySystemEnums::MOUSE_MODE_HIDDEN) {
		orblit_js_display_cursor_set_visible(0);
		orblit_js_display_cursor_lock_set(0);

	} else if (wanted_mouse_mode == DisplaySystemEnums::MOUSE_MODE_CAPTURED) {
		orblit_js_display_cursor_set_visible(1);
		orblit_js_display_cursor_lock_set(1);
	}
}

void DisplaySystemWeb::mouse_set_mode(DisplaySystemEnums::MouseMode in_mode) {
	RETURN_IF_BAD_INDEX(in_mode, DisplaySystemEnums::MouseMode::MOUSE_MODE_MAX);

	if (mouse_mode_override_enabled) {
		mouse_mode_base = in_mode;
		// No need to update, as override is enabled.
		return;
	}
	if (in_mode == mouse_mode_base && in_mode == mouse_get_mode()) {
		// No need to update, as it is currently set as the correct mode.
		return;
	}

	mouse_mode_base = in_mode;
	_mouse_update_mode();
}

DisplaySystemEnums::MouseMode DisplaySystemWeb::mouse_get_mode() const {
	if (orblit_js_display_cursor_is_hidden()) {
		return DisplaySystemEnums::MOUSE_MODE_HIDDEN;
	}

	if (orblit_js_display_cursor_is_locked()) {
		return DisplaySystemEnums::MOUSE_MODE_CAPTURED;
	}
	return DisplaySystemEnums::MOUSE_MODE_VISIBLE;
}

void DisplaySystemWeb::mouse_set_mode_override(DisplaySystemEnums::MouseMode in_mode) {
	RETURN_IF_BAD_INDEX(in_mode, DisplaySystemEnums::MouseMode::MOUSE_MODE_MAX);

	if (!mouse_mode_override_enabled) {
		mouse_mode_override = in_mode;
		// No need to update, as override is not enabled.
		return;
	}
	if (in_mode == mouse_mode_override && in_mode == mouse_get_mode()) {
		// No need to update, as it is currently set as the correct mode.
		return;
	}

	mouse_mode_override = in_mode;
	_mouse_update_mode();
}

DisplaySystemEnums::MouseMode DisplaySystemWeb::mouse_get_mode_override() const {
	return mouse_mode_override;
}

void DisplaySystemWeb::mouse_set_mode_override_enabled(bool in_override_enabled) {
	if (in_override_enabled == mouse_mode_override_enabled) {
		return;
	}
	mouse_mode_override_enabled = in_override_enabled;
	_mouse_update_mode();
}

bool DisplaySystemWeb::mouse_is_mode_override_enabled() const {
	return mouse_mode_override_enabled;
}

Point2i DisplaySystemWeb::mouse_get_position() const {
	return Input::get_singleton()->get_mouse_position();
}

// Wheel
int DisplaySystemWeb::mouse_wheel_callback(int in_delta_mode, double in_delta_x, double in_delta_y) {
#ifdef PROXY_TO_PTHREAD_ENABLED
	if (!Thread::is_main_thread()) {
		static_callable(DisplaySystemWeb::_mouse_wheel_callback).call_deferred(in_delta_mode, in_delta_x, in_delta_y);
		return true;
	}
#endif

	return _mouse_wheel_callback(in_delta_mode, in_delta_x, in_delta_y);
}

int DisplaySystemWeb::_mouse_wheel_callback(int in_delta_mode, double in_delta_x, double in_delta_y) {
	if (!orblit_js_display_canvas_is_focused() && !orblit_js_is_ime_focused()) {
		if (get_singleton()->cursor_inside_canvas) {
			orblit_js_display_canvas_focus();
		} else {
			return false;
		}
	}

	Input *input = Input::get_singleton();
	Ref<InputEventMouseButton> ev;
	ev.instantiate();
	ev->set_position(input->get_mouse_position());
	ev->set_global_position(ev->get_position());

	ev->set_shift_pressed(input->is_key_pressed(Key::SHIFT));
	ev->set_alt_pressed(input->is_key_pressed(Key::ALT));
	ev->set_ctrl_pressed(input->is_key_pressed(Key::CTRL));
	ev->set_meta_pressed(input->is_key_pressed(Key::META));

	enum DeltaMode {
		DELTA_MODE_PIXEL = 0,
		DELTA_MODE_LINE = 1,
		DELTA_MODE_PAGE = 2,
	};
	const float MOUSE_WHEEL_PIXEL_FACTOR = 0.03f;
	const float MOUSE_WHEEL_LINE_FACTOR = 0.3f;
	const float MOUSE_WHEEL_PAGE_FACTOR = 1.0f;
	float mouse_wheel_factor;

	switch (in_delta_mode) {
		case DELTA_MODE_PIXEL: {
			mouse_wheel_factor = MOUSE_WHEEL_PIXEL_FACTOR;
		} break;
		case DELTA_MODE_LINE: {
			mouse_wheel_factor = MOUSE_WHEEL_LINE_FACTOR;
		} break;
		case DELTA_MODE_PAGE: {
			mouse_wheel_factor = MOUSE_WHEEL_PAGE_FACTOR;
		} break;
	}

	if (in_delta_y < 0) {
		ev->set_button_index(MouseButton::WHEEL_UP);
		ev->set_factor(-in_delta_y * mouse_wheel_factor);
	} else if (in_delta_y > 0) {
		ev->set_button_index(MouseButton::WHEEL_DOWN);
		ev->set_factor(in_delta_y * mouse_wheel_factor);
	} else if (in_delta_x > 0) {
		ev->set_button_index(MouseButton::WHEEL_LEFT);
		ev->set_factor(in_delta_x * mouse_wheel_factor);
	} else if (in_delta_x < 0) {
		ev->set_button_index(MouseButton::WHEEL_RIGHT);
		ev->set_factor(-in_delta_x * mouse_wheel_factor);
	} else {
		return false;
	}

	MouseButtonMask button_flag = mouse_button_to_mask(ev->get_button_index());
	BitField<MouseButtonMask> button_mask = input->get_mouse_button_mask();
	button_mask.set_flag(button_flag);

	ev->set_pressed(true);
	ev->set_button_mask(button_mask);
	input->parse_input_event(ev);

	Ref<InputEventMouseButton> release = ev->duplicate();
	release->set_pressed(false);
	release->set_button_mask(input->get_mouse_button_mask());
	input->parse_input_event(release);

	return true;
}

// Touch
void DisplaySystemWeb::touch_callback(int in_type_arg, int in_count) {
#ifdef PROXY_TO_PTHREAD_ENABLED
	if (!Thread::is_main_thread()) {
		static_callable(DisplaySystemWeb::_touch_callback).call_deferred(in_type_arg, in_count);
		return;
	}
#endif

	_touch_callback(in_type_arg, in_count);
}

void DisplaySystemWeb::_touch_callback(int in_type_arg, int in_count) {
	DisplaySystemWeb *ds = get_singleton();

	const JSTouchEvent &touch_event = ds->touch_event;
	for (int i = 0; i < in_count; i++) {
		Point2 point(touch_event.coords[i * 2], touch_event.coords[i * 2 + 1]);
		if (in_type_arg == 2) {
			// touchmove
			Ref<InputEventScreenDrag> ev;
			ev.instantiate();
			ev->set_index(touch_event.identifier[i]);
			ev->set_position(point);

			Point2 &prev = ds->touches[i];
			ev->set_relative(ev->get_position() - prev);
			ev->set_relative_screen_position(ev->get_relative());
			prev = ev->get_position();

			Input::get_singleton()->parse_input_event(ev);
		} else {
			// touchstart/touchend
			Ref<InputEventScreenTouch> ev;

			// Resume audio context after input in case autoplay was denied.
			OS_Web::get_singleton()->resume_audio();

			ev.instantiate();
			ev->set_index(touch_event.identifier[i]);
			ev->set_position(point);
			ev->set_pressed(in_type_arg == 0);
			ds->touches[i] = point;

			Input::get_singleton()->parse_input_event(ev);

			// Make sure to flush all events so we can call restricted APIs inside the event.
			Input::get_singleton()->flush_buffered_events();
		}
	}
}

bool DisplaySystemWeb::is_touchscreen_available() const {
	return orblit_js_display_touchscreen_is_available() || (Input::get_singleton() && Input::get_singleton()->is_emulating_touch_from_mouse());
}

// Virtual Keyboard
void DisplaySystemWeb::vk_input_text_callback(const char *in_text, int in_cursor) {
	String text = String::utf8(in_text);

#ifdef PROXY_TO_PTHREAD_ENABLED
	if (!Thread::is_main_thread()) {
		static_callable(DisplaySystemWeb::_vk_input_text_callback).call_deferred(text, in_cursor);
		return;
	}
#endif

	_vk_input_text_callback(text, in_cursor);
}

void DisplaySystemWeb::_vk_input_text_callback(const String &in_text, int in_cursor) {
	DisplaySystemWeb *ds = DisplaySystemWeb::get_singleton();
	if (!ds || !ds->input_text_callback.is_valid()) {
		return;
	}
	// Call input_text
	ds->input_text_callback.call(in_text, true);
	// Insert key right to reach position.
	Input *input = Input::get_singleton();
	Ref<InputEventKey> k;
	for (int i = 0; i < in_cursor; i++) {
		k.instantiate();
		k->set_pressed(true);
		k->set_echo(false);
		k->set_keycode(Key::RIGHT);
		input->parse_input_event(k);
		k.instantiate();
		k->set_pressed(false);
		k->set_echo(false);
		k->set_keycode(Key::RIGHT);
		input->parse_input_event(k);
	}
}

void DisplaySystemWeb::virtual_keyboard_show(const String &in_existing_text, const Rect2 &in_screen_rect, DisplaySystemEnums::VirtualKeyboardType in_type_arg, int in_max_input_length, int in_cursor_start, int in_cursor_end) {
	orblit_js_display_vk_show(in_existing_text.utf8().get_data(), in_type_arg, in_cursor_start, in_cursor_end);
}

void DisplaySystemWeb::virtual_keyboard_hide() {
	orblit_js_display_vk_hide();
}

void DisplaySystemWeb::window_blur_callback() {
#ifdef PROXY_TO_PTHREAD_ENABLED
	if (!Thread::is_main_thread()) {
		static_callable(DisplaySystemWeb::_window_blur_callback).call_deferred();
		return;
	}
#endif

	_window_blur_callback();
}

void DisplaySystemWeb::_window_blur_callback() {
	Input::get_singleton()->release_pressed_events();
}

// Gamepad
void DisplaySystemWeb::gamepad_callback(int in_index, int in_connected, const char *in_id_arg, const char *in_guid) {
	String id = in_id_arg;
	String guid = in_guid;

#ifdef PROXY_TO_PTHREAD_ENABLED
	if (!Thread::is_main_thread()) {
		static_callable(DisplaySystemWeb::_gamepad_callback).call_deferred(in_index, in_connected, id, guid);
		return;
	}
#endif

	_gamepad_callback(in_index, in_connected, id, guid);
}

void DisplaySystemWeb::_gamepad_callback(int in_index, int in_connected, const String &in_id_arg, const String &in_guid) {
	if (in_connected) {
		DisplaySystemWeb::get_singleton()->gamepad_count += 1;
	} else {
		DisplaySystemWeb::get_singleton()->gamepad_count -= 1;
	}

	Input *input = Input::get_singleton();
	if (in_connected) {
		input->joy_connection_changed(in_index, true, in_id_arg, in_guid);
	} else {
		input->joy_connection_changed(in_index, false, "");
	}
}

// IME.
void DisplaySystemWeb::ime_callback(int in_type_arg, const char *in_text) {
	String text = String::utf8(in_text);

#ifdef PROXY_TO_PTHREAD_ENABLED
	if (!Thread::is_main_thread()) {
		static_callable(DisplaySystemWeb::_ime_callback).call_deferred(in_type_arg, text);
		return;
	}
#endif

	_ime_callback(in_type_arg, text);
}

void DisplaySystemWeb::_ime_callback(int in_type_arg, const String &in_text) {
	DisplaySystemWeb *ds = get_singleton();
	// Resume audio context after input in case autoplay was denied.
	OS_Web::get_singleton()->resume_audio();

	switch (in_type_arg) {
		case 0: {
			// IME start.
			ds->ime_text = String();
			ds->ime_selection = Vector2i();
			for (int i = ds->key_event_pos - 1; i >= 0; i--) {
				// Delete last raw keydown event from query.
				if (ds->key_event_buffer[i].pressed && ds->key_event_buffer[i].raw) {
					ds->key_event_buffer.remove_at(i);
					ds->key_event_pos--;
					break;
				}
			}
			OS::get_singleton()->get_main_loop()->notification(MainLoop::NOTIFICATION_OS_IME_UPDATE);
			ds->ime_started = true;
		} break;
		case 1: {
			// IME update.
			if (ds->ime_active && ds->ime_started) {
				ds->ime_text = in_text;
				ds->ime_selection = Vector2i(ds->ime_text.length(), ds->ime_text.length());
				OS::get_singleton()->get_main_loop()->notification(MainLoop::NOTIFICATION_OS_IME_UPDATE);
			}
		} break;
		case 2: {
			// IME commit.
			if (ds->ime_active && ds->ime_started) {
				ds->ime_started = false;

				ds->ime_text = String();
				ds->ime_selection = Vector2i();
				OS::get_singleton()->get_main_loop()->notification(MainLoop::NOTIFICATION_OS_IME_UPDATE);

				String text = in_text;
				for (int i = 0; i < text.length(); i++) {
					DisplaySystemWeb::KeyEvent ke;

					ke.pressed = true;
					ke.echo = false;
					ke.raw = false;
					ke.keycode = Key::NONE;
					ke.physical_keycode = Key::NONE;
					ke.key_label = Key::NONE;
					ke.unicode = text[i];
					ke.mod = 0;

					if (ds->key_event_pos >= ds->key_event_buffer.size()) {
						ds->key_event_buffer.resize(1 + ds->key_event_pos);
					}
					ds->key_event_buffer.write[ds->key_event_pos++] = ke;
				}
			}
		} break;
		default:
			break;
	}

	ds->process_keys();
	Input::get_singleton()->flush_buffered_events();
}

void DisplaySystemWeb::window_set_ime_active(const bool in_active, DisplaySystemEnums::WindowID in_window_arg) {
	ime_active = in_active;
	orblit_js_set_ime_active(in_active);
}

void DisplaySystemWeb::window_set_ime_position(const Point2i &in_pos_arg, DisplaySystemEnums::WindowID in_window_arg) {
	orblit_js_set_ime_position(in_pos_arg.x, in_pos_arg.y);
}

Point2i DisplaySystemWeb::ime_get_selection() const {
	return ime_selection;
}

String DisplaySystemWeb::ime_get_text() const {
	return ime_text;
}

void DisplaySystemWeb::process_joypads() {
	Input *input = Input::get_singleton();
	int32_t pads = orblit_js_input_gamepad_sample_count();
	int32_t s_btns_num = 0;
	int32_t s_axes_num = 0;
	int32_t s_standard = 0;
	float s_btns[16];
	float s_axes[10];
	for (int idx = 0; idx < pads; idx++) {
		int err = orblit_js_input_gamepad_sample_get(idx, s_btns, &s_btns_num, s_axes, &s_axes_num, &s_standard);
		if (err) {
			continue;
		}
		for (int b = 0; b < s_btns_num; b++) {
			// Buttons 6 and 7 in the standard mapping need to be
			// axis to be handled as JoyAxis::TRIGGER by Orblit.
			if (s_standard && (b == 6)) {
				input->joy_axis(idx, JoyAxis::TRIGGER_LEFT, s_btns[b]);
			} else if (s_standard && (b == 7)) {
				input->joy_axis(idx, JoyAxis::TRIGGER_RIGHT, s_btns[b]);
			} else {
				input->joy_button(idx, (JoyButton)b, s_btns[b]);
			}
		}
		for (int a = 0; a < s_axes_num; a++) {
			input->joy_axis(idx, (JoyAxis)a, s_axes[a]);
		}
	}
}

Vector<String> DisplaySystemWeb::get_rendering_drivers_func() {
	Vector<String> drivers;
#ifdef GLES3_ENABLED
	drivers.push_back("opengl3");
#endif
#ifdef WEBGPU_ENABLED
	drivers.push_back("webgpu");
#endif
	return drivers;
}

// Clipboard
void DisplaySystemWeb::update_clipboard_callback(const char *in_text) {
	String text = String::utf8(in_text);

#ifdef PROXY_TO_PTHREAD_ENABLED
	if (!Thread::is_main_thread()) {
		static_callable(DisplaySystemWeb::_update_clipboard_callback).call_deferred(text);
		return;
	}
#endif

	_update_clipboard_callback(text);
}

void DisplaySystemWeb::_update_clipboard_callback(const String &in_text) {
	get_singleton()->clipboard = in_text;
}

void DisplaySystemWeb::clipboard_set(const String &in_text) {
	clipboard = in_text;
	int err = orblit_js_display_clipboard_set(in_text.utf8().get_data());
	RETURN_IF_MSG(err, "Clipboard API is not supported.");
}

String DisplaySystemWeb::clipboard_get() const {
	orblit_js_display_clipboard_get(update_clipboard_callback);
	return clipboard;
}

void DisplaySystemWeb::send_window_event_callback(int in_notification) {
#ifdef PROXY_TO_PTHREAD_ENABLED
	if (!Thread::is_main_thread()) {
		static_callable(DisplaySystemWeb::_send_window_event_callback).call_deferred(in_notification);
		return;
	}
#endif

	_send_window_event_callback(in_notification);
}

void DisplaySystemWeb::_send_window_event_callback(int in_notification) {
	DisplaySystemWeb *ds = get_singleton();
	if (!ds) {
		return;
	}
	if (in_notification == DisplaySystemEnums::WINDOW_EVENT_MOUSE_ENTER || in_notification == DisplaySystemEnums::WINDOW_EVENT_MOUSE_EXIT) {
		ds->cursor_inside_canvas = in_notification == DisplaySystemEnums::WINDOW_EVENT_MOUSE_ENTER;
	}
	if (orblit_js_is_ime_focused() && (in_notification == DisplaySystemEnums::WINDOW_EVENT_FOCUS_IN || in_notification == DisplaySystemEnums::WINDOW_EVENT_FOCUS_OUT)) {
		return;
	}
	if (ds->window_event_callback.is_valid()) {
		Variant event = int(in_notification);
		ds->window_event_callback.call(event);
	}
}

void DisplaySystemWeb::set_icon(const Ref<Image> &in_icon) {
	if (in_icon.is_valid()) {
		RETURN_IF(in_icon->get_width() <= 0 || in_icon->get_height() <= 0);

		Ref<Image> icon = in_icon;
		if (icon->is_compressed()) {
			icon = icon->duplicate();
			RETURN_IF(icon->decompress() != OK);
		}
		if (icon->get_format() != Image::FORMAT_RGBA8) {
			if (icon == in_icon) {
				icon = icon->duplicate();
			}
			icon->convert(Image::FORMAT_RGBA8);
		}

		png_image png_meta;
		memset(&png_meta, 0, sizeof png_meta);
		png_meta.version = PNG_IMAGE_VERSION;
		png_meta.width = icon->get_width();
		png_meta.height = icon->get_height();
		png_meta.format = PNG_FORMAT_RGBA;

		PackedByteArray png;
		size_t len;
		PackedByteArray data = icon->get_data();
		RETURN_IF(!png_image_write_get_memory_size(png_meta, len, 0, data.ptr(), 0, nullptr));

		png.resize(len);
		RETURN_IF(!png_image_write_to_memory(&png_meta, png.ptrw(), &len, 0, data.ptr(), 0, nullptr));

		orblit_js_display_window_icon_set(png.ptr(), len);
	} else {
		orblit_js_display_window_icon_set(nullptr, 0);
	}
}

void DisplaySystemWeb::_dispatch_input_event(const Ref<InputEvent> &in_event) {
	Callable cb = get_singleton()->input_event_callback;
	if (cb.is_valid()) {
		cb.call(in_event);
	}
}

void DisplaySystemWeb::init_webgl2() {
#ifdef GLES3_ENABLED
	bool webgl2_inited = false;
	if (orblit_js_display_has_webgl(2)) {
		EmscriptenWebGLContextAttributes attributes;
		emscripten_webgl_init_context_attributes(&attributes);
		attributes.alpha = OS::get_singleton()->is_layered_allowed();
		attributes.antialias = false;
		attributes.majorVersion = 2;
#ifdef PROXY_TO_PTHREAD_ENABLED
		attributes.explicitSwapControl = true;
#endif

		webgl_ctx = emscripten_webgl_create_context(canvas_id, &attributes);
		webgl2_inited = webgl_ctx && emscripten_webgl_make_context_current(webgl_ctx) == EMSCRIPTEN_RESULT_SUCCESS;
	}
	if (webgl2_inited) {
		if (!emscripten_webgl_enable_extension(webgl_ctx, "OVR_multiview2")) {
			print_verbose("Failed to enable WebXR extension.");
		}
		// The shader warm-up polls a program's completion status, which needs the extension enabled.
		emscripten_webgl_enable_extension(webgl_ctx, "KHR_parallel_shader_compile");
		RasterizerGLES3::make_current(false);

	} else {
		OS::get_singleton()->alert(
				"Your browser seems not to support WebGL 2.\n\n"
				"If possible, consider updating your browser version and video card drivers.",
				"Unable to initialize WebGL 2 video driver");
		RasterizerDummy::make_current();
	}
#else
	RasterizerDummy::make_current();
#endif
}

#ifdef WEBGPU_ENABLED
Error DisplaySystemWeb::init_webgpu(const Size2i &in_size_arg) {
	rendering_context = heap_new(RenderingContextDriverWebGPU);
	// The page loader opened the browser device before main, so a failure here has no WebGL 2 way out.
	if (rendering_context->initialize() != OK || rendering_context->window_create(DisplaySystemEnums::MAIN_WINDOW_ID, nullptr) != OK) {
		heap_delete(rendering_context);
		rendering_context = nullptr;
		return ERR_UNAVAILABLE;
	}
	rendering_context->window_set_size(DisplaySystemEnums::MAIN_WINDOW_ID, in_size_arg.x, in_size_arg.y);
	rendering_device = heap_new(RenderingDevice);
	if (rendering_device->initialize(rendering_context, DisplaySystemEnums::MAIN_WINDOW_ID) != OK) {
		heap_delete(rendering_device);
		rendering_device = nullptr;
		heap_delete(rendering_context);
		rendering_context = nullptr;
		return ERR_UNAVAILABLE;
	}
	rendering_device->screen_create(DisplaySystemEnums::MAIN_WINDOW_ID);
	RendererCompositorRD::make_current();
	return OK;
}
#endif

DisplaySystem *DisplaySystemWeb::create_func(const String &in_rendering_driver, DisplaySystemEnums::WindowMode in_window_mode, DisplaySystemEnums::VSyncMode in_vsync_mode, uint32_t in_flags_arg, const Point2i *in_position, const Size2i &in_resolution, int in_screen, DisplaySystemEnums::Context in_context_arg, int64_t in_parent_window, Error &out_error_arg) {
	return heap_new(DisplaySystemWeb(in_rendering_driver, in_window_mode, in_vsync_mode, in_flags_arg, in_position, in_resolution, in_screen, in_context_arg, in_parent_window, out_error_arg));
}

DisplaySystemWeb::DisplaySystemWeb(const String &in_rendering_driver, DisplaySystemEnums::WindowMode in_window_mode, DisplaySystemEnums::VSyncMode in_vsync_mode, uint32_t in_flags_arg, const Point2i *in_position, const Size2i &in_resolution, int in_screen, DisplaySystemEnums::Context in_context_arg, int64_t in_parent_window, Error &out_error_arg) {
	out_error_arg = OK;

	native_menu = heap_new(NativeMenu); // Dummy native menu.

	// Ensure the canvas ID.
	orblit_js_config_canvas_id_get(canvas_id, 256);

	// Handle contextmenu, webglcontextlost
	orblit_js_display_setup_canvas(in_resolution.x, in_resolution.y, (in_window_mode == DisplaySystemEnums::WINDOW_MODE_FULLSCREEN || in_window_mode == DisplaySystemEnums::WINDOW_MODE_EXCLUSIVE_FULLSCREEN), OS::get_singleton()->is_hidpi_allowed() ? 1 : 0);

	// Check if it's windows.
	swap_cancel_ok = orblit_js_display_is_swap_ok_cancel() == 1;

	// Expose method for requesting quit.
	orblit_js_os_request_quit_cb(request_quit_callback);

#ifdef WEBGPU_ENABLED
	if (in_rendering_driver == "webgpu") {
		out_error_arg = init_webgpu(in_resolution);
		if (out_error_arg != OK) {
			return;
		}
	} else
#endif
	{
		init_webgl2();
	}

	// JS Input interface (js/libs/library_input.js)
	orblit_js_input_mouse_button_cb(&DisplaySystemWeb::mouse_button_callback);
	orblit_js_input_mouse_move_cb(&DisplaySystemWeb::mouse_move_callback);
	orblit_js_input_mouse_wheel_cb(&DisplaySystemWeb::mouse_wheel_callback);
	orblit_js_input_touch_cb(&DisplaySystemWeb::touch_callback, touch_event.identifier, touch_event.coords);
	orblit_js_input_key_cb(&DisplaySystemWeb::key_callback, key_event.code, key_event.key);
	orblit_js_input_paste_cb(&DisplaySystemWeb::update_clipboard_callback);
	orblit_js_input_drop_files_cb(&DisplaySystemWeb::drop_files_js_callback);
	orblit_js_input_gamepad_cb(&DisplaySystemWeb::gamepad_callback);
	orblit_js_set_ime_cb(&DisplaySystemWeb::ime_callback, &DisplaySystemWeb::key_callback, key_event.code, key_event.key);

	// JS Display interface (js/libs/library_display.js)
	orblit_js_display_fullscreen_cb(&DisplaySystemWeb::fullscreen_change_callback);
	orblit_js_display_window_blur_cb(&DisplaySystemWeb::window_blur_callback);
	orblit_js_display_notification_cb(&DisplaySystemWeb::send_window_event_callback,
			DisplaySystemEnums::WINDOW_EVENT_MOUSE_ENTER,
			DisplaySystemEnums::WINDOW_EVENT_MOUSE_EXIT,
			DisplaySystemEnums::WINDOW_EVENT_FOCUS_IN,
			DisplaySystemEnums::WINDOW_EVENT_FOCUS_OUT);
	orblit_js_display_vk_cb(&DisplaySystemWeb::vk_input_text_callback);

	Input::get_singleton()->set_event_dispatch_function(_dispatch_input_event);
}

DisplaySystemWeb::~DisplaySystemWeb() {
	if (native_menu) {
		heap_delete(native_menu);
		native_menu = nullptr;
	}
#ifdef WEBGPU_ENABLED
	if (rendering_device) {
		heap_delete(rendering_device);
	}
	if (rendering_context) {
		heap_delete(rendering_context);
	}
#endif
#ifdef GLES3_ENABLED
	if (webgl_ctx) {
#ifdef PROXY_TO_PTHREAD_ENABLED
		emscripten_webgl_commit_frame();
#endif
		emscripten_webgl_destroy_context(webgl_ctx);
	}
#endif
}

bool DisplaySystemWeb::has_feature(DisplaySystemEnums::Feature in_feature) const {
	switch (in_feature) {
		//case DisplaySystemEnums::FEATURE_HIDPI:
		case DisplaySystemEnums::FEATURE_ICON:
		case DisplaySystemEnums::FEATURE_CLIPBOARD:
		case DisplaySystemEnums::FEATURE_CURSOR_SHAPE:
		case DisplaySystemEnums::FEATURE_CUSTOM_CURSOR_SHAPE:
		case DisplaySystemEnums::FEATURE_MOUSE:
		case DisplaySystemEnums::FEATURE_TOUCHSCREEN:
			return true;
		//case DisplaySystemEnums::FEATURE_MOUSE_WARP:
		//case DisplaySystemEnums::FEATURE_NATIVE_DIALOG:
		//case DisplaySystemEnums::FEATURE_NATIVE_DIALOG_INPUT:
		//case DisplaySystemEnums::FEATURE_NATIVE_DIALOG_FILE:
		//case DisplaySystemEnums::FEATURE_NATIVE_DIALOG_FILE_EXTRA:
		//case DisplaySystemEnums::FEATURE_NATIVE_DIALOG_FILE_MIME:
		//case DisplaySystemEnums::FEATURE_NATIVE_ICON:
		//case DisplaySystemEnums::FEATURE_WINDOW_TRANSPARENCY:
		//case DisplaySystemEnums::FEATURE_KEEP_SCREEN_ON:
		//case DisplaySystemEnums::FEATURE_ORIENTATION:
		case DisplaySystemEnums::FEATURE_IME:
			// IME does not work with experimental VK support.
			return orblit_js_display_vk_available() == 0;
		case DisplaySystemEnums::FEATURE_VIRTUAL_KEYBOARD:
			return orblit_js_display_vk_available() != 0;
		case DisplaySystemEnums::FEATURE_TEXT_TO_SPEECH:
			return orblit_js_display_tts_available() != 0;
		default:
			return false;
	}
}

void DisplaySystemWeb::register_web_driver() {
	register_create_function("web", create_func, get_rendering_drivers_func);
}

String DisplaySystemWeb::get_name() const {
	return "web";
}

int DisplaySystemWeb::get_screen_count() const {
	return 1;
}

int DisplaySystemWeb::get_primary_screen() const {
	return 0;
}

Point2i DisplaySystemWeb::screen_get_position(int in_screen) const {
	in_screen = _get_screen_index(in_screen);
	int screen_count = get_screen_count();
	RETURN_VALUE_IF_BAD_INDEX(in_screen, screen_count, Point2i());

	return Point2i(0, 0); // TODO offsetX/Y?
}

Size2i DisplaySystemWeb::screen_get_size(int in_screen) const {
	in_screen = _get_screen_index(in_screen);
	int screen_count = get_screen_count();
	RETURN_VALUE_IF_BAD_INDEX(in_screen, screen_count, Size2i());

	int size[2];
	orblit_js_display_screen_size_get(size, size + 1);
	return Size2(size[0], size[1]);
}

Rect2i DisplaySystemWeb::screen_get_usable_rect(int in_screen) const {
	in_screen = _get_screen_index(in_screen);
	int screen_count = get_screen_count();
	RETURN_VALUE_IF_BAD_INDEX(in_screen, screen_count, Rect2i());

	int size[2];
	orblit_js_display_window_size_get(size, size + 1);
	return Rect2i(0, 0, size[0], size[1]);
}

int DisplaySystemWeb::screen_get_dpi(int in_screen) const {
	in_screen = _get_screen_index(in_screen);
	int screen_count = get_screen_count();
	RETURN_VALUE_IF_BAD_INDEX(in_screen, screen_count, 72);

	return orblit_js_display_screen_dpi_get();
}

float DisplaySystemWeb::screen_get_scale(int in_screen) const {
	in_screen = _get_screen_index(in_screen);
	int screen_count = get_screen_count();
	RETURN_VALUE_IF_BAD_INDEX(in_screen, screen_count, 1.0f);

	return orblit_js_display_pixel_ratio_get();
}

float DisplaySystemWeb::screen_get_refresh_rate(int in_screen) const {
	in_screen = _get_screen_index(in_screen);
	int screen_count = get_screen_count();
	RETURN_VALUE_IF_BAD_INDEX(in_screen, screen_count, SCREEN_REFRESH_RATE_FALLBACK);

	return SCREEN_REFRESH_RATE_FALLBACK; // Web doesn't have much of a need for the screen refresh rate, and there's no native way to do so.
}

Vector<DisplaySystemEnums::WindowID> DisplaySystemWeb::get_window_list() const {
	Vector<DisplaySystemEnums::WindowID> ret;
	ret.push_back(DisplaySystemEnums::MAIN_WINDOW_ID);
	return ret;
}

DisplaySystemEnums::WindowID DisplaySystemWeb::get_window_at_screen_position(const Point2i &in_position) const {
	return DisplaySystemEnums::MAIN_WINDOW_ID;
}

void DisplaySystemWeb::window_attach_instance_id(ObjectID in_instance, DisplaySystemEnums::WindowID in_window_arg) {
	window_attached_instance_id = in_instance;
}

ObjectID DisplaySystemWeb::window_get_attached_instance_id(DisplaySystemEnums::WindowID in_window_arg) const {
	return window_attached_instance_id;
}

void DisplaySystemWeb::window_set_rect_changed_callback(const Callable &in_callable, DisplaySystemEnums::WindowID in_window_arg) {
	rect_changed_callback = in_callable;
}

void DisplaySystemWeb::window_set_window_event_callback(const Callable &in_callable, DisplaySystemEnums::WindowID in_window_arg) {
	window_event_callback = in_callable;
}

void DisplaySystemWeb::window_set_input_event_callback(const Callable &in_callable, DisplaySystemEnums::WindowID in_window_arg) {
	input_event_callback = in_callable;
}

void DisplaySystemWeb::window_set_input_text_callback(const Callable &in_callable, DisplaySystemEnums::WindowID in_window_arg) {
	input_text_callback = in_callable;
}

void DisplaySystemWeb::window_set_drop_files_callback(const Callable &in_callable, DisplaySystemEnums::WindowID in_window_arg) {
	drop_files_callback = in_callable;
}

void DisplaySystemWeb::window_set_title(const String &in_title, DisplaySystemEnums::WindowID in_window_arg) {
	orblit_js_display_window_title_set(in_title.utf8().get_data());
}

int DisplaySystemWeb::window_get_current_screen(DisplaySystemEnums::WindowID in_window_arg) const {
	RETURN_VALUE_IF(in_window_arg != DisplaySystemEnums::MAIN_WINDOW_ID, DisplaySystemEnums::INVALID_SCREEN);
	return 0;
}

void DisplaySystemWeb::window_set_current_screen(int in_screen, DisplaySystemEnums::WindowID in_window_arg) {
	// Not implemented.
}

Point2i DisplaySystemWeb::window_get_position(DisplaySystemEnums::WindowID in_window_arg) const {
	return Point2i();
}

Point2i DisplaySystemWeb::window_get_position_with_decorations(DisplaySystemEnums::WindowID in_window_arg) const {
	return Point2i();
}

void DisplaySystemWeb::window_set_position(const Point2i &in_position, DisplaySystemEnums::WindowID in_window_arg) {
	// Not supported.
}

void DisplaySystemWeb::window_set_transient(DisplaySystemEnums::WindowID in_window_arg, DisplaySystemEnums::WindowID in_parent) {
	// Not supported.
}

void DisplaySystemWeb::window_set_max_size(const Size2i in_size_arg, DisplaySystemEnums::WindowID in_window_arg) {
	// Not supported.
}

Size2i DisplaySystemWeb::window_get_max_size(DisplaySystemEnums::WindowID in_window_arg) const {
	return Size2i();
}

void DisplaySystemWeb::window_set_min_size(const Size2i in_size_arg, DisplaySystemEnums::WindowID in_window_arg) {
	// Not supported.
}

Size2i DisplaySystemWeb::window_get_min_size(DisplaySystemEnums::WindowID in_window_arg) const {
	return Size2i();
}

void DisplaySystemWeb::window_set_size(const Size2i in_size_arg, DisplaySystemEnums::WindowID in_window_arg) {
	orblit_js_display_desired_size_set(in_size_arg.x, in_size_arg.y);
}

Size2i DisplaySystemWeb::window_get_size(DisplaySystemEnums::WindowID in_window_arg) const {
	int size[2];
	orblit_js_display_window_size_get(size, size + 1);
	return Size2i(size[0], size[1]);
}

Size2i DisplaySystemWeb::window_get_size_with_decorations(DisplaySystemEnums::WindowID in_window_arg) const {
	return window_get_size(in_window_arg);
}

void DisplaySystemWeb::window_set_mode(DisplaySystemEnums::WindowMode in_mode, DisplaySystemEnums::WindowID in_window_arg) {
	if (window_mode == in_mode) {
		return;
	}

	switch (in_mode) {
		case DisplaySystemEnums::WINDOW_MODE_WINDOWED: {
			if (window_mode == DisplaySystemEnums::WINDOW_MODE_FULLSCREEN) {
				orblit_js_display_fullscreen_exit();
			}
			window_mode = DisplaySystemEnums::WINDOW_MODE_WINDOWED;
		} break;
		case DisplaySystemEnums::WINDOW_MODE_EXCLUSIVE_FULLSCREEN:
		case DisplaySystemEnums::WINDOW_MODE_FULLSCREEN: {
			int result = orblit_js_display_fullscreen_request();
			RETURN_IF_MSG(result, "The request was denied. Remember that enabling fullscreen is only possible from an input callback for the Web platform.");
		} break;
		case DisplaySystemEnums::WINDOW_MODE_MAXIMIZED:
		case DisplaySystemEnums::WINDOW_MODE_MINIMIZED:
			// DisplaySystemEnums::WindowMode MAXIMIZED and MINIMIZED are not supported in Web platform.
			break;
		default:
			break;
	}
}

DisplaySystemEnums::WindowMode DisplaySystemWeb::window_get_mode(DisplaySystemEnums::WindowID in_window_arg) const {
	return window_mode;
}

bool DisplaySystemWeb::window_is_maximize_allowed(DisplaySystemEnums::WindowID in_window_arg) const {
	return false;
}

void DisplaySystemWeb::window_set_flag(DisplaySystemEnums::WindowFlags p_flag, bool in_enabled, DisplaySystemEnums::WindowID in_window_arg) {
	// Not supported.
}

bool DisplaySystemWeb::window_get_flag(DisplaySystemEnums::WindowFlags p_flag, DisplaySystemEnums::WindowID in_window_arg) const {
	return false;
}

void DisplaySystemWeb::window_request_attention(DisplaySystemEnums::WindowID in_window_arg) {
	// Not supported.
}

void DisplaySystemWeb::window_move_to_foreground(DisplaySystemEnums::WindowID in_window_arg) {
	// Not supported.
}

bool DisplaySystemWeb::window_is_focused(DisplaySystemEnums::WindowID in_window_arg) const {
	return true;
}

bool DisplaySystemWeb::window_can_draw(DisplaySystemEnums::WindowID in_window_arg) const {
	return true;
}

bool DisplaySystemWeb::can_any_window_draw() const {
	return true;
}

DisplaySystemEnums::VSyncMode DisplaySystemWeb::window_get_vsync_mode(DisplaySystemEnums::WindowID in_vsync_mode) const {
	return DisplaySystemEnums::VSYNC_ENABLED;
}

void DisplaySystemWeb::process_events() {
	process_keys();
	Input::get_singleton()->flush_buffered_events();

	if (gamepad_count > 0) {
		if (orblit_js_input_gamepad_sample() == OK) {
			process_joypads();
		}
	}
}

void DisplaySystemWeb::process_keys() {
	for (int i = 0; i < key_event_pos; i++) {
		const DisplaySystemWeb::KeyEvent &ke = key_event_buffer[i];

		Ref<InputEventKey> ev;
		ev.instantiate();
		ev->set_pressed(ke.pressed);
		ev->set_echo(ke.echo);
		ev->set_keycode(ke.keycode);
		ev->set_physical_keycode(ke.physical_keycode);
		ev->set_key_label(ke.key_label);
		ev->set_unicode(ke.unicode);
		ev->set_location(ke.location);
		if (ke.raw) {
			dom2orblit_mod(ev, ke.mod, ke.keycode);
		}

		Input::get_singleton()->parse_input_event(ev);
	}
	key_event_pos = 0;
}

int DisplaySystemWeb::get_current_video_driver() const {
	return 1;
}

bool DisplaySystemWeb::get_swap_cancel_ok() {
	return swap_cancel_ok;
}

void DisplaySystemWeb::swap_buffers() {
#if defined(GLES3_ENABLED) && defined(PROXY_TO_PTHREAD_ENABLED)
	if (webgl_ctx) {
		emscripten_webgl_commit_frame();
	}
#endif
}
