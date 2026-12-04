/**************************************************************************/
/*  window.cpp                                                            */

#include "window.h"

STATIC_ASSERT_INCOMPLETE_TYPE(class, RenderingSystem);

#include "core/config/engine.h"
#include "core/config/project_settings.h"
#include "core/debugger/engine_debugger.h"
#include "core/input/input.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "core/os/os.h"
#include "scene/stage/stage.h"
#include "scene/theme/theme_db.h"
#include "scene/theme/theme_override_kinds.h"
#include "scene/theme/theme_owner.h"
#include "scene/ui/control.h"
#include "systems/display/accessibility_system.h"
#include "systems/display/display_system.h"
#include "systems/rendering/rendering_system.h"
#include "systems/rendering/rendering_system_enums.h"

// Editor integration.

int Window::root_layout_direction = 0;

void Window::set_root_layout_direction(int in_root_dir) {
	root_layout_direction = in_root_dir;
}

// Dynamic properties.

Window *Window::focused_window = nullptr;

// Nil when this window does not override the item.
Variant Window::_get_theme_override(Theme::DataType type, const StringName &item) const {
	switch (type) {
		case Theme::DATA_TYPE_ICON:
			return theme_override_or_nil(theme_icon_override, item);
		case Theme::DATA_TYPE_STYLEBOX:
			return theme_override_or_nil(theme_style_override, item);
		case Theme::DATA_TYPE_FONT:
			return theme_override_or_nil(theme_font_override, item);
		case Theme::DATA_TYPE_FONT_SIZE:
			return theme_override_or_nil(theme_font_size_override, item);
		case Theme::DATA_TYPE_COLOR:
			return theme_override_or_nil(theme_color_override, item);
		case Theme::DATA_TYPE_CONSTANT:
			return theme_override_or_nil(theme_constant_override, item);
		case Theme::DATA_TYPE_SOUND:
			return theme_override_or_nil(theme_sound_override, item);
		default:
			return Variant();
	}
}

bool Window::_set(const StringName &in_name_arg, const Variant &in_value) {
	ERR_MAIN_THREAD_GUARD_V(false);
	const String property = in_name_arg;
	const ThemeOverrideKind *kind = theme_override_kind_of_property(property);
	if (!kind) {
		return false;
	}

	const String item = property.get_slicec('/', 1);
	if (clears_theme_override(in_value)) {
		remove_theme_override_of_type(*this, kind->type, item);
	} else {
		add_theme_override_of_type(*this, kind->type, item, in_value);
	}
	return true;
}

bool Window::_get(const StringName &in_name_arg, Variant &out_ret) const {
	ERR_READ_THREAD_GUARD_V(false);
	const String property = in_name_arg;
	const ThemeOverrideKind *kind = theme_override_kind_of_property(property);
	if (!kind) {
		return false;
	}
	out_ret = _get_theme_override(kind->type, property.get_slicec('/', 1));
	return true;
}

void Window::_get_property_list(List<PropertyInfo> *in_list_arg) const {
	ERR_READ_THREAD_GUARD;
	const Ref<Theme> default_theme = ThemeDB::get_singleton()->get_default_theme();

	in_list_arg->push_back(PropertyInfo(Variant::NIL, GNAME("Theme Overrides", "theme_override_"), PROPERTY_HINT_NONE, "theme_override_", PROPERTY_USAGE_GROUP));

	// A window offers the items the default theme defines for its class.
	for (const ThemeOverrideKind &kind : THEME_OVERRIDE_KINDS) {
		List<StringName> items;
		default_theme->get_theme_item_list(kind.type, get_class_name(), &items);
		for (const StringName &item : items) {
			uint32_t usage = PROPERTY_USAGE_EDITOR | PROPERTY_USAGE_CHECKABLE;
			if (_get_theme_override(kind.type, item).get_type() != Variant::NIL) {
				usage |= PROPERTY_USAGE_STORAGE | PROPERTY_USAGE_CHECKED;
			}
			in_list_arg->push_back(PropertyInfo(kind.value_type, String(kind.folder) + "/" + item, kind.hint, kind.hint_string, usage));
		}
	}
}

void Window::_validate_property(PropertyInfo &in_property) const {
	if (in_property.name == "position") {
		// A centered window works its position out itself.
		if (initial_position != WINDOW_INITIAL_POSITION_ABSOLUTE) {
			in_property.usage = PROPERTY_USAGE_NONE;
		}
	} else if (in_property.name == "current_screen") {
		if (initial_position != WINDOW_INITIAL_POSITION_CENTER_OTHER_SCREEN) {
			in_property.usage = PROPERTY_USAGE_NONE;
		}
	} else if (in_property.name == "theme_type_variation") {
		if (Engine::get_singleton()->is_editor_hint()) {
			in_property.hint_string = theme_type_variation_hint(*this, get_theme());
		}
	} else if (in_property.name == "title") {
		in_property.hint = PROPERTY_HINT_PLACEHOLDER_TEXT;
		in_property.hint_string = default_title;
	}
}

//

Window *Window::get_from_id(DisplaySystemEnums::WindowID in_window_id) {
	if (in_window_id == DisplaySystemEnums::INVALID_WINDOW_ID) {
		return nullptr;
	}
	return ObjectRegistry::get_instance<Window>(DisplaySystem::get_singleton()->window_get_attached_instance_id(in_window_id));
}

void Window::set_title(const String &in_title) {
	ERR_MAIN_THREAD_GUARD;
	if (title == in_title) {
		return;
	}
	title = in_title;
	_update_displayed_title();

	emit_signal("title_changed");
}

void Window::set_default_title(const String &in_title) {
	ERR_MAIN_THREAD_GUARD;
	if (default_title == in_title) {
		return;
	}
	default_title = in_title;
	if (title.is_empty()) {
		_update_displayed_title();
	}
	notify_property_list_changed();
}

String Window::get_title() const {
	ERR_READ_THREAD_GUARD_V(String());
	return title;
}

String Window::get_displayed_title() const {
	ERR_READ_THREAD_GUARD_V(String());
	return displayed_title;
}

void Window::_settings_changed() {
	if (visible && initial_position != WINDOW_INITIAL_POSITION_ABSOLUTE && is_in_edited_scene_root()) {
		Size2 screen_size = Size2(GET_PROJECT_SETTING("display/window/size/viewport_width"), GET_PROJECT_SETTING("display/window/size/viewport_height"));
		position = (screen_size - size) / 2;
		if (embedder) {
			embedder->_sub_window_update(this);
		}
	}
}

void Window::set_initial_position(Window::WindowInitialPosition in_initial_position) {
	ERR_MAIN_THREAD_GUARD;

	initial_position = in_initial_position;
	_settings_changed();
	notify_property_list_changed();
}

Window::WindowInitialPosition Window::get_initial_position() const {
	ERR_READ_THREAD_GUARD_V(WINDOW_INITIAL_POSITION_ABSOLUTE);
	return initial_position;
}

void Window::set_current_screen(int in_screen) {
	ERR_MAIN_THREAD_GUARD;

	current_screen = in_screen;
	if (window_id == DisplaySystemEnums::INVALID_WINDOW_ID) {
		return;
	}
	DisplaySystem::get_singleton()->window_set_current_screen(in_screen, window_id);
}

int Window::get_current_screen() const {
	ERR_READ_THREAD_GUARD_V(0);

	if (window_id != DisplaySystemEnums::INVALID_WINDOW_ID) {
		current_screen = DisplaySystem::get_singleton()->window_get_current_screen(window_id);
	}
	return current_screen;
}

void Window::set_position(const Point2i &in_position) {
	ERR_MAIN_THREAD_GUARD;

	position = in_position;

	if (embedder) {
		embedder->_sub_window_update(this);

	} else if (window_id != DisplaySystemEnums::INVALID_WINDOW_ID) {
		DisplaySystem::get_singleton()->window_set_position(in_position, window_id);
	}
}

Point2i Window::get_position() const {
	ERR_READ_THREAD_GUARD_V(Point2i());

	return position;
}

void Window::move_to_center() {
	ERR_MAIN_THREAD_GUARD;
	RETURN_IF(!is_inside_stage());

	Rect2 parent_rect;

	if (is_embedded()) {
		parent_rect = get_embedder()->get_visible_rect();
	} else {
		int parent_screen = DisplaySystem::get_singleton()->window_get_current_screen(get_window_id());
		parent_rect = DisplaySystem::get_singleton()->screen_get_usable_rect(parent_screen);
	}

	if (parent_rect != Rect2()) {
		set_position(parent_rect.position + (parent_rect.size - get_size()) / 2);
	}
}

void Window::set_size(const Size2i &in_size_arg) {
	ERR_MAIN_THREAD_GUARD;
#if defined(ANDROID_ENABLED)
	if (!get_parent() && is_inside_stage()) {
		// Can't set root window size on Android.
		return;
	}
#endif

	size = in_size_arg;
	_update_window_size();
	_settings_changed();
}

Size2i Window::get_size() const {
	ERR_READ_THREAD_GUARD_V(Size2i());
	return size;
}

void Window::reset_size() {
	ERR_MAIN_THREAD_GUARD;
	set_size(Size2i());
}

// Only an embedded window draws its own border.
bool Window::_has_embedded_border() const {
	return visible && is_embedded() && !get_flag(Window::FLAG_BORDERLESS);
}

// The larger of both border styles, so the outline does not move when the focus changes.
Vector2 Window::_get_border_extent(Vector2 (StyleBox::*measure)() const) const {
	Vector2 extent;
	if (theme_cache.embedded_border.is_valid()) {
		extent = (theme_cache.embedded_border.ptr()->*measure)();
	}
	if (theme_cache.embedded_unfocused_border.is_valid()) {
		extent = extent.max((theme_cache.embedded_unfocused_border.ptr()->*measure)());
	}
	return extent;
}

Point2i Window::get_position_with_decorations() const {
	ERR_READ_THREAD_GUARD_V(Point2i());
	if (window_id != DisplaySystemEnums::INVALID_WINDOW_ID) {
		return DisplaySystem::get_singleton()->window_get_position_with_decorations(window_id);
	}
	if (!_has_embedded_border()) {
		return position;
	}
	return position - _get_border_extent(&StyleBox::get_offset);
}

Size2i Window::get_size_with_decorations() const {
	ERR_READ_THREAD_GUARD_V(Size2i());
	if (window_id != DisplaySystemEnums::INVALID_WINDOW_ID) {
		return DisplaySystem::get_singleton()->window_get_size_with_decorations(window_id);
	}
	if (!_has_embedded_border()) {
		return size;
	}
	return size + _get_border_extent(&StyleBox::get_minimum_size);
}

Size2i Window::_clamp_limit_size(const Size2i &in_limit_size) {
	// Force window limits to respect size limitations of rendering server.
	Size2i max_window_size = RS::get_singleton()->get_maximum_viewport_size();
	if (max_window_size != Size2i()) {
		return in_limit_size.clamp(Vector2i(), max_window_size);
	} else {
		return in_limit_size.maxi(0);
	}
}

void Window::_validate_limit_size() {
	// When max_size is invalid, max_size_used falls back to respect size limitations of rendering server.
	bool max_size_valid = (max_size.x > 0 || max_size.y > 0) && max_size.x >= min_size.x && max_size.y >= min_size.y;
	max_size_used = max_size_valid ? max_size : RS::get_singleton()->get_maximum_viewport_size();
}

void Window::set_max_size(const Size2i &in_max_size) {
	ERR_MAIN_THREAD_GUARD;
#if defined(ANDROID_ENABLED)
	if (!get_parent() && is_inside_stage()) {
		// Can't set root window size on Android.
		return;
	}
#endif
	Size2i max_size_clamped = _clamp_limit_size(in_max_size);
	if (max_size == max_size_clamped) {
		return;
	}
	max_size = max_size_clamped;

	_validate_limit_size();
	_update_window_size();
}

Size2i Window::get_max_size() const {
	ERR_READ_THREAD_GUARD_V(Size2i());
	return max_size;
}

void Window::set_min_size(const Size2i &in_min_size) {
	ERR_MAIN_THREAD_GUARD;
#if defined(ANDROID_ENABLED)
	if (!get_parent() && is_inside_stage()) {
		// Can't set root window size on Android.
		return;
	}
#endif
	Size2i min_size_clamped = _clamp_limit_size(in_min_size);
	if (min_size == min_size_clamped) {
		return;
	}
	min_size = min_size_clamped;

	_validate_limit_size();
	_update_window_size();
}

Size2i Window::get_min_size() const {
	ERR_READ_THREAD_GUARD_V(Size2i());
	return min_size;
}

void Window::set_mode(Mode in_mode) {
	ERR_MAIN_THREAD_GUARD;
	mode = in_mode;

	if (embedder) {
		embedder->_sub_window_update(this);

	} else if (window_id != DisplaySystemEnums::INVALID_WINDOW_ID) {
		DisplaySystem::get_singleton()->window_set_mode(DisplaySystemEnums::WindowMode(in_mode), window_id);
	}
}

Window::Mode Window::get_mode() const {
	ERR_READ_THREAD_GUARD_V(MODE_WINDOWED);
	if (window_id != DisplaySystemEnums::INVALID_WINDOW_ID) {
		mode = (Mode)DisplaySystem::get_singleton()->window_get_mode(window_id);
	}
	return mode;
}

void Window::set_fullscreen_shortcut_enabled(bool in_enabled) {
	fullscreen_shortcut_enabled = in_enabled;
}

bool Window::is_fullscreen_shortcut_enabled() const {
	return fullscreen_shortcut_enabled;
}

void Window::set_flag(Flags p_flag, bool in_enabled) {
	ERR_MAIN_THREAD_GUARD;
	RETURN_IF_BAD_INDEX(p_flag, FLAG_MAX);
	if (get_flag(p_flag) == in_enabled) {
		// Some platforms restyle the window on every set, even when nothing changes.
		return;
	}
	flags[p_flag] = in_enabled;

	if (p_flag == FLAG_TRANSPARENT) {
		set_transparent_background(in_enabled);
	}

	if (embedder) {
		embedder->_sub_window_update(this);
	} else if (window_id != DisplaySystemEnums::INVALID_WINDOW_ID) {
		if (!is_in_edited_scene_root()) {
			DisplaySystem::get_singleton()->window_set_flag(DisplaySystemEnums::WindowFlags(p_flag), in_enabled, window_id);
		}
	}
}

bool Window::get_flag(Flags p_flag) const {
	ERR_READ_THREAD_GUARD_V(false);
	RETURN_VALUE_IF_BAD_INDEX(p_flag, FLAG_MAX, false);
	if (window_id != DisplaySystemEnums::INVALID_WINDOW_ID) {
		if (!is_in_edited_scene_root()) {
			flags[p_flag] = DisplaySystem::get_singleton()->window_get_flag(DisplaySystemEnums::WindowFlags(p_flag), window_id);
		}
	}
	return flags[p_flag];
}

bool Window::is_popup() const {
	return (get_flag(Window::FLAG_POPUP) && get_flag(Window::FLAG_NO_FOCUS)) || get_flag(Window::FLAG_MOUSE_PASSTHROUGH);
}

void Window::set_hdr_output_requested(bool in_requested) {
	ERR_MAIN_THREAD_GUARD;

	hdr_output_requested = in_requested;

	if (window_id != DisplaySystemEnums::INVALID_WINDOW_ID) {
		DisplaySystem::get_singleton()->window_request_hdr_output(hdr_output_requested, window_id);
	}

	_update_viewport_for_hdr_output();
}

bool Window::is_hdr_output_requested() const {
	ERR_READ_THREAD_GUARD_V(false);

	if (window_id != DisplaySystemEnums::INVALID_WINDOW_ID) {
		hdr_output_requested = DisplaySystem::get_singleton()->window_is_hdr_output_requested(window_id);
	}

	return hdr_output_requested;
}

float Window::get_output_max_linear_value() const {
	ERR_READ_THREAD_GUARD_V(1.0f);

	if (window_id != DisplaySystemEnums::INVALID_WINDOW_ID) {
		return DisplaySystem::get_singleton()->window_get_output_max_linear_value(window_id);
	}

	return 1.0f;
}

bool Window::is_maximize_allowed() const {
	ERR_READ_THREAD_GUARD_V(false);
	if (window_id != DisplaySystemEnums::INVALID_WINDOW_ID) {
		return DisplaySystem::get_singleton()->window_is_maximize_allowed(window_id);
	}
	return true;
}

void Window::request_attention() {
	ERR_MAIN_THREAD_GUARD;
	if (window_id != DisplaySystemEnums::INVALID_WINDOW_ID) {
		DisplaySystem::get_singleton()->window_request_attention(window_id);
	}
}

void Window::set_taskbar_progress_value(float in_value) {
	ERR_MAIN_THREAD_GUARD;
	if (window_id != DisplaySystemEnums::INVALID_WINDOW_ID) {
		DisplaySystem::get_singleton()->window_set_taskbar_progress_value(in_value, window_id);
	}
}

void Window::set_taskbar_progress_state(DisplaySystemEnums::ProgressState in_state_arg) {
	ERR_MAIN_THREAD_GUARD;
	if (window_id != DisplaySystemEnums::INVALID_WINDOW_ID) {
		DisplaySystem::get_singleton()->window_set_taskbar_progress_state(in_state_arg);
	}
}

bool Window::can_draw() const {
	ERR_READ_THREAD_GUARD_V(false);
	if (!is_inside_stage()) {
		return false;
	}
	if (window_id != DisplaySystemEnums::INVALID_WINDOW_ID) {
		return DisplaySystem::get_singleton()->window_can_draw(window_id);
	}

	return visible;
}

void Window::set_ime_active(bool in_active) {
	ERR_MAIN_THREAD_GUARD;
	if (window_id != DisplaySystemEnums::INVALID_WINDOW_ID) {
		DisplaySystem::get_singleton()->window_set_ime_active(in_active, window_id);
	}
}

void Window::set_ime_position(const Point2i &in_pos_arg) {
	ERR_MAIN_THREAD_GUARD;
	if (window_id != DisplaySystemEnums::INVALID_WINDOW_ID) {
		DisplaySystem::get_singleton()->window_set_ime_position(in_pos_arg, window_id);
	}
}

void Window::set_ime_rect(const Rect2i &in_rect_arg) {
	ERR_MAIN_THREAD_GUARD;
	if (window_id != DisplaySystemEnums::INVALID_WINDOW_ID) {
		DisplaySystem::get_singleton()->window_set_ime_rect(in_rect_arg, window_id);
	}
}

bool Window::is_embedded() const {
	ERR_READ_THREAD_GUARD_V(false);
	return get_embedder() != nullptr;
}

bool Window::is_in_edited_scene_root() const {
	ERR_READ_THREAD_GUARD_V(false);
#ifdef TOOLS_ENABLED
	return is_part_of_edited_scene();
#else
	return false;
#endif
}

// The flags as the bit set a new native window is created with.
uint32_t Window::_get_flag_bits() const {
	uint32_t bits = 0;
	for (int i = 0; i < FLAG_MAX; i++) {
		if (flags[i]) {
			bits |= 1 << i;
		}
	}
	return bits;
}

// Where a new native window goes. A centered window is centered on the screen its setting names.
Rect2i Window::_get_initial_rect() const {
	int screen = 0;
	switch (initial_position) {
		case WINDOW_INITIAL_POSITION_ABSOLUTE:
			return Rect2i(position, size);
		case WINDOW_INITIAL_POSITION_CENTER_PRIMARY_SCREEN:
			screen = DisplaySystemEnums::SCREEN_PRIMARY;
			break;
		case WINDOW_INITIAL_POSITION_CENTER_MAIN_WINDOW_SCREEN:
			screen = DisplaySystemEnums::SCREEN_OF_MAIN_WINDOW;
			break;
		case WINDOW_INITIAL_POSITION_CENTER_OTHER_SCREEN:
			screen = current_screen;
			break;
		case WINDOW_INITIAL_POSITION_CENTER_SCREEN_WITH_MOUSE_FOCUS:
			screen = DisplaySystemEnums::SCREEN_WITH_MOUSE_FOCUS;
			break;
		case WINDOW_INITIAL_POSITION_CENTER_SCREEN_WITH_KEYBOARD_FOCUS:
			screen = DisplaySystemEnums::SCREEN_WITH_KEYBOARD_FOCUS;
			break;
		default:
			return Rect2i();
	}
	const DisplaySystem *display = DisplaySystem::get_singleton();
	return Rect2i(display->screen_get_position(screen) + (display->screen_get_size(screen) - size) / 2, size);
}

// Gives a new native window everything but its size and callbacks.
void Window::_send_state_to_native_window() {
	DisplaySystem *display = DisplaySystem::get_singleton();
	// The limits in use are sent once the size is worked out.
	display->window_set_max_size(Size2i(), window_id);
	display->window_set_min_size(Size2i(), window_id);
	display->window_set_mouse_passthrough(mpath, window_id);
	display->window_set_title(displayed_title, window_id);
	display->window_attach_instance_id(get_instance_id(), window_id);
	display->window_request_hdr_output(hdr_output_requested, window_id);
	AccessibilitySystem::get_singleton()->set_window_callbacks(window_id, member_callable(this, &Window::_accessibility_activate), member_callable(this, &Window::_accessibility_deactivate));
}

void Window::_make_window() {
	RETURN_IF(window_id != DisplaySystemEnums::INVALID_WINDOW_ID);

	if (transient && transient_to_focused) {
		_make_transient();
	}

	DisplaySystem *display = DisplaySystem::get_singleton();
	const DisplaySystemEnums::VSyncMode vsync = display->window_get_vsync_mode(DisplaySystemEnums::MAIN_WINDOW_ID);
	const bool blocks_parent = is_in_edited_scene_root() ? false : exclusive;
	const DisplaySystemEnums::WindowID parent_id = transient_parent ? transient_parent->window_id : DisplaySystemEnums::INVALID_WINDOW_ID;
	window_id = display->create_sub_window(DisplaySystemEnums::WindowMode(mode), vsync, _get_flag_bits(), _get_initial_rect(), blocks_parent, parent_id);
	RETURN_IF(window_id == DisplaySystemEnums::INVALID_WINDOW_ID);

	_send_state_to_native_window();
	_update_window_size();

	// Native children are linked to the transient parent of this window.
	if (transient_parent) {
		for (const Window *child : transient_children) {
			if (child->window_id != DisplaySystemEnums::INVALID_WINDOW_ID) {
				display->window_set_transient(child->window_id, transient_parent->window_id);
			}
		}
	}

	_update_window_callbacks();

	RS::get_singleton()->viewport_set_update_mode(get_viewport_rid(), RenderingSystemEnums::VIEWPORT_UPDATE_WHEN_VISIBLE);
	display->show_window(window_id);
}

void Window::_update_from_window() {
	RETURN_IF(window_id == DisplaySystemEnums::INVALID_WINDOW_ID);
	mode = (Mode)DisplaySystem::get_singleton()->window_get_mode(window_id);
	for (int i = 0; i < FLAG_MAX; i++) {
		flags[i] = DisplaySystem::get_singleton()->window_get_flag(DisplaySystemEnums::WindowFlags(i), window_id);
	}
}

// The display must not keep a window tied to one that is going away.
void Window::_unlink_native_transients() {
	DisplaySystem *display = DisplaySystem::get_singleton();
	if (transient_parent && transient_parent->window_id != DisplaySystemEnums::INVALID_WINDOW_ID) {
		display->window_set_transient(window_id, DisplaySystemEnums::INVALID_WINDOW_ID);
	}
	for (const Window *child : transient_children) {
		if (child->window_id != DisplaySystemEnums::INVALID_WINDOW_ID) {
			display->window_set_transient(child->window_id, DisplaySystemEnums::INVALID_WINDOW_ID);
		}
	}
}

void Window::_clear_window() {
	RETURN_IF(window_id == DisplaySystemEnums::INVALID_WINDOW_ID);
	DisplaySystem *display = DisplaySystem::get_singleton();
	const bool had_focus = has_focus();

	if (display->has_feature(DisplaySystemEnums::FEATURE_SELF_FITTING_WINDOWS)) {
		// Such a window reports scaled pixels, so its last rect is stored unscaled.
		const float scale = display->window_get_scale(window_id);
		const Size2i unscaled_size = Size2i(size.width / scale, size.height / scale);
		const Size2i unscaled_position = Size2i(position.x / scale, position.y / scale);
		_rect_changed_callback(Rect2i(unscaled_position, unscaled_size));
	}

	_unlink_native_transients();
	_update_from_window();

	display->delete_sub_window(window_id);
	window_id = DisplaySystemEnums::INVALID_WINDOW_ID;

	// A closed window hands its focus back.
	if (had_focus && transient_parent) {
		transient_parent->grab_focus();
	}

	_update_viewport_size();
	RS::get_singleton()->viewport_set_update_mode(get_viewport_rid(), RenderingSystemEnums::VIEWPORT_UPDATE_DISABLED);

	if (transient && transient_to_focused) {
		_clear_transient();
	}
}

void Window::_rect_changed_callback(const Rect2i &in_callback) {
	//we must always accept this as the truth
	if (size == in_callback.size && position == in_callback.position) {
		return;
	}

	if (position != in_callback.position) {
		position = in_callback.position;
		_propagate_window_notification(this, NOTIFICATION_WM_POSITION_CHANGED);
	}

	if (size != in_callback.size) {
		size = in_callback.size;
		_update_viewport_size();
	}
	if (window_id != DisplaySystemEnums::INVALID_WINDOW_ID && !DisplaySystem::get_singleton()->has_feature(DisplaySystemEnums::FEATURE_SELF_FITTING_WINDOWS)) {
		Vector2 sz_out = DisplaySystem::get_singleton()->window_get_size_with_decorations(window_id);
		Vector2 pos_out = DisplaySystem::get_singleton()->window_get_position_with_decorations(window_id);
		Vector2 sz_in = DisplaySystem::get_singleton()->window_get_size(window_id);
		Vector2 pos_in = DisplaySystem::get_singleton()->window_get_position(window_id);
		AccessibilitySystem::get_singleton()->set_window_rect(window_id, Rect2(pos_out, sz_out), Rect2(pos_in, sz_in));
	}
	queue_accessibility_update();
}

void Window::_propagate_window_notification(Entity *in_node_arg, int in_notification) {
	in_node_arg->notification(in_notification);
	for (int i = 0; i < in_node_arg->get_child_count(); i++) {
		Entity *child = in_node_arg->get_child(i);
		Window *window = Object::cast_to<Window>(child);
		if (window) {
			continue;
		}
		_propagate_window_notification(child, in_notification);
	}
}

// Tells this window's content, then its listeners.
void Window::_announce_window_event(int notification_id, const StringName &signal) {
	_propagate_window_notification(this, notification_id);
	emit_signal(signal);
}

// The root remembers which window the mouse is over, so only one is hovered at a time.
void Window::_handle_mouse_enter() {
	if (!is_inside_stage()) {
		return;
	}
	Window *root = get_stage()->get_root();
	if (mouse_in_window && root->gui.windowmanager_window_over == this) {
		return;
	}
	if (root->gui.windowmanager_window_over) {
#ifdef DEV_ENABLED
		PRINT_WARNING_ONCE("Entering a window while a window is hovered should never happen in DisplaySystem.");
#endif // DEV_ENABLED
		root->gui.windowmanager_window_over->_event_callback(DisplaySystemEnums::WINDOW_EVENT_MOUSE_EXIT);
	}
	_propagate_window_notification(this, NOTIFICATION_WM_MOUSE_ENTER);
	root->gui.windowmanager_window_over = this;
	mouse_in_window = true;

	DisplaySystem *display = DisplaySystem::get_singleton();
	if (display->has_feature(DisplaySystemEnums::FEATURE_CURSOR_SHAPE)) {
		// The window left behind may have set another shape.
		display->cursor_set_shape(DisplaySystemEnums::CURSOR_ARROW);
	}
}

void Window::_handle_mouse_exit() {
	if (!is_inside_stage()) {
		return;
	}
	// Buffered input has to arrive before the window event that follows it.
	Input::get_singleton()->flush_buffered_events();

	Window *root = get_stage()->get_root();
	if (!root->gui.windowmanager_window_over) {
#ifdef DEV_ENABLED
		PRINT_WARNING_ONCE("Exiting a window while no window is hovered should never happen in DisplaySystem.");
#endif // DEV_ENABLED
		return;
	}
	mouse_in_window = false;
	root->gui.windowmanager_window_over->_mouse_leave_viewport();
	root->gui.windowmanager_window_over = nullptr;
	_propagate_window_notification(this, NOTIFICATION_WM_MOUSE_EXIT);
}

// A screen reader has to land in the window that takes input.
void Window::_focus_deepest_exclusive_child() {
	if (!exclusive_child) {
		return;
	}
	Window *deepest = exclusive_child;
	while (deepest->exclusive_child) {
		deepest = deepest->exclusive_child;
	}
	deepest->grab_focus();
}

void Window::_handle_focus_in() {
	focused = true;
	focused_window = this;
	_announce_window_event(NOTIFICATION_WM_WINDOW_FOCUS_IN, SCENE_NAME(focus_entered));
	if (get_stage() && get_stage()->is_accessibility_enabled()) {
		_focus_deepest_exclusive_child();
	}
}

void Window::_handle_focus_out() {
	_drop_focus();
	_announce_window_event(NOTIFICATION_WM_WINDOW_FOCUS_OUT, SCENE_NAME(focus_exited));
}

void Window::_event_callback(DisplaySystemEnums::WindowEvent in_event) {
	switch (in_event) {
		case DisplaySystemEnums::WINDOW_EVENT_MOUSE_ENTER:
			_handle_mouse_enter();
			break;
		case DisplaySystemEnums::WINDOW_EVENT_MOUSE_EXIT:
			_handle_mouse_exit();
			break;
		case DisplaySystemEnums::WINDOW_EVENT_FOCUS_IN:
			_handle_focus_in();
			break;
		case DisplaySystemEnums::WINDOW_EVENT_FOCUS_OUT:
			_handle_focus_out();
			break;
		case DisplaySystemEnums::WINDOW_EVENT_CLOSE_REQUEST:
			// An exclusive child takes all input until it closes.
			if (!exclusive_child) {
				_announce_window_event(NOTIFICATION_WM_CLOSE_REQUEST, CACHED_NAME("close_requested"));
			}
			break;
		case DisplaySystemEnums::WINDOW_EVENT_GO_BACK_REQUEST:
			_announce_window_event(NOTIFICATION_WM_GO_BACK_REQUEST, CACHED_NAME("go_back_requested"));
			break;
		case DisplaySystemEnums::WINDOW_EVENT_DPI_CHANGE:
			_update_viewport_size();
			_announce_window_event(NOTIFICATION_WM_DPI_CHANGE, CACHED_NAME("dpi_changed"));
			break;
		case DisplaySystemEnums::WINDOW_EVENT_TITLEBAR_CHANGE:
			emit_signal(CACHED_NAME("titlebar_changed"));
			break;
		case DisplaySystemEnums::WINDOW_EVENT_FORCE_CLOSE:
			hide();
			break;
		case DisplaySystemEnums::WINDOW_EVENT_OUTPUT_MAX_LINEAR_VALUE_CHANGED:
			_propagate_window_notification(this, NOTIFICATION_WM_OUTPUT_MAX_LINEAR_VALUE_CHANGED);
			emit_signal(CACHED_NAME("output_max_linear_value_changed"), get_output_max_linear_value());
			break;
	}
}

void Window::update_mouse_cursor_state() {
	ERR_MAIN_THREAD_GUARD;
	// The viewport picks the hovered control and the cursor shape while it handles motion.
	// A motion event of its own applies a tree change without waiting for the mouse to move.
	const Vector2 mouse = get_mouse_position();
	Ref<InputEventMouseMotion> motion;
	motion.instantiate();
	motion->set_position(mouse);
	motion->set_global_position(get_global_canvas_transform().affine_inverse().xform(mouse));
	motion->set_device(InputEvent::DEVICE_ID_INTERNAL);
	push_input(motion, true);
}

void Window::show() {
	ERR_MAIN_THREAD_GUARD;
	set_visible(true);
}

void Window::hide() {
	ERR_MAIN_THREAD_GUARD;
	set_visible(false);
}

void Window::_accessibility_activate() {
	_accessibility_notify_enter(this);
	if (!get_embedder()) {
		AccessibilitySystem::get_singleton()->window_activation_completed(get_window_id());
	}
}

void Window::_accessibility_deactivate() {
	_accessibility_notify_exit(this);
	if (!get_embedder()) {
		AccessibilitySystem::get_singleton()->window_deactivation_completed(get_window_id());
	}
}

void Window::_accessibility_notify_enter(Entity *in_node_arg) {
	in_node_arg->queue_accessibility_update();

	if (in_node_arg != this) {
		const Window *window = Object::cast_to<Window>(in_node_arg);
		if (window) {
			return;
		}
	}

	for (int i = 0; i < in_node_arg->get_child_count(); i++) {
		_accessibility_notify_enter(in_node_arg->get_child(i));
	}
}

void Window::_accessibility_notify_exit(Entity *in_node_arg) {
	in_node_arg->notification(Entity::NOTIFICATION_ACCESSIBILITY_INVALIDATE);

	if (in_node_arg != this) {
		const Window *window = Object::cast_to<Window>(in_node_arg);
		if (window) {
			return;
		}
	}

	for (int i = 0; i < in_node_arg->get_child_count(); i++) {
		_accessibility_notify_exit(in_node_arg->get_child(i));
	}
}

// The space an embedded window is centered in. The edited scene root uses the project's size.
Size2 Window::_get_embedder_area() const {
	if (is_in_edited_scene_root()) {
		return Size2(GET_PROJECT_SETTING_CACHED(real_t, "display/window/size/viewport_width"), GET_PROJECT_SETTING_CACHED(real_t, "display/window/size/viewport_height"));
	}
	return embedder->get_visible_rect().size;
}

// Starts drawing inside the embedding viewport.
void Window::_join_embedder() {
	if (initial_position != WINDOW_INITIAL_POSITION_ABSOLUTE) {
		position = (_get_embedder_area() - size) / 2;
	}
	embedder->_sub_window_register(this);
	RS::get_singleton()->viewport_set_update_mode(get_viewport_rid(), RenderingSystemEnums::VIEWPORT_UPDATE_WHEN_PARENT_VISIBLE);
}

void Window::_leave_embedder() {
	embedder->_sub_window_remove(this);
	embedder = nullptr;
	RS::get_singleton()->viewport_set_update_mode(get_viewport_rid(), RenderingSystemEnums::VIEWPORT_UPDATE_DISABLED);
}

// An embedded window renders with the HDR setting of the window that contains it.
void Window::_copy_embedder_hdr_output() {
	const Window *containing = embedder->get_window();
	if (containing) {
		hdr_output_requested = containing->is_hdr_output_requested();
		_update_viewport_for_hdr_output();
	}
}

void Window::_report_shown_to_screen_reader(bool is_native) {
	if (!get_stage() || !get_stage()->is_accessibility_supported()) {
		return;
	}
	get_stage()->_accessibility_force_update();
	_accessibility_notify_enter(this);
	if (is_native) {
		AccessibilitySystem::get_singleton()->window_activation_completed(get_window_id());
	}
}

void Window::_report_hidden_to_screen_reader(bool is_native) {
	if (!get_stage() || !get_stage()->is_accessibility_supported()) {
		return;
	}
	_accessibility_notify_exit(this);
	if (is_native) {
		AccessibilitySystem::get_singleton()->window_deactivation_completed(get_window_id());
	}
}

// Whatever holds this window has to describe itself again.
void Window::_queue_holder_accessibility_updates() {
	if (get_parent()) {
		get_parent()->queue_accessibility_update();
	}
	if (embedder) {
		embedder->queue_accessibility_update();
	}
}

void Window::_announce_visibility() {
	notification(NOTIFICATION_VISIBILITY_CHANGED);
	emit_signal(SCENE_NAME(visibility_changed));
}

// A native window exists only while it is shown.
void Window::_sync_native_window(bool is_shown) {
	if (!is_shown && window_id != DisplaySystemEnums::INVALID_WINDOW_ID) {
		_clear_window();
	}
	if (is_shown && window_id == DisplaySystemEnums::INVALID_WINDOW_ID) {
		_make_window();
	}
}

void Window::_sync_embedding(Viewport *host) {
	if (visible) {
		embedder = host;
		_join_embedder();
		_copy_embedder_hdr_output();
	} else {
		_leave_embedder();
	}
	_update_window_size();
}

void Window::_drop_focus() {
	focused = false;
	if (focused_window == this) {
		focused_window = nullptr;
	}
}

void Window::set_visible(bool in_visible) {
	ERR_MAIN_THREAD_GUARD;
	if (visible == in_visible) {
		return;
	}
	if (!is_inside_stage()) {
		visible = in_visible;
		return;
	}
	RETURN_IF_NULL_MSG(get_parent(), "Can't change visibility of main window.");

	visible = in_visible;
	// The window is sized below, so a queued resize is dropped.
	updating_child_controls = false;

	// Hiding leaves what was joined, even if another viewport would embed the window now.
	Viewport *host = visible ? get_embedder() : embedder;
	if (host) {
		_sync_embedding(host);
	} else {
		_sync_native_window(in_visible);
	}

	if (visible) {
		_report_shown_to_screen_reader(!host);
	} else {
		_report_hidden_to_screen_reader(!host);
		_drop_focus();
	}
	_queue_holder_accessibility_updates();
	_announce_visibility();

	RS::get_singleton()->viewport_set_active(get_viewport_rid(), visible);

	if (transient_parent) {
		_set_transient_exclusive_child(true);
	}
}

void Window::_clear_transient() {
	if (transient_parent) {
		if (transient_parent->window_id != DisplaySystemEnums::INVALID_WINDOW_ID && window_id != DisplaySystemEnums::INVALID_WINDOW_ID) {
			DisplaySystem::get_singleton()->window_set_transient(window_id, DisplaySystemEnums::INVALID_WINDOW_ID);
		}
		transient_parent->transient_children.erase(this);
		if (transient_parent->exclusive_child == this) {
			transient_parent->exclusive_child = nullptr;
		}
		transient_parent = nullptr;
	}
}

// The nearest window above this one in the tree.
Window *Window::_find_ancestor_window() const {
	for (Viewport *host_viewport = get_parent()->get_viewport(); host_viewport; host_viewport = _get_outer_viewport(host_viewport)) {
		Window *window = Object::cast_to<Window>(host_viewport);
		if (window) {
			return window;
		}
	}
	return nullptr;
}

void Window::_make_transient() {
	// The main window has nothing to be transient for.
	if (!get_parent()) {
		return;
	}

	Window *window = nullptr;
	if (!is_embedded() && transient_to_focused) {
		const DisplaySystemEnums::WindowID focused_id = DisplaySystem::get_singleton()->get_focused_window();
		if (focused_id != DisplaySystemEnums::INVALID_WINDOW_ID) {
			window = Window::get_from_id(focused_id);
		}
	}
	if (!window) {
		window = _find_ancestor_window();
	}
	RETURN_IF_NULL(window);

	transient_parent = window;
	window->transient_children.insert(this);
	_set_transient_exclusive_child();

	if (transient_parent->window_id != DisplaySystemEnums::INVALID_WINDOW_ID && window_id != DisplaySystemEnums::INVALID_WINDOW_ID) {
		DisplaySystem::get_singleton()->window_set_transient(window_id, transient_parent->window_id);
	}
}

void Window::_set_transient_exclusive_child(bool in_clear_invalid) {
	if (exclusive && visible && is_inside_stage()) {
		if (is_in_edited_scene_root()) {
			return;
		}
		Window *&current = transient_parent->exclusive_child;
		if (current && current != this) {
			PRINT_ERROR(vformat("Attempting to make child window exclusive, but the parent window already has another exclusive child. This window: %s, parent window: %s, current exclusive child window: %s", get_description(), transient_parent->get_description(), current->get_description()));
		}
		current = this;
	} else if (in_clear_invalid && transient_parent->exclusive_child == this) {
		transient_parent->exclusive_child = nullptr;
	}
}

void Window::set_transient(bool in_transient) {
	ERR_MAIN_THREAD_GUARD;
	if (transient == in_transient) {
		return;
	}

	transient = in_transient;

	if (!is_inside_stage()) {
		return;
	}

	if (transient) {
		if (!transient_to_focused) {
			_make_transient();
		}
	} else {
		_clear_transient();
	}
}

bool Window::is_transient() const {
	return transient;
}

void Window::set_transient_to_focused(bool in_transient_to_focused) {
	ERR_MAIN_THREAD_GUARD;
	if (transient_to_focused == in_transient_to_focused) {
		return;
	}

	transient_to_focused = in_transient_to_focused;
}

bool Window::is_transient_to_focused() const {
	ERR_READ_THREAD_GUARD_V(false);
	return transient_to_focused;
}

void Window::set_exclusive(bool in_exclusive) {
	ERR_MAIN_THREAD_GUARD;
	if (exclusive == in_exclusive) {
		return;
	}

	exclusive = in_exclusive;

	if (!embedder && window_id != DisplaySystemEnums::INVALID_WINDOW_ID) {
		if (is_in_edited_scene_root()) {
			DisplaySystem::get_singleton()->window_set_exclusive(window_id, false);
		} else {
			DisplaySystem::get_singleton()->window_set_exclusive(window_id, exclusive);
		}
	}

	if (transient_parent) {
		_set_transient_exclusive_child(true);
	}
}

bool Window::is_exclusive() const {
	ERR_READ_THREAD_GUARD_V(false);
	return exclusive;
}

bool Window::is_visible() const {
	ERR_READ_THREAD_GUARD_V(false);
	return visible;
}

Size2i Window::_clamp_window_size(const Size2i &in_size_arg) {
	Size2i window_size_clamped = in_size_arg;
	Size2 minsize = get_clamped_minimum_size();
	window_size_clamped = window_size_clamped.max(minsize);

	if (max_size_used != Size2i()) {
		window_size_clamped = window_size_clamped.min(max_size_used);
	}

	return window_size_clamped;
}

void Window::_apply_native_window_size(const Size2i &min_size_limit, bool limits_crossed) {
	DisplaySystem *display = DisplaySystem::get_singleton();
	// The editor owns the size of a main window embedded in it.
	if (window_id == DisplaySystemEnums::MAIN_WINDOW_ID && Engine::get_singleton()->is_embedded_in_editor()) {
		size = display->window_get_size(window_id);
		return;
	}
	if (limits_crossed && wrap_controls) {
		// Setting a maximum below the old minimum is an error, so the minimum goes first.
		display->window_set_min_size(Size2i(), window_id);
	}
	display->window_set_max_size(max_size_used, window_id);
	display->window_set_min_size(min_size_limit, window_id);
	display->window_set_size(size, window_id);
}

void Window::_update_window_size() {
	Size2i size_limit = get_clamped_minimum_size();
	if (!embedder && window_id != DisplaySystemEnums::INVALID_WINDOW_ID && keep_title_visible) {
		size_limit = size_limit.max(DisplaySystem::get_singleton()->window_get_title_size(displayed_title, window_id));
	}
	size = size.max(size_limit);

	// The maximum wins over the minimum.
	bool limits_crossed = false;
	if (max_size_used != Size2i()) {
		size = size.min(max_size_used);
		limits_crossed = size_limit.x > max_size_used.x || size_limit.y > max_size_used.y;
		size_limit = size_limit.min(max_size_used);
	}

	if (embedder) {
		size = size.maxi(1);
		embedder->_sub_window_update(this);
	} else if (window_id != DisplaySystemEnums::INVALID_WINDOW_ID) {
		_apply_native_window_size(size_limit, limits_crossed);
	}

	_update_viewport_size();
}

// The part of the content the window shows and the area it covers, when both keep their shape.
struct AspectFit {
	Size2 content;
	Size2 screen;
};

static AspectFit fit_content_aspect(Window::ContentScaleAspect aspect, const Size2 &desired, const Size2 &window) {
	const float content_aspect = desired.aspect();
	const float window_aspect = window.aspect();
	if (aspect == Window::CONTENT_SCALE_ASPECT_IGNORE || Math::is_equal_approx(content_aspect, window_aspect)) {
		return { desired, window };
	}

	const bool window_is_wider = content_aspect < window_aspect;
	const Window::ContentScaleAspect kept_side = window_is_wider ? Window::CONTENT_SCALE_ASPECT_KEEP_HEIGHT : Window::CONTENT_SCALE_ASPECT_KEEP_WIDTH;
	if (aspect == kept_side || aspect == Window::CONTENT_SCALE_ASPECT_EXPAND) {
		// The content grows along the longer side and fills the window.
		Size2 content = desired;
		if (window_is_wider) {
			content.x = desired.y * window_aspect;
		} else {
			content.y = desired.x / window_aspect;
		}
		return { content, window };
	}

	// Black bars fill the rest of the longer side.
	Size2 screen = window;
	if (window_is_wider) {
		screen.x = window.y * content_aspect;
	} else {
		screen.y = window.x / content_aspect;
	}
	return { desired, screen };
}

// The largest whole multiple of the content that fits the screen area, and at least one.
static Size2 snap_to_whole_scale(const Size2 &screen, const Size2 &content) {
	const Size2i scale = (screen / content).floor();
	return content * MAX(MIN(scale.x, scale.y), 1);
}

Window::ContentLayout Window::_get_content_layout() const {
	ContentLayout layout;
	layout.screen_rect = Rect2i(Point2i(), size);
	if (content_scale_mode == CONTENT_SCALE_MODE_DISABLED || content_scale_size.x == 0 || content_scale_size.y == 0) {
		layout.render_size = size;
		layout.override_size = Size2(size) / content_scale_factor;
		return layout;
	}

	AspectFit fit = fit_content_aspect(content_scale_aspect, content_scale_size, size);
	fit.screen = fit.screen.floor();
	fit.content = fit.content.floor();
	if (content_scale_stretch == CONTENT_SCALE_STRETCH_INTEGER) {
		fit.screen = snap_to_whole_scale(fit.screen, fit.content);
	}

	// The content is centered. Whole margins keep its pixels aligned.
	const Size2 margin = ((Size2(size) - fit.screen) / 2.0).round().max(Size2());
	layout.screen_rect = Rect2(margin, fit.screen);
	layout.window_transform.translate_local(margin);
	if (content_scale_mode == CONTENT_SCALE_MODE_CANVAS_ITEMS) {
		layout.render_size = fit.screen;
		layout.override_size = fit.content / content_scale_factor;
		return layout;
	}

	// Viewport mode renders at the content's size and stretches the image.
	layout.render_size = (fit.content / content_scale_factor).floor();
	if (layout.render_size.x != 0 && layout.render_size.y != 0) {
		Transform2D stretch;
		stretch.scale(Vector2(layout.screen_rect.size) / Vector2(layout.render_size));
		layout.window_transform *= stretch;
	}
	return layout;
}

// An embedded window renders at the pixel density of the viewport that shows it.
void Window::_apply_embedder_oversampling(const Size2i &render_size) {
	const Size2 embedder_scale = embedder->stretch_transform.get_scale();
	const float scale = MIN(embedder_scale.width, embedder_scale.height);
	Viewport::set_oversampling_override(scale);
	const Size2 pixels = Size2(render_size.width * scale, render_size.height * scale).ceil();
	RS::get_singleton()->viewport_set_global_canvas_transform(get_viewport_rid(), global_canvas_transform * scale * content_scale_factor);
	RS::get_singleton()->viewport_set_size(get_viewport_rid(), pixels.width, pixels.height, 1);
	embedder->_sub_window_update(this);
}

void Window::_update_viewport_size() {
#ifndef XR_DISABLED
	// The headset decides the render size, so content scaling and the size change are skipped.
	// The desktop mirror still has to follow the window.
	if (is_using_xr()) {
		if (window_id != DisplaySystemEnums::INVALID_WINDOW_ID) {
			RenderingSystem::get_singleton()->viewport_attach_to_screen(get_viewport_rid(), Rect2i(Point2i(), size), window_id);
		}
		return;
	}
#endif // XR_DISABLED

	// A fraction would make whole number stretching wobble, and zero would show nothing.
	if (content_scale_stretch == CONTENT_SCALE_STRETCH_INTEGER) {
		content_scale_factor = MAX(real_t(1), Math::floor(content_scale_factor));
	}

	const ContentLayout layout = _get_content_layout();
	window_transform = layout.window_transform;
	const bool allocate = is_inside_stage() && visible && (window_id != DisplaySystemEnums::INVALID_WINDOW_ID || embedder != nullptr);
	_set_size(layout.render_size, 1, layout.override_size, allocate);

	if (window_id != DisplaySystemEnums::INVALID_WINDOW_ID) {
		RenderingSystem::get_singleton()->viewport_attach_to_screen(get_viewport_rid(), layout.screen_rect, window_id);
	} else if (!is_embedded()) {
		RenderingSystem::get_singleton()->viewport_attach_to_screen(get_viewport_rid(), Rect2i(), DisplaySystemEnums::INVALID_WINDOW_ID);
	}

	notification(NOTIFICATION_WM_SIZE_CHANGED);

	if (embedder) {
		_apply_embedder_oversampling(layout.render_size);
	}
}

void Window::_update_window_callbacks() {
	DisplaySystem::get_singleton()->window_set_rect_changed_callback(member_callable(this, &Window::_rect_changed_callback), window_id);
	DisplaySystem::get_singleton()->window_set_window_event_callback(member_callable(this, &Window::_event_callback), window_id);
	DisplaySystem::get_singleton()->window_set_input_event_callback(member_callable(this, &Window::_window_input), window_id);
	DisplaySystem::get_singleton()->window_set_input_text_callback(member_callable(this, &Window::_window_input_text), window_id);
	DisplaySystem::get_singleton()->window_set_drop_files_callback(member_callable(this, &Window::_window_drop_files), window_id);
}

void Window::set_force_native(bool in_force_native) {
	if (force_native == in_force_native) {
		return;
	}
	if (is_visible() && !is_in_edited_scene_root()) {
		RETURN_AFTER_ERROR_MSG("Can't change \"force_native\" while a window is displayed. Consider hiding window before changing this value.");
	}
	if (window_id == DisplaySystemEnums::MAIN_WINDOW_ID) {
		return;
	}
	force_native = in_force_native;
	if (!is_in_edited_scene_root() && is_inside_stage() && get_stage()->get_root()->is_embedding_subwindows()) {
		set_embedding_subwindows(force_native);
	}
}

bool Window::get_force_native() const {
	return force_native;
}

Viewport *Window::_get_outer_viewport(const Viewport *viewport) {
	const Entity *parent = viewport->get_parent();
	return parent ? parent->get_viewport() : nullptr;
}

Viewport *Window::get_embedder() const {
	ERR_READ_THREAD_GUARD_V(nullptr);
	if (force_native && DisplaySystem::get_singleton()->has_feature(DisplaySystemEnums::FEATURE_SUBWINDOWS) && !is_in_edited_scene_root()) {
		return nullptr;
	}
	for (Viewport *host_viewport = get_parent_viewport(); host_viewport; host_viewport = _get_outer_viewport(host_viewport)) {
		if (host_viewport->is_embedding_subwindows()) {
			return host_viewport;
		}
	}
	return nullptr;
}

RID Window::get_accessibility_element() const {
	if (!visible || is_part_of_edited_scene()) {
		return RID();
	}
	if (get_embedder() || is_popup()) {
		return Entity::get_accessibility_element();
	} else if (window_id != DisplaySystemEnums::INVALID_WINDOW_ID) {
		return AccessibilitySystem::get_singleton()->get_window_root(window_id);
	} else {
		return RID();
	}
}

RID Window::get_focused_accessibility_element() const {
	if (window_id == DisplaySystemEnums::MAIN_WINDOW_ID) {
		if (get_child_count() > 0) {
			return get_child(0)->get_focused_accessibility_element(); // Try scene tree root node.
		}
	}
	return Entity::get_focused_accessibility_element();
}

String Window::_get_accessibility_name() const {
	if (accessibility_name.is_empty()) {
		return displayed_title;
	} else {
		return accessibility_name;
	}
}

PackedStringArray Window::get_accessibility_configuration_warnings() const {
	ERR_READ_THREAD_GUARD_V(PackedStringArray());
	PackedStringArray warnings = Entity::get_accessibility_configuration_warnings();

	String ac_name = _get_accessibility_name().strip_edges();
	if (ac_name.is_empty()) {
		warnings.push_back(RTR("Accessibility Name must not be empty, or contain only spaces."));
	}
	if (ac_name.contains(get_class_name())) {
		warnings.push_back(RTR("Accessibility Name must not include Node class name."));
	}
	for (int i = 0; i < ac_name.length(); i++) {
		if (is_control(ac_name[i])) {
			warnings.push_back(RTR("Accessibility Name must not include control character."));
			break;
		}
	}

	return warnings;
}

Transform2D Window::get_accessibility_transform() const {
	if (!is_inside_stage() || !get_parent()) {
		return Transform2D();
	}
	Transform2D in_parent;
	if (window_id == DisplaySystemEnums::INVALID_WINDOW_ID) {
		in_parent.set_origin(position);
	} else if (const Window *base = get_non_popup_window()) {
		// A native popup is described relative to the window that owns it.
		in_parent.set_origin(get_position() - base->get_position());
	}
	in_parent.set_scale(Vector2(1, 1) * get_content_scale_factor());
	return get_parent()->get_accessibility_transform().affine_inverse() * in_parent;
}

void Window::_free_accessibility_elements() {
	for (RID *element : { &accessibility_title_element, &accessibility_announcement_element }) {
		if (element->is_valid()) {
			AccessibilitySystem::get_singleton()->free_element(*element);
			*element = RID();
		}
	}
}

// An embedded window draws its own title bar, so the screen reader is told about it.
void Window::_describe_embedded_accessibility(const RID &element) {
	AccessibilitySystem *reader = AccessibilitySystem::get_singleton();
	reader->update_set_transform(element, get_accessibility_transform());
	reader->update_set_bounds(element, Rect2(Point2(), Vector2(size) / get_content_scale_factor()));

	if (accessibility_title_element.is_null()) {
		accessibility_title_element = reader->create_sub_element(element, AccessibilitySystemEnums::AccessibilityRole::ROLE_TITLE_BAR);
	}
	const int title_height = get_theme_constant(CACHED_NAME("title_height"));
	reader->update_set_name(accessibility_title_element, displayed_title);
	reader->update_set_bounds(accessibility_title_element, Rect2(Vector2(0, -title_height), Size2(size.x, title_height)));
}

// The system draws a native window's title bar. Announcements are read out from here.
void Window::_describe_native_accessibility(const RID &element) {
	AccessibilitySystem *reader = AccessibilitySystem::get_singleton();
	reader->update_set_transform(element, get_final_transform());
	const Size2 override_size = _get_size_2d_override();
	reader->update_set_bounds(element, Rect2(Point2(), override_size != Size2() ? override_size : Size2(_get_size())));

	if (accessibility_announcement_element.is_null()) {
		accessibility_announcement_element = reader->create_sub_element(element, AccessibilitySystemEnums::AccessibilityRole::ROLE_STATIC_TEXT);
	}
	if (announcement.is_empty()) {
		reader->update_set_live(accessibility_announcement_element, AccessibilitySystemEnums::AccessibilityLiveMode::LIVE_OFF);
	} else {
		reader->update_set_name(accessibility_announcement_element, announcement);
		reader->update_set_live(accessibility_announcement_element, AccessibilitySystemEnums::AccessibilityLiveMode::LIVE_ASSERTIVE);
	}
}

void Window::_update_accessibility_element() {
	const RID element = get_accessibility_element();
	RETURN_IF(element.is_null());

	AccessibilitySystem *reader = AccessibilitySystem::get_singleton();
	reader->update_set_role(element, AccessibilitySystemEnums::AccessibilityRole::ROLE_WINDOW);
	reader->update_set_name(element, _get_accessibility_name());
	reader->update_set_description(element, accessibility_description);
	reader->update_set_flag(element, AccessibilitySystemEnums::AccessibilityFlags::FLAG_MODAL, exclusive);
	reader->update_add_action(element, AccessibilitySystemEnums::AccessibilityAction::ACTION_FOCUS, member_callable(this, &Window::_accessibility_action_grab_focus));
	reader->update_set_flag(element, AccessibilitySystemEnums::AccessibilityFlags::FLAG_HIDDEN, !visible);

	if (get_embedder() || is_popup()) {
		_describe_embedded_accessibility(element);
	} else {
		_describe_native_accessibility(element);
	}
}

void Window::_refresh_theme_cache() {
	_invalidate_theme_cache();
	_update_theme_item_cache();
}

// The main window exists before the tree does, so its state is read back from the display.
void Window::_adopt_main_window() {
	DisplaySystem *display = DisplaySystem::get_singleton();
	visible = true;
	window_id = DisplaySystemEnums::MAIN_WINDOW_ID;
	fullscreen_shortcut_enabled = GET_PROJECT_SETTING("display/window/size/enable_toggle_fullscreen_shortcut");
	// A project set to exclusive fullscreen expects the shortcut to return to it.
	if (Mode(GET_PROJECT_SETTING("display/window/size/mode").operator int()) == MODE_EXCLUSIVE_FULLSCREEN) {
		toggle_fullscreen_mode = MODE_EXCLUSIVE_FULLSCREEN;
	}
	focused_window = this;
	display->window_attach_instance_id(get_instance_id(), window_id);
	AccessibilitySystem::get_singleton()->set_window_callbacks(window_id, member_callable(this, &Window::_accessibility_activate), member_callable(this, &Window::_accessibility_deactivate));
	_update_from_window();
	position = display->window_get_position(window_id);
	size = display->window_get_size(window_id);
	focused = display->window_is_focused(window_id);
	hdr_output_requested = display->window_is_hdr_output_requested(window_id);
	_update_viewport_for_hdr_output();

	_update_window_size(); // Sends the size limits to the display.
	_update_viewport_size();
	_update_window_callbacks();
	// The system may report the mouse entering before the callbacks are set.
	if (!mouse_in_window && display->has_feature(DisplaySystemEnums::FEATURE_MOUSE) && Rect2(position, size).has_point(display->mouse_get_position())) {
		_event_callback(DisplaySystemEnums::WINDOW_EVENT_MOUSE_ENTER);
	}
	RS::get_singleton()->viewport_set_update_mode(get_viewport_rid(), RenderingSystemEnums::VIEWPORT_UPDATE_WHEN_VISIBLE);
	if (display->window_get_flag(DisplaySystemEnums::WindowFlags(FLAG_TRANSPARENT), window_id)) {
		set_transparent_background(true);
	}
}

// The edited scene follows the project's settings. Other windows follow how the main window embeds.
void Window::_follow_stage_settings() {
	if (is_in_edited_scene_root()) {
		if (!ProjectSettings::get_singleton()->is_connected("settings_changed", member_callable(this, &Window::_settings_changed))) {
			ProjectSettings::get_singleton()->connect("settings_changed", member_callable(this, &Window::_settings_changed));
		}
	} else if (get_parent() && get_stage()->get_root()->is_embedding_subwindows()) {
		// Under an embedding main window, only a forced native window embeds its own children.
		set_embedding_subwindows(force_native);
	}
}

// Gives a window that entered the tree something to draw into.
void Window::_open_surface() {
	Viewport *host = get_embedder();
	// A hidden window joins its embedder when it is shown.
	embedder = visible ? host : nullptr;
	if (embedder) {
		_join_embedder();
		_update_window_size();
	} else if (!host) {
		if (!get_parent()) {
			_adopt_main_window();
		} else if (visible) {
			_make_window();
		}
	}
}

void Window::_announce_entered_visible() {
	if (window_id != DisplaySystemEnums::MAIN_WINDOW_ID) {
		_report_shown_to_screen_reader(!embedder);
	}
	_announce_visibility();
	RS::get_singleton()->viewport_set_active(get_viewport_rid(), true);
	_queue_holder_accessibility_updates();
}

void Window::_enter_stage() {
	_follow_stage_settings();
	_open_surface();

	if (transient && !transient_to_focused) {
		_make_transient();
	}
	if (visible) {
		_announce_entered_visible();
	}

	// Emits NOTIFICATION_THEME_CHANGED internally.
	set_theme_context(ThemeDB::get_singleton()->get_nearest_theme_context(this));
}

// The main window outlives the tree. Every other window gives up its surface.
void Window::_release_display_surface() {
	if (!is_embedded() && window_id != DisplaySystemEnums::INVALID_WINDOW_ID) {
		if (window_id == DisplaySystemEnums::MAIN_WINDOW_ID) {
			RS::get_singleton()->viewport_set_update_mode(get_viewport_rid(), RenderingSystemEnums::VIEWPORT_UPDATE_DISABLED);
			_update_window_callbacks();
		} else {
			_clear_window();
		}
		return;
	}
	if (embedder) {
		_leave_embedder();
	}
	// Making and clearing a native window update the size. This path has to ask for it.
	_update_viewport_size();
}

void Window::_exit_stage() {
	if (ProjectSettings::get_singleton()->is_connected("settings_changed", member_callable(this, &Window::_settings_changed))) {
		ProjectSettings::get_singleton()->disconnect("settings_changed", member_callable(this, &Window::_settings_changed));
	}

	set_theme_context(nullptr, false);

	// A window can leave the stage with the mouse still over it.
	Window *root = get_stage()->get_root();
	if (root->gui.windowmanager_window_over == this) {
		root->gui.windowmanager_window_over = nullptr;
	}

	if (visible && window_id != DisplaySystemEnums::MAIN_WINDOW_ID && get_stage() && get_stage()->is_accessibility_supported()) {
		_report_hidden_to_screen_reader(!embedder);
		_queue_holder_accessibility_updates();
	}
	accessibility_title_element = RID();
	accessibility_announcement_element = RID();

	if (transient) {
		_clear_transient();
	}
	_release_display_surface();
	RS::get_singleton()->viewport_set_active(get_viewport_rid(), false);
}

void Window::_notification(int in_what) {
	ERR_MAIN_THREAD_GUARD;
	switch (in_what) {
		case NOTIFICATION_ACCESSIBILITY_INVALIDATE:
			_free_accessibility_elements();
			break;
		case NOTIFICATION_ACCESSIBILITY_UPDATE:
			_update_accessibility_element();
			break;
		case NOTIFICATION_POSTINITIALIZE:
			initialized = true;
			_refresh_theme_cache();
			break;
		case NOTIFICATION_PARENTED:
			theme_owner->assign_theme_on_parented(this);
			break;
		case NOTIFICATION_UNPARENTED:
			theme_owner->clear_theme_on_unparented(this);
			break;
		case NOTIFICATION_ENTER_STAGE:
			_enter_stage();
			break;
		case NOTIFICATION_START:
			// A resize still queued would undo what a start callback sets.
			if (wrap_controls) {
				_update_child_controls();
			}
			break;
		case NOTIFICATION_THEME_CHANGED:
			emit_signal(SCENE_NAME(theme_changed));
			_refresh_theme_cache();
			break;
		case NOTIFICATION_TRANSLATION_CHANGED:
			_refresh_theme_cache();
			_update_displayed_title();
			break;
		case NOTIFICATION_VISIBILITY_CHANGED:
			if (unparent_when_invisible && !is_visible() && get_parent()) {
				get_parent()->remove_child(this);
			}
			break;
		case NOTIFICATION_EXIT_STAGE:
			_exit_stage();
			break;
		case NOTIFICATION_VP_MOUSE_ENTER:
			emit_signal(SCENE_NAME(mouse_entered));
			break;
		case NOTIFICATION_VP_MOUSE_EXIT:
			emit_signal(SCENE_NAME(mouse_exited));
			break;
	}
}

void Window::set_content_scale_size(const Size2i &in_size_arg) {
	ERR_MAIN_THREAD_GUARD;
	RETURN_IF(in_size_arg.x < 0);
	RETURN_IF(in_size_arg.y < 0);
	content_scale_size = in_size_arg;
	_update_viewport_size();
}

Size2i Window::get_content_scale_size() const {
	ERR_READ_THREAD_GUARD_V(Size2i());
	return content_scale_size;
}

void Window::set_content_scale_mode(ContentScaleMode in_mode) {
	ERR_MAIN_THREAD_GUARD;
	content_scale_mode = in_mode;
	_update_viewport_size();
}

Window::ContentScaleMode Window::get_content_scale_mode() const {
	ERR_READ_THREAD_GUARD_V(CONTENT_SCALE_MODE_DISABLED);
	return content_scale_mode;
}

void Window::set_content_scale_aspect(ContentScaleAspect in_aspect) {
	ERR_MAIN_THREAD_GUARD;
	content_scale_aspect = in_aspect;
	_update_viewport_size();
}

Window::ContentScaleAspect Window::get_content_scale_aspect() const {
	ERR_READ_THREAD_GUARD_V(CONTENT_SCALE_ASPECT_IGNORE);
	return content_scale_aspect;
}

void Window::set_content_scale_stretch(ContentScaleStretch in_stretch) {
	content_scale_stretch = in_stretch;
	_update_viewport_size();
}

Window::ContentScaleStretch Window::get_content_scale_stretch() const {
	return content_scale_stretch;
}

void Window::set_keep_title_visible(bool in_title_visible) {
	if (keep_title_visible == in_title_visible) {
		return;
	}
	keep_title_visible = in_title_visible;
	if (window_id != DisplaySystemEnums::INVALID_WINDOW_ID) {
		_update_window_size();
	}
}

bool Window::get_keep_title_visible() const {
	return keep_title_visible;
}

void Window::set_content_scale_factor(real_t in_factor) {
	ERR_MAIN_THREAD_GUARD;
	RETURN_IF(in_factor <= 0);
	content_scale_factor = in_factor;
	_update_viewport_size();
}

real_t Window::get_content_scale_factor() const {
	ERR_READ_THREAD_GUARD_V(0);
	return content_scale_factor;
}

void Window::set_nonclient_area(const Rect2i &in_rect_arg) {
	ERR_MAIN_THREAD_GUARD;
	nonclient_area = in_rect_arg;
}

Rect2i Window::get_nonclient_area() const {
	return nonclient_area;
}

DisplaySystemEnums::WindowID Window::get_window_id() const {
	ERR_READ_THREAD_GUARD_V(DisplaySystemEnums::INVALID_WINDOW_ID);
	if (get_embedder()) {
#ifdef TOOLS_ENABLED
		if (is_part_of_edited_scene()) {
			return DisplaySystemEnums::MAIN_WINDOW_ID;
		}
#endif
		return parent->get_window_id();
	}
	return window_id;
}

void Window::set_mouse_passthrough_polygon(const Vector<Vector2> &in_region_arg) {
	ERR_MAIN_THREAD_GUARD;
	mpath = in_region_arg;
	if (window_id == DisplaySystemEnums::INVALID_WINDOW_ID) {
		return;
	}
	DisplaySystem::get_singleton()->window_set_mouse_passthrough(mpath, window_id);
}

Vector<Vector2> Window::get_mouse_passthrough_polygon() const {
	return mpath;
}

void Window::set_wrap_controls(bool in_enable) {
	ERR_MAIN_THREAD_GUARD;
	wrap_controls = in_enable;

	if (!is_inside_stage()) {
		return;
	}

	if (updating_child_controls) {
		_update_child_controls();
	} else {
		_update_window_size();
	}
}

bool Window::is_wrapping_controls() const {
	ERR_READ_THREAD_GUARD_V(false);
	return wrap_controls;
}

Size2 Window::_get_contents_minimum_size() const {
	Size2 max;

	for (int i = 0; i < get_child_count(); i++) {
		Control *c = Object::cast_to<Control>(get_child(i));
		if (c) {
			Point2i pos = c->get_position();
			Size2i min = c->get_bound_minimum_size();

			max = max.max(pos + min);
		}
	}

	return max;
}

void Window::child_controls_changed() {
	ERR_MAIN_THREAD_GUARD;
	if (!is_inside_stage() || !visible || updating_child_controls) {
		return;
	}

	updating_child_controls = true;
	member_callable(this, &Window::_update_child_controls).call_deferred();
}

void Window::_update_viewport_for_hdr_output() {
	// If HDR output is enabled, we need to enable HDR 2D rendering as well.
	// This is required to get the correct dynamic range for the final output.
	// We only need to do this if the viewport is not already set up for HDR 2D rendering.

	if (!is_using_hdr_2d()) {
		RS::get_singleton()->viewport_set_use_hdr_2d(viewport, hdr_output_requested);
	}
}

void Window::_update_child_controls() {
	if (!updating_child_controls) {
		return;
	}

	_update_window_size();

	updating_child_controls = false;
}

bool Window::_can_consume_input_events() const {
	return exclusive_child == nullptr;
}

void Window::_window_input(const Ref<InputEvent> &in_ev) {
	ERR_MAIN_THREAD_GUARD;

	if (exclusive_child != nullptr) {
		if (nonclient_area.has_area() && is_inside_stage()) {
			Ref<InputEventMouse> me = in_ev;
			if (me.is_valid() && nonclient_area.has_point(me->get_position())) {
				emit_signal(SCENE_NAME(nonclient_window_input), in_ev);
			}
		}
		if (!is_embedding_subwindows()) { // Not embedding, no need for event.
			return;
		}
	}

	// If the event needs to be handled in a Window-derived class, then it should overwrite
	// `_input_from_window` instead of subscribing to the `window_input` signal, because the signal
	// filters out internal events.
	_input_from_window(in_ev);

	if (in_ev->get_device() != InputEvent::DEVICE_ID_INTERNAL && is_inside_stage()) {
		emit_signal(SCENE_NAME(window_input), in_ev);
	}

	if (fullscreen_shortcut_enabled && in_ev->is_action_pressed("ui_toggle_fullscreen")) {
		if (mode == MODE_FULLSCREEN || mode == MODE_EXCLUSIVE_FULLSCREEN) {
			toggle_fullscreen_mode = mode;
			set_mode(toggle_fullscreen_windowed_mode);
		} else {
			toggle_fullscreen_windowed_mode = mode;
			set_mode(toggle_fullscreen_mode);
		}
	}

	if (is_inside_stage()) {
		push_input(in_ev);
	}
}

void Window::_window_input_text(const String &in_text, bool in_emit_signal) {
	_push_text_input(in_text, in_emit_signal);
}

void Window::_window_drop_files(const Vector<String> &in_files_arg) {
	emit_signal(CACHED_NAME("files_dropped"), in_files_arg);
}

Viewport *Window::get_parent_viewport() const {
	ERR_READ_THREAD_GUARD_V(nullptr);
	if (get_parent()) {
		return get_parent()->get_viewport();
	} else {
		return nullptr;
	}
}

Window *Window::get_non_popup_window() const {
	Window *w = const_cast<Window *>(this);
	while (w && w->is_popup()) {
		w = w->get_parent_visible_window();
	}
	return w;
}

// When no window above is visible, this is the outermost one.
Window *Window::get_parent_visible_window() const {
	ERR_READ_THREAD_GUARD_V(nullptr);
	Window *window = nullptr;
	for (Viewport *host_viewport = get_parent_viewport(); host_viewport; host_viewport = _get_outer_viewport(host_viewport)) {
		window = Object::cast_to<Window>(host_viewport);
		if (window && window->visible) {
			break;
		}
	}
	return window;
}

void Window::popup_on_parent(const Rect2i &in_parent_rect) {
	ERR_MAIN_THREAD_GUARD;
	RETURN_IF(!is_inside_stage());
	RETURN_IF_MSG(window_id == DisplaySystemEnums::MAIN_WINDOW_ID, "Can't popup the main window.");

	// A native popup is placed on the screen, so the rect is moved by the parent's position.
	const Window *parent_node = is_embedded() ? nullptr : get_parent_visible_window();
	if (!parent_node) {
		popup(in_parent_rect);
		return;
	}
	popup(Rect2i(parent_node->get_position() + in_parent_rect.position, in_parent_rect.size));
}

// The area a centered popup sits in: the embedder, or else the screen of the parent window.
Rect2 Window::_get_popup_area() const {
	if (is_embedded()) {
		return get_embedder()->get_visible_rect();
	}
	const DisplaySystem *display = DisplaySystem::get_singleton();
	const int screen = display->window_get_current_screen(get_parent_visible_window()->get_window_id());
	return Rect2(display->screen_get_position(screen), display->screen_get_size(screen));
}

static Point2i centered_position(const Rect2 &area, const Size2i &size) {
	return area.position + (area.size - size) / 2;
}

// Centers a popup, and centers it again after _pre_popup has had its say on the size.
void Window::_popup_centered_in(const Rect2 &area, const Size2i &popup_size) {
	Rect2i rect(Point2i(), popup_size);
	if (area != Rect2()) {
		rect.position = centered_position(area, rect.size);
	}

	emit_signal(CACHED_NAME("about_to_popup"));

	if (rect != Rect2i()) {
		set_size(rect.size);
	}
	_pre_popup(rect.size);
	if (rect != Rect2i()) {
		rect.size = get_size();
		rect.position = centered_position(area, rect.size);
	}
	_popup_base(rect);
}

void Window::popup_centered_clamped(const Size2i &in_size_arg, float in_fallback_ratio) {
	ERR_MAIN_THREAD_GUARD;
	RETURN_IF(!is_inside_stage());
	RETURN_IF_MSG(window_id == DisplaySystemEnums::MAIN_WINDOW_ID, "Can't popup the main window.");

	// No size asked for means the current one.
	const Size2i wanted = in_size_arg == Size2i() ? size : in_size_arg;
	const Rect2 area = _get_popup_area();
	const Vector2i largest = area.size * in_fallback_ratio;
	_popup_centered_in(area, _clamp_window_size(largest.min(wanted)));
}

void Window::popup_centered(const Size2i &in_minsize) {
	ERR_MAIN_THREAD_GUARD;
	RETURN_IF(!is_inside_stage());
	RETURN_IF_MSG(window_id == DisplaySystemEnums::MAIN_WINDOW_ID, "Can't popup the main window.");

	// No size asked for means the current one.
	const Size2i wanted = in_minsize == Size2i() ? size : in_minsize;
	const Rect2 area = _get_popup_area();
	_popup_centered_in(area, _clamp_window_size(wanted));
}

void Window::popup_centered_ratio(float in_ratio) {
	ERR_MAIN_THREAD_GUARD;
	RETURN_IF(!is_inside_stage());
	RETURN_IF_MSG(window_id == DisplaySystemEnums::MAIN_WINDOW_ID, "Can't popup the main window.");
	RETURN_IF_MSG(in_ratio <= 0.0 || in_ratio > 1.0, "Ratio must be between 0.0 and 1.0!");

	const Rect2 area = _get_popup_area();
	Size2i popup_size;
	if (area != Rect2()) {
		popup_size = _clamp_window_size(area.size * in_ratio);
	}
	_popup_centered_in(area, popup_size);
}

void Window::popup(const Rect2i &in_screen_rect) {
	ERR_MAIN_THREAD_GUARD;
	emit_signal(CACHED_NAME("about_to_popup"));

	Rect2i screen_rect = in_screen_rect;
	if (screen_rect != Rect2i()) {
		set_size(screen_rect.size);
	}
	_pre_popup(screen_rect.size);
	if (screen_rect != Rect2i()) {
		screen_rect.size = get_size();
	}
	_popup_base(screen_rect);
}

// A popup that has to fit is no larger than the usable part of its screen.
void Window::_place_popup(const Rect2i &rect, bool should_fit) {
	set_position(rect.position);
	Size2i new_size = rect.size;
	if (should_fit) {
		const DisplaySystem *display = DisplaySystem::get_singleton();
		new_size = new_size.min(display->screen_get_usable_rect(display->get_screen_from_rect(rect)).size);
	}
	set_size(new_size);
}

void Window::_remember_screen_of_position() {
	const DisplaySystem *display = DisplaySystem::get_singleton();
	for (int i = 0; i < display->get_screen_count(); i++) {
		if (display->screen_get_usable_rect(i).has_point(position)) {
			current_screen = i;
			break;
		}
	}
}

// Brings back a popup that opened out of sight, and clamps it into the embedder on request.
void Window::_keep_popup_in_view(bool should_fit) {
	Rect2i area;
	if (is_embedded()) {
		area = get_embedder()->get_visible_rect();
	} else {
		const DisplaySystem *display = DisplaySystem::get_singleton();
		area = display->screen_get_usable_rect(display->window_get_current_screen(get_window_id()));
	}
	if (area == Rect2i()) {
		return;
	}
	if (should_fit && !area.intersects(Rect2i(position, size))) {
		PRINT_ERROR(vformat("Window %d spawned at invalid position: %s.", get_window_id(), position));
		set_position((area.size - size) / 2);
	}
	if (is_clamped_to_embedder() && is_embedded()) {
		const Rect2i fitted = fit_rect_in_parent(Rect2i(position, size), area);
		set_position(fitted.position);
		set_size(fitted.size);
	}
}

void Window::_popup_base(const Rect2i &in_screen_rect) {
	ERR_MAIN_THREAD_GUARD;

	// A window manager popup takes the focus from every viewport.
	if (!get_embedder() && get_flag(FLAG_POPUP) && get_stage()) {
		get_stage()->notify_group_flags(Stage::GROUP_CALL_DEFERRED, "_viewports", NOTIFICATION_WM_WINDOW_FOCUS_OUT);
	}

	// The real size depends on the minimum size and the content.
	_update_window_size();

	const bool should_fit = is_embedded() || !DisplaySystem::get_singleton()->has_feature(DisplaySystemEnums::FEATURE_SELF_FITTING_WINDOWS);
	if (in_screen_rect != Rect2i()) {
		_place_popup(in_screen_rect, should_fit);
	}
	const Rect2i adjusted = _popup_adjust_rect();
	if (adjusted != Rect2i()) {
		set_position(adjusted.position);
		set_size(adjusted.size);
	}
	_remember_screen_of_position();

	set_transient(true);
	set_visible(true);
	_keep_popup_in_view(should_fit);

	_post_popup();
	notification(NOTIFICATION_POST_POPUP);
}

bool Window::_try_parent_dialog(Entity *in_from_node) {
	RETURN_VALUE_IF_NULL(in_from_node, false);
	RETURN_VALUE_IF_MSG(is_inside_stage(), false, "Attempting to parent and popup a dialog that already has a parent.");

	Window *w = in_from_node->get_last_exclusive_window();
	if (w && w != this) {
		w->add_child(this);
		return true;
	}
	return false;
}

void Window::popup_exclusive(Entity *in_from_node, const Rect2i &in_screen_rect) {
	if (_try_parent_dialog(in_from_node)) {
		popup(in_screen_rect);
	}
}

void Window::popup_exclusive_on_parent(Entity *in_from_node, const Rect2i &in_parent_rect) {
	if (_try_parent_dialog(in_from_node)) {
		popup_on_parent(in_parent_rect);
	}
}

void Window::popup_exclusive_centered(Entity *in_from_node, const Size2i &in_minsize) {
	if (_try_parent_dialog(in_from_node)) {
		popup_centered(in_minsize);
	}
}

void Window::popup_exclusive_centered_ratio(Entity *in_from_node, float in_ratio) {
	if (_try_parent_dialog(in_from_node)) {
		popup_centered_ratio(in_ratio);
	}
}

void Window::popup_exclusive_centered_clamped(Entity *in_from_node, const Size2i &in_size_arg, float in_fallback_ratio) {
	if (_try_parent_dialog(in_from_node)) {
		popup_centered_clamped(in_size_arg, in_fallback_ratio);
	}
}

Rect2i Window::fit_rect_in_parent(Rect2i in_rect_arg, const Rect2i &in_parent_rect) const {
	ERR_READ_THREAD_GUARD_V(Rect2i());
	Size2i limit = in_parent_rect.size;
	if (in_rect_arg.position.x + in_rect_arg.size.x > limit.x) {
		in_rect_arg.position.x = limit.x - in_rect_arg.size.x;
	}
	if (in_rect_arg.position.y + in_rect_arg.size.y > limit.y) {
		in_rect_arg.position.y = limit.y - in_rect_arg.size.y;
	}

	if (in_rect_arg.position.x < 0) {
		in_rect_arg.position.x = 0;
	}

	int title_height = get_flag(Window::FLAG_BORDERLESS) ? 0 : theme_cache.title_height;

	if (in_rect_arg.position.y < title_height) {
		in_rect_arg.position.y = title_height;
	}

	return in_rect_arg;
}

Size2 Window::get_contents_minimum_size() const {
	ERR_READ_THREAD_GUARD_V(Size2());
	Vector2 ms;
	if (ORBLIT_VIRTUAL_CALL(_get_contents_minimum_size, ms)) {
		return ms;
	}
	return _get_contents_minimum_size();
}

Size2 Window::get_clamped_minimum_size() const {
	ERR_READ_THREAD_GUARD_V(Size2());
	if (!wrap_controls) {
		return min_size;
	}

	return min_size.max(get_contents_minimum_size() * get_content_scale_factor());
}

void Window::grab_focus() {
	ERR_MAIN_THREAD_GUARD;
	if (embedder) {
		embedder->_sub_window_grab_focus(this);
	} else if (window_id != DisplaySystemEnums::INVALID_WINDOW_ID) {
		DisplaySystem::get_singleton()->window_move_to_foreground(window_id);
	}
}

bool Window::has_focus() const {
	ERR_READ_THREAD_GUARD_V(false);
	if (window_id != DisplaySystemEnums::INVALID_WINDOW_ID) {
		return DisplaySystem::get_singleton()->window_is_focused(window_id);
	}
	return focused;
}

bool Window::has_focus_or_active_popup() const {
	ERR_READ_THREAD_GUARD_V(false);
	if (window_id != DisplaySystemEnums::INVALID_WINDOW_ID) {
		return DisplaySystem::get_singleton()->window_is_focused(window_id) || (DisplaySystem::get_singleton()->window_get_active_popup() == window_id);
	}
	return focused;
}

void Window::start_drag() {
	ERR_MAIN_THREAD_GUARD;
	if (window_id != DisplaySystemEnums::INVALID_WINDOW_ID) {
		DisplaySystem::get_singleton()->window_start_drag(window_id);
	} else if (embedder) {
		embedder->_window_start_drag(this);
	}
}

void Window::start_resize(DisplaySystemEnums::WindowResizeEdge in_edge) {
	ERR_MAIN_THREAD_GUARD;
	if (get_flag(FLAG_RESIZE_DISABLED)) {
		return;
	}
	if (window_id != DisplaySystemEnums::INVALID_WINDOW_ID) {
		DisplaySystem::get_singleton()->window_start_resize(in_edge, window_id);
	} else if (embedder) {
		switch (in_edge) {
			case DisplaySystemEnums::WINDOW_EDGE_TOP_LEFT: {
				embedder->_window_start_resize(Viewport::SUB_WINDOW_RESIZE_TOP_LEFT, this);
			} break;
			case DisplaySystemEnums::WINDOW_EDGE_TOP: {
				embedder->_window_start_resize(Viewport::SUB_WINDOW_RESIZE_TOP, this);
			} break;
			case DisplaySystemEnums::WINDOW_EDGE_TOP_RIGHT: {
				embedder->_window_start_resize(Viewport::SUB_WINDOW_RESIZE_TOP_RIGHT, this);
			} break;
			case DisplaySystemEnums::WINDOW_EDGE_LEFT: {
				embedder->_window_start_resize(Viewport::SUB_WINDOW_RESIZE_LEFT, this);
			} break;
			case DisplaySystemEnums::WINDOW_EDGE_RIGHT: {
				embedder->_window_start_resize(Viewport::SUB_WINDOW_RESIZE_RIGHT, this);
			} break;
			case DisplaySystemEnums::WINDOW_EDGE_BOTTOM_LEFT: {
				embedder->_window_start_resize(Viewport::SUB_WINDOW_RESIZE_BOTTOM_LEFT, this);
			} break;
			case DisplaySystemEnums::WINDOW_EDGE_BOTTOM: {
				embedder->_window_start_resize(Viewport::SUB_WINDOW_RESIZE_BOTTOM, this);
			} break;
			case DisplaySystemEnums::WINDOW_EDGE_BOTTOM_RIGHT: {
				embedder->_window_start_resize(Viewport::SUB_WINDOW_RESIZE_BOTTOM_RIGHT, this);
			} break;
			default:
				break;
		}
	}
}

Rect2i Window::get_usable_parent_rect() const {
	ERR_READ_THREAD_GUARD_V(Rect2i());
	RETURN_VALUE_IF(!is_inside_stage(), Rect2());
	if (is_embedded()) {
		return get_embedder()->get_visible_rect();
	}
	// A hidden window is on no screen, so its parent's screen counts.
	const Window *on_screen = is_visible() ? this : get_parent_visible_window();
	RETURN_VALUE_IF_NULL(on_screen, Rect2());
	const DisplaySystem *display = DisplaySystem::get_singleton();
	return display->screen_get_usable_rect(display->window_get_current_screen(on_screen->get_window_id()));
}

void Window::set_accessibility_name(const String &in_name_arg) {
	ERR_MAIN_THREAD_GUARD;
	if (accessibility_name != in_name_arg) {
		accessibility_name = in_name_arg;
		queue_accessibility_update();
		update_configuration_warnings();
	}
}

String Window::get_accessibility_name() const {
	return tr(accessibility_name);
}

void Window::set_accessibility_description(const String &in_description) {
	ERR_MAIN_THREAD_GUARD;
	if (accessibility_description != in_description) {
		accessibility_description = in_description;
		queue_accessibility_update();
	}
}

String Window::get_accessibility_description() const {
	return tr(accessibility_description);
}

void Window::accessibility_announcement(const String &in_announcement) {
	ERR_MAIN_THREAD_GUARD;
	announcement = in_announcement;
	queue_accessibility_update();
}

void Window::add_child_notify(Entity *in_child) {
	if (is_inside_stage() && wrap_controls) {
		child_controls_changed();
	}
}

void Window::remove_child_notify(Entity *in_child) {
	if (is_inside_stage() && wrap_controls) {
		child_controls_changed();
	}
}

// Theming.

void Window::set_theme_owner_node(Entity *in_node_arg) {
	ERR_MAIN_THREAD_GUARD;
	theme_owner->set_owner_node(in_node_arg);
}

Entity *Window::get_theme_owner_node() const {
	ERR_READ_THREAD_GUARD_V(nullptr);
	return theme_owner->get_owner_node();
}

bool Window::has_theme_owner_node() const {
	ERR_READ_THREAD_GUARD_V(false);
	return theme_owner->has_owner_node();
}

void Window::set_theme_context(ThemeContext *in_context_arg, bool in_propagate) {
	ERR_MAIN_THREAD_GUARD;
	theme_owner->set_owner_context(in_context_arg, in_propagate);
}

void Window::set_theme(const Ref<Theme> &in_theme) {
	ERR_MAIN_THREAD_GUARD;
	if (theme == in_theme) {
		return;
	}

	if (theme.is_valid()) {
		theme->disconnect_changed(member_callable(this, &Window::_theme_changed));
	}

	theme = in_theme;
	if (theme.is_valid()) {
		theme_owner->propagate_theme_changed(this, this, is_inside_stage(), true);
		theme->connect_changed(member_callable(this, &Window::_theme_changed), CONNECT_DEFERRED);
		return;
	}

	Control *parent_c = Object::cast_to<Control>(get_parent());
	if (parent_c && parent_c->has_theme_owner_node()) {
		theme_owner->propagate_theme_changed(this, parent_c->get_theme_owner_node(), is_inside_stage(), true);
		return;
	}

	Window *parent_w = cast_to<Window>(get_parent());
	if (parent_w && parent_w->has_theme_owner_node()) {
		theme_owner->propagate_theme_changed(this, parent_w->get_theme_owner_node(), is_inside_stage(), true);
		return;
	}

	theme_owner->propagate_theme_changed(this, nullptr, is_inside_stage(), true);
}

Ref<Theme> Window::get_theme() const {
	ERR_READ_THREAD_GUARD_V(Ref<Theme>());
	return theme;
}

void Window::_theme_changed() {
	if (is_inside_stage()) {
		theme_owner->propagate_theme_changed(this, this, true, false);
	}
}

void Window::_notify_theme_override_changed() {
	if (!bulk_theme_override && is_inside_stage()) {
		notification(NOTIFICATION_THEME_CHANGED);
	}
}

void Window::_invalidate_theme_cache() {
	theme_icon_cache.clear();
	theme_style_cache.clear();
	theme_font_cache.clear();
	theme_font_size_cache.clear();
	theme_color_cache.clear();
	theme_constant_cache.clear();
	theme_audio_cache.clear();
}

void Window::_update_theme_item_cache() {
	// Request an update on the next frame to reflect theme changes.
	// Updating without a delay can cause a lot of lag.
	if (!wrap_controls) {
		updating_embedded_window = true;
		member_callable(this, &Window::_update_embedded_window).call_deferred();
	} else {
		child_controls_changed();
	}

	ThemeDB::get_singleton()->update_class_instance_items(this);
}

void Window::_update_embedded_window() {
	if (!updating_embedded_window) {
		return;
	}

	if (embedder) {
		embedder->_sub_window_update(this);
	};

	updating_embedded_window = false;
}

void Window::set_theme_type_variation(const StringName &in_theme_type) {
	ERR_MAIN_THREAD_GUARD;
	theme_type_variation = in_theme_type;
	if (is_inside_stage()) {
		notification(NOTIFICATION_THEME_CHANGED);
	}
}

StringName Window::get_theme_type_variation() const {
	ERR_READ_THREAD_GUARD_V(StringName());
	return theme_type_variation;
}

/// Theme property lookup.

Ref<Texture2D> Window::get_theme_icon(const StringName &in_name_arg, const StringName &in_theme_type) const {
	ERR_READ_THREAD_GUARD_V(Ref<Texture2D>());
	if (!initialized) {
		PRINT_WARNING_ONCE(vformat("Attempting to access theme items too early in %s; prefer NOTIFICATION_POSTINITIALIZE and NOTIFICATION_THEME_CHANGED", get_description()));
	}

	if (in_theme_type == StringName() || in_theme_type == get_class_name() || in_theme_type == theme_type_variation) {
		const Ref<Texture2D> *tex = theme_icon_override.getptr(in_name_arg);
		if (tex) {
			return *tex;
		}
	}

	if (theme_icon_cache.has(in_theme_type) && theme_icon_cache[in_theme_type].has(in_name_arg)) {
		return theme_icon_cache[in_theme_type][in_name_arg];
	}

	Vector<StringName> theme_types;
	theme_owner->get_theme_type_dependencies(this, in_theme_type, theme_types);
	Ref<Texture2D> icon = theme_owner->get_theme_item_in_types(Theme::DATA_TYPE_ICON, in_name_arg, theme_types);
	theme_icon_cache[in_theme_type][in_name_arg] = icon;
	return icon;
}

Ref<StyleBox> Window::get_theme_stylebox(const StringName &in_name_arg, const StringName &in_theme_type) const {
	ERR_READ_THREAD_GUARD_V(Ref<StyleBox>());
	if (!initialized) {
		PRINT_WARNING_ONCE(vformat("Attempting to access theme items too early in %s; prefer NOTIFICATION_POSTINITIALIZE and NOTIFICATION_THEME_CHANGED", get_description()));
	}

	if (in_theme_type == StringName() || in_theme_type == get_class_name() || in_theme_type == theme_type_variation) {
		const Ref<StyleBox> *style = theme_style_override.getptr(in_name_arg);
		if (style) {
			return *style;
		}
	}

	if (theme_style_cache.has(in_theme_type) && theme_style_cache[in_theme_type].has(in_name_arg)) {
		return theme_style_cache[in_theme_type][in_name_arg];
	}

	Vector<StringName> theme_types;
	theme_owner->get_theme_type_dependencies(this, in_theme_type, theme_types);
	Ref<StyleBox> style = theme_owner->get_theme_item_in_types(Theme::DATA_TYPE_STYLEBOX, in_name_arg, theme_types);
	theme_style_cache[in_theme_type][in_name_arg] = style;
	return style;
}

Ref<Font> Window::get_theme_font(const StringName &in_name_arg, const StringName &in_theme_type) const {
	ERR_READ_THREAD_GUARD_V(Ref<Font>());
	if (!initialized) {
		PRINT_WARNING_ONCE(vformat("Attempting to access theme items too early in %s; prefer NOTIFICATION_POSTINITIALIZE and NOTIFICATION_THEME_CHANGED", get_description()));
	}

	if (in_theme_type == StringName() || in_theme_type == get_class_name() || in_theme_type == theme_type_variation) {
		const Ref<Font> *font = theme_font_override.getptr(in_name_arg);
		if (font) {
			return *font;
		}
	}

	if (theme_font_cache.has(in_theme_type) && theme_font_cache[in_theme_type].has(in_name_arg)) {
		return theme_font_cache[in_theme_type][in_name_arg];
	}

	Vector<StringName> theme_types;
	theme_owner->get_theme_type_dependencies(this, in_theme_type, theme_types);
	Ref<Font> font = theme_owner->get_theme_item_in_types(Theme::DATA_TYPE_FONT, in_name_arg, theme_types);
	theme_font_cache[in_theme_type][in_name_arg] = font;
	return font;
}

int Window::get_theme_font_size(const StringName &in_name_arg, const StringName &in_theme_type) const {
	ERR_READ_THREAD_GUARD_V(0);
	if (!initialized) {
		PRINT_WARNING_ONCE(vformat("Attempting to access theme items too early in %s; prefer NOTIFICATION_POSTINITIALIZE and NOTIFICATION_THEME_CHANGED", get_description()));
	}

	if (in_theme_type == StringName() || in_theme_type == get_class_name() || in_theme_type == theme_type_variation) {
		const int *font_size = theme_font_size_override.getptr(in_name_arg);
		if (font_size && (*font_size) > 0) {
			return *font_size;
		}
	}

	if (theme_font_size_cache.has(in_theme_type) && theme_font_size_cache[in_theme_type].has(in_name_arg)) {
		return theme_font_size_cache[in_theme_type][in_name_arg];
	}

	Vector<StringName> theme_types;
	theme_owner->get_theme_type_dependencies(this, in_theme_type, theme_types);
	int font_size = theme_owner->get_theme_item_in_types(Theme::DATA_TYPE_FONT_SIZE, in_name_arg, theme_types);
	theme_font_size_cache[in_theme_type][in_name_arg] = font_size;
	return font_size;
}

Color Window::get_theme_color(const StringName &in_name_arg, const StringName &in_theme_type) const {
	ERR_READ_THREAD_GUARD_V(Color());
	if (!initialized) {
		PRINT_WARNING_ONCE(vformat("Attempting to access theme items too early in %s; prefer NOTIFICATION_POSTINITIALIZE and NOTIFICATION_THEME_CHANGED", get_description()));
	}

	if (in_theme_type == StringName() || in_theme_type == get_class_name() || in_theme_type == theme_type_variation) {
		const Color *color = theme_color_override.getptr(in_name_arg);
		if (color) {
			return *color;
		}
	}

	if (theme_color_cache.has(in_theme_type) && theme_color_cache[in_theme_type].has(in_name_arg)) {
		return theme_color_cache[in_theme_type][in_name_arg];
	}

	Vector<StringName> theme_types;
	theme_owner->get_theme_type_dependencies(this, in_theme_type, theme_types);
	Color color = theme_owner->get_theme_item_in_types(Theme::DATA_TYPE_COLOR, in_name_arg, theme_types);
	theme_color_cache[in_theme_type][in_name_arg] = color;
	return color;
}

int Window::get_theme_constant(const StringName &in_name_arg, const StringName &in_theme_type) const {
	ERR_READ_THREAD_GUARD_V(0);
	if (!initialized) {
		PRINT_WARNING_ONCE(vformat("Attempting to access theme items too early in %s; prefer NOTIFICATION_POSTINITIALIZE and NOTIFICATION_THEME_CHANGED", get_description()));
	}

	if (in_theme_type == StringName() || in_theme_type == get_class_name() || in_theme_type == theme_type_variation) {
		const int *constant = theme_constant_override.getptr(in_name_arg);
		if (constant) {
			return *constant;
		}
	}

	if (theme_constant_cache.has(in_theme_type) && theme_constant_cache[in_theme_type].has(in_name_arg)) {
		return theme_constant_cache[in_theme_type][in_name_arg];
	}

	Vector<StringName> theme_types;
	theme_owner->get_theme_type_dependencies(this, in_theme_type, theme_types);
	int constant = theme_owner->get_theme_item_in_types(Theme::DATA_TYPE_CONSTANT, in_name_arg, theme_types);
	theme_constant_cache[in_theme_type][in_name_arg] = constant;
	return constant;
}

Ref<AudioStream> Window::get_theme_sound(const StringName &in_name_arg, const StringName &in_theme_type) const {
	ERR_READ_THREAD_GUARD_V(Ref<AudioStream>());
	if (!initialized) {
		PRINT_WARNING_ONCE(vformat("Attempting to access theme items too early in %s; prefer NOTIFICATION_POSTINITIALIZE and NOTIFICATION_THEME_CHANGED", get_description()));
	}

	if (in_theme_type == StringName() || in_theme_type == get_class_name() || in_theme_type == theme_type_variation) {
		const Ref<AudioStream> *audio = theme_sound_override.getptr(in_name_arg);
		if (audio) {
			return *audio;
		}
	}

	if (theme_audio_cache.has(in_theme_type) && theme_audio_cache[in_theme_type].has(in_name_arg)) {
		return theme_audio_cache[in_theme_type][in_name_arg];
	}

	Vector<StringName> theme_types;
	theme_owner->get_theme_type_dependencies(this, in_theme_type, theme_types);
	Ref<AudioStream> audio = theme_owner->get_theme_item_in_types(Theme::DATA_TYPE_SOUND, in_name_arg, theme_types);
	theme_audio_cache[in_theme_type][in_name_arg] = audio;
	return audio;
}

Variant Window::get_theme_item(Theme::DataType in_data_type, const StringName &in_name_arg, const StringName &in_theme_type) const {
	switch (in_data_type) {
		case Theme::DATA_TYPE_COLOR:
			return get_theme_color(in_name_arg, in_theme_type);
		case Theme::DATA_TYPE_CONSTANT:
			return get_theme_constant(in_name_arg, in_theme_type);
		case Theme::DATA_TYPE_FONT:
			return get_theme_font(in_name_arg, in_theme_type);
		case Theme::DATA_TYPE_FONT_SIZE:
			return get_theme_font_size(in_name_arg, in_theme_type);
		case Theme::DATA_TYPE_ICON:
			return get_theme_icon(in_name_arg, in_theme_type);
		case Theme::DATA_TYPE_STYLEBOX:
			return get_theme_stylebox(in_name_arg, in_theme_type);
		case Theme::DATA_TYPE_SOUND:
			return get_theme_sound(in_name_arg, in_theme_type);
		case Theme::DATA_TYPE_MAX:
			break; // Can't happen, but silences warning.
	}

	return Variant();
}

#ifdef TOOLS_ENABLED
Ref<Texture2D> Window::get_editor_theme_icon(const StringName &in_name_arg) const {
	return get_theme_icon(in_name_arg, CACHED_NAME("EditorIcons"));
}
#endif

bool Window::has_theme_icon(const StringName &in_name_arg, const StringName &in_theme_type) const {
	ERR_READ_THREAD_GUARD_V(false);
	if (!initialized) {
		PRINT_WARNING_ONCE(vformat("Attempting to access theme items too early in %s; prefer NOTIFICATION_POSTINITIALIZE and NOTIFICATION_THEME_CHANGED", get_description()));
	}

	if (in_theme_type == StringName() || in_theme_type == get_class_name() || in_theme_type == theme_type_variation) {
		if (has_theme_icon_override(in_name_arg)) {
			return true;
		}
	}

	Vector<StringName> theme_types;
	theme_owner->get_theme_type_dependencies(this, in_theme_type, theme_types);
	return theme_owner->has_theme_item_in_types(Theme::DATA_TYPE_ICON, in_name_arg, theme_types);
}

bool Window::has_theme_stylebox(const StringName &in_name_arg, const StringName &in_theme_type) const {
	ERR_READ_THREAD_GUARD_V(false);
	if (!initialized) {
		PRINT_WARNING_ONCE(vformat("Attempting to access theme items too early in %s; prefer NOTIFICATION_POSTINITIALIZE and NOTIFICATION_THEME_CHANGED", get_description()));
	}

	if (in_theme_type == StringName() || in_theme_type == get_class_name() || in_theme_type == theme_type_variation) {
		if (has_theme_stylebox_override(in_name_arg)) {
			return true;
		}
	}

	Vector<StringName> theme_types;
	theme_owner->get_theme_type_dependencies(this, in_theme_type, theme_types);
	return theme_owner->has_theme_item_in_types(Theme::DATA_TYPE_STYLEBOX, in_name_arg, theme_types);
}

bool Window::has_theme_font(const StringName &in_name_arg, const StringName &in_theme_type) const {
	ERR_READ_THREAD_GUARD_V(false);
	if (!initialized) {
		PRINT_WARNING_ONCE(vformat("Attempting to access theme items too early in %s; prefer NOTIFICATION_POSTINITIALIZE and NOTIFICATION_THEME_CHANGED", get_description()));
	}

	if (in_theme_type == StringName() || in_theme_type == get_class_name() || in_theme_type == theme_type_variation) {
		if (has_theme_font_override(in_name_arg)) {
			return true;
		}
	}

	Vector<StringName> theme_types;
	theme_owner->get_theme_type_dependencies(this, in_theme_type, theme_types);
	return theme_owner->has_theme_item_in_types(Theme::DATA_TYPE_FONT, in_name_arg, theme_types);
}

bool Window::has_theme_font_size(const StringName &in_name_arg, const StringName &in_theme_type) const {
	ERR_READ_THREAD_GUARD_V(false);
	if (!initialized) {
		PRINT_WARNING_ONCE(vformat("Attempting to access theme items too early in %s; prefer NOTIFICATION_POSTINITIALIZE and NOTIFICATION_THEME_CHANGED", get_description()));
	}

	if (in_theme_type == StringName() || in_theme_type == get_class_name() || in_theme_type == theme_type_variation) {
		if (has_theme_font_size_override(in_name_arg)) {
			return true;
		}
	}

	Vector<StringName> theme_types;
	theme_owner->get_theme_type_dependencies(this, in_theme_type, theme_types);
	return theme_owner->has_theme_item_in_types(Theme::DATA_TYPE_FONT_SIZE, in_name_arg, theme_types);
}

bool Window::has_theme_color(const StringName &in_name_arg, const StringName &in_theme_type) const {
	ERR_READ_THREAD_GUARD_V(false);
	if (!initialized) {
		PRINT_WARNING_ONCE(vformat("Attempting to access theme items too early in %s; prefer NOTIFICATION_POSTINITIALIZE and NOTIFICATION_THEME_CHANGED", get_description()));
	}

	if (in_theme_type == StringName() || in_theme_type == get_class_name() || in_theme_type == theme_type_variation) {
		if (has_theme_color_override(in_name_arg)) {
			return true;
		}
	}

	Vector<StringName> theme_types;
	theme_owner->get_theme_type_dependencies(this, in_theme_type, theme_types);
	return theme_owner->has_theme_item_in_types(Theme::DATA_TYPE_COLOR, in_name_arg, theme_types);
}

bool Window::has_theme_constant(const StringName &in_name_arg, const StringName &in_theme_type) const {
	ERR_READ_THREAD_GUARD_V(false);
	if (!initialized) {
		PRINT_WARNING_ONCE(vformat("Attempting to access theme items too early in %s; prefer NOTIFICATION_POSTINITIALIZE and NOTIFICATION_THEME_CHANGED", get_description()));
	}

	if (in_theme_type == StringName() || in_theme_type == get_class_name() || in_theme_type == theme_type_variation) {
		if (has_theme_constant_override(in_name_arg)) {
			return true;
		}
	}

	Vector<StringName> theme_types;
	theme_owner->get_theme_type_dependencies(this, in_theme_type, theme_types);
	return theme_owner->has_theme_item_in_types(Theme::DATA_TYPE_CONSTANT, in_name_arg, theme_types);
}

bool Window::has_theme_sound(const StringName &in_name_arg, const StringName &in_theme_type) const {
	ERR_READ_THREAD_GUARD_V(false);
	if (!initialized) {
		PRINT_WARNING_ONCE(vformat("Attempting to access theme items too early in %s; prefer NOTIFICATION_POSTINITIALIZE and NOTIFICATION_THEME_CHANGED", get_description()));
	}

	if (in_theme_type == StringName() || in_theme_type == get_class_name() || in_theme_type == theme_type_variation) {
		if (has_theme_sound_override(in_name_arg)) {
			return true;
		}
	}

	Vector<StringName> theme_types;
	theme_owner->get_theme_type_dependencies(this, in_theme_type, theme_types);
	return theme_owner->has_theme_item_in_types(Theme::DATA_TYPE_SOUND, in_name_arg, theme_types);
}

/// Local property overrides.

void Window::add_theme_icon_override(const StringName &in_name_arg, const Ref<Texture2D> &in_icon) {
	ERR_MAIN_THREAD_GUARD;
	RETURN_IF(in_icon.is_null());

	if (theme_icon_override.has(in_name_arg)) {
		theme_icon_override[in_name_arg]->disconnect_changed(member_callable(this, &Window::_notify_theme_override_changed));
	}

	theme_icon_override[in_name_arg] = in_icon;
	theme_icon_override[in_name_arg]->connect_changed(member_callable(this, &Window::_notify_theme_override_changed), CONNECT_REFERENCE_COUNTED);
	_notify_theme_override_changed();
}

void Window::add_theme_style_override(const StringName &in_name_arg, const Ref<StyleBox> &in_style) {
	ERR_MAIN_THREAD_GUARD;
	RETURN_IF(in_style.is_null());

	if (theme_style_override.has(in_name_arg)) {
		theme_style_override[in_name_arg]->disconnect_changed(member_callable(this, &Window::_notify_theme_override_changed));
	}

	theme_style_override[in_name_arg] = in_style;
	theme_style_override[in_name_arg]->connect_changed(member_callable(this, &Window::_notify_theme_override_changed), CONNECT_REFERENCE_COUNTED);
	_notify_theme_override_changed();
}

void Window::add_theme_font_override(const StringName &in_name_arg, const Ref<Font> &in_font) {
	ERR_MAIN_THREAD_GUARD;
	RETURN_IF(in_font.is_null());

	if (theme_font_override.has(in_name_arg)) {
		theme_font_override[in_name_arg]->disconnect_changed(member_callable(this, &Window::_notify_theme_override_changed));
	}

	theme_font_override[in_name_arg] = in_font;
	theme_font_override[in_name_arg]->connect_changed(member_callable(this, &Window::_notify_theme_override_changed), CONNECT_REFERENCE_COUNTED);
	_notify_theme_override_changed();
}

void Window::add_theme_font_size_override(const StringName &in_name_arg, int in_font_size) {
	ERR_MAIN_THREAD_GUARD;
	theme_font_size_override[in_name_arg] = in_font_size;
	_notify_theme_override_changed();
}

void Window::add_theme_color_override(const StringName &in_name_arg, const Color &in_color) {
	ERR_MAIN_THREAD_GUARD;
	theme_color_override[in_name_arg] = in_color;
	_notify_theme_override_changed();
}

void Window::add_theme_constant_override(const StringName &in_name_arg, int in_constant) {
	ERR_MAIN_THREAD_GUARD;
	theme_constant_override[in_name_arg] = in_constant;
	_notify_theme_override_changed();
}

void Window::add_theme_sound_override(const StringName &in_name_arg, const Ref<AudioStream> &in_sound) {
	ERR_MAIN_THREAD_GUARD;
	theme_sound_override[in_name_arg] = in_sound;
	_notify_theme_override_changed();
}

void Window::remove_theme_icon_override(const StringName &in_name_arg) {
	ERR_MAIN_THREAD_GUARD;
	if (theme_icon_override.has(in_name_arg)) {
		theme_icon_override[in_name_arg]->disconnect_changed(member_callable(this, &Window::_notify_theme_override_changed));
	}

	theme_icon_override.erase(in_name_arg);
	_notify_theme_override_changed();
}

void Window::remove_theme_style_override(const StringName &in_name_arg) {
	ERR_MAIN_THREAD_GUARD;
	if (theme_style_override.has(in_name_arg)) {
		theme_style_override[in_name_arg]->disconnect_changed(member_callable(this, &Window::_notify_theme_override_changed));
	}

	theme_style_override.erase(in_name_arg);
	_notify_theme_override_changed();
}

void Window::remove_theme_font_override(const StringName &in_name_arg) {
	ERR_MAIN_THREAD_GUARD;
	if (theme_font_override.has(in_name_arg)) {
		theme_font_override[in_name_arg]->disconnect_changed(member_callable(this, &Window::_notify_theme_override_changed));
	}

	theme_font_override.erase(in_name_arg);
	_notify_theme_override_changed();
}

void Window::remove_theme_font_size_override(const StringName &in_name_arg) {
	ERR_MAIN_THREAD_GUARD;
	theme_font_size_override.erase(in_name_arg);
	_notify_theme_override_changed();
}

void Window::remove_theme_color_override(const StringName &in_name_arg) {
	ERR_MAIN_THREAD_GUARD;
	theme_color_override.erase(in_name_arg);
	_notify_theme_override_changed();
}

void Window::remove_theme_constant_override(const StringName &in_name_arg) {
	ERR_MAIN_THREAD_GUARD;
	theme_constant_override.erase(in_name_arg);
	_notify_theme_override_changed();
}

void Window::remove_theme_sound_override(const StringName &in_name_arg) {
	ERR_MAIN_THREAD_GUARD;
	theme_sound_override.erase(in_name_arg);
	_notify_theme_override_changed();
}

bool Window::has_theme_icon_override(const StringName &in_name_arg) const {
	ERR_READ_THREAD_GUARD_V(false);
	const Ref<Texture2D> *tex = theme_icon_override.getptr(in_name_arg);
	return tex != nullptr;
}

bool Window::has_theme_stylebox_override(const StringName &in_name_arg) const {
	ERR_READ_THREAD_GUARD_V(false);
	const Ref<StyleBox> *style = theme_style_override.getptr(in_name_arg);
	return style != nullptr;
}

bool Window::has_theme_font_override(const StringName &in_name_arg) const {
	ERR_READ_THREAD_GUARD_V(false);
	const Ref<Font> *font = theme_font_override.getptr(in_name_arg);
	return font != nullptr;
}

bool Window::has_theme_font_size_override(const StringName &in_name_arg) const {
	ERR_READ_THREAD_GUARD_V(false);
	const int *font_size = theme_font_size_override.getptr(in_name_arg);
	return font_size != nullptr;
}

bool Window::has_theme_color_override(const StringName &in_name_arg) const {
	ERR_READ_THREAD_GUARD_V(false);
	const Color *color = theme_color_override.getptr(in_name_arg);
	return color != nullptr;
}

bool Window::has_theme_constant_override(const StringName &in_name_arg) const {
	ERR_READ_THREAD_GUARD_V(false);
	const int *constant = theme_constant_override.getptr(in_name_arg);
	return constant != nullptr;
}

bool Window::has_theme_sound_override(const StringName &in_name_arg) const {
	ERR_READ_THREAD_GUARD_V(false);
	const Ref<AudioStream> *audio = theme_sound_override.getptr(in_name_arg);
	return audio != nullptr;
}

/// Default theme properties.

float Window::get_theme_default_base_scale() const {
	ERR_READ_THREAD_GUARD_V(0);
	return theme_owner->get_theme_default_base_scale();
}

Ref<Font> Window::get_theme_default_font() const {
	ERR_READ_THREAD_GUARD_V(Ref<Font>());
	return theme_owner->get_theme_default_font();
}

int Window::get_theme_default_font_size() const {
	ERR_READ_THREAD_GUARD_V(0);
	return theme_owner->get_theme_default_font_size();
}

/// Bulk actions.

void Window::begin_bulk_theme_override() {
	ERR_MAIN_THREAD_GUARD;
	bulk_theme_override = true;
}

void Window::end_bulk_theme_override() {
	ERR_MAIN_THREAD_GUARD;
	RETURN_IF(!bulk_theme_override);

	bulk_theme_override = false;
	_notify_theme_override_changed();
}

//

// The screen whose horizontal range holds the window, or else the nearest one.
Rect2i Window::_get_closest_screen_rect() const {
	const DisplaySystem *display = DisplaySystem::get_singleton();
	const int x = get_position().x;
	int closest_distance = 0x7FFFFFFF;
	Rect2i closest;
	for (int i = 0; i < display->get_screen_count(); i++) {
		const Rect2i screen(display->screen_get_position(i), display->screen_get_size(i));
		if (x >= screen.position.x && x < screen.position.x + screen.size.x) {
			return screen;
		}
		const int distance = x < screen.position.x ? screen.position.x - x : x - (screen.position.x + screen.size.x);
		if (distance < closest_distance) {
			closest_distance = distance;
			closest = screen;
		}
	}
	return closest;
}

Rect2i Window::get_parent_rect() const {
	ERR_READ_THREAD_GUARD_V(Rect2i());
	RETURN_VALUE_IF(!is_inside_stage(), Rect2i());
	if (!is_embedded()) {
		return _get_closest_screen_rect();
	}
	const Entity *parent_node = get_parent();
	RETURN_VALUE_IF_NULL(parent_node, Rect2i());
	const Viewport *host_viewport = parent_node->get_viewport();
	RETURN_VALUE_IF_NULL(host_viewport, Rect2i());
	return host_viewport->get_visible_rect();
}

void Window::set_clamp_to_embedder(bool in_enable) {
	ERR_MAIN_THREAD_GUARD;
	clamp_to_embedder = in_enable;
}

bool Window::is_clamped_to_embedder() const {
	ERR_READ_THREAD_GUARD_V(false);
	return clamp_to_embedder;
}

void Window::set_unparent_when_invisible(bool in_unparent) {
	unparent_when_invisible = in_unparent;
}

void Window::set_layout_direction(Window::LayoutDirection in_direction) {
	ERR_MAIN_THREAD_GUARD;
	RETURN_IF_BAD_INDEX(in_direction, LAYOUT_DIRECTION_MAX);

	layout_dir = in_direction;
	propagate_notification(Control::NOTIFICATION_LAYOUT_DIRECTION_CHANGED);
}

Window::LayoutDirection Window::get_layout_direction() const {
	ERR_READ_THREAD_GUARD_V(LAYOUT_DIRECTION_INHERITED);
	return layout_dir;
}

static bool project_forces_rtl() {
	return GET_PROJECT_SETTING_CACHED(bool, "internationalization/rendering/force_right_to_left_layout_direction");
}

// Reads a root layout direction setting: 1 is left to right, 2 right to left and 3 the system's locale.
// Anything else follows the window's own locale.
bool Window::_rtl_for_root_setting(int setting) const {
	switch (setting) {
		case 1:
			return false;
		case 2:
			return true;
		case 3:
			return TS->is_locale_right_to_left(OS::get_singleton()->get_locale());
		default:
			return TS->is_locale_right_to_left(_get_locale());
	}
}

bool Window::_inherited_layout_rtl() const {
#ifdef TOOLS_ENABLED
	if (is_part_of_edited_scene() && project_forces_rtl()) {
		return true;
	}
	// The edited scene's root previews the project's direction.
	if (is_inside_stage() && get_stage()->get_edited_scene_root() == this) {
		return _rtl_for_root_setting(GET_PROJECT_SETTING_CACHED(int, "internationalization/rendering/root_node_layout_direction"));
	}
#else
	if (project_forces_rtl()) {
		return true;
	}
#endif // TOOLS_ENABLED

	// The nearest parent with a direction decides, as long as it speaks the same language.
	const StringName domain = get_translation_domain();
	for (Entity *node = get_parent(); node && domain == node->get_translation_domain(); node = node->get_parent()) {
		if (const Control *control = Object::cast_to<Control>(node)) {
			return control->is_layout_rtl();
		}
		if (const Window *window = Object::cast_to<Window>(node)) {
			return window->is_layout_rtl();
		}
	}
	return _rtl_for_root_setting(root_layout_direction);
}

bool Window::is_layout_rtl() const {
	ERR_READ_THREAD_GUARD_V(false);
	switch (layout_dir) {
		case LAYOUT_DIRECTION_INHERITED:
			return _inherited_layout_rtl();
		case LAYOUT_DIRECTION_APPLICATION_LOCALE:
			return project_forces_rtl() || TS->is_locale_right_to_left(_get_locale());
		case LAYOUT_DIRECTION_SYSTEM_LOCALE:
			return project_forces_rtl() || TS->is_locale_right_to_left(OS::get_singleton()->get_locale());
		default:
			return layout_dir == LAYOUT_DIRECTION_RTL;
	}
}

Transform2D Window::get_final_transform() const {
	ERR_READ_THREAD_GUARD_V(Transform2D());
	return window_transform * stretch_transform * global_canvas_transform;
}

Transform2D Window::get_screen_transform_internal(bool in_absolute_position) const {
	ERR_READ_THREAD_GUARD_V(Transform2D());
	Transform2D embedder_transform;
	if (get_embedder()) {
		embedder_transform.translate_local(get_position());
		embedder_transform = get_embedder()->get_screen_transform_internal(in_absolute_position) * embedder_transform;
	} else if (in_absolute_position) {
		embedder_transform.translate_local(get_position());
	}
	return embedder_transform * get_final_transform();
}

// From this window's content to the space its position is given in.
Transform2D Window::_get_position_transform() const {
	Transform2D transform;
	transform.set_origin(get_position());
	return transform * get_final_transform();
}

Transform2D Window::get_popup_base_transform_native() const {
	ERR_READ_THREAD_GUARD_V(Transform2D());
	if (!DisplaySystem::get_singleton()->has_feature(DisplaySystemEnums::FEATURE_SUBWINDOWS)) {
		return Transform2D();
	}
	const Transform2D own = _get_position_transform();
	return get_embedder() ? get_embedder()->get_popup_base_transform_native() * own : own;
}

Transform2D Window::get_popup_base_transform() const {
	ERR_READ_THREAD_GUARD_V(Transform2D());
	// An embedding window draws its popups inside itself, in its own coordinates.
	if (is_embedding_subwindows()) {
		return Transform2D();
	}
	const Transform2D own = _get_position_transform();
	return get_embedder() ? get_embedder()->get_popup_base_transform() * own : own;
}

Viewport *Window::get_section_root_viewport() const {
	if (get_embedder()) {
		return get_embedder()->get_section_root_viewport();
	}
	if (is_inside_stage()) {
		// Native window.
		return Stage::get_singleton()->get_root();
	}
	Window *vp = const_cast<Window *>(this);
	return vp;
}

bool Window::is_attached_in_viewport() const {
	return get_embedder();
}

void Window::_update_mouse_over(Vector2 in_pos_arg) {
	if (!mouse_in_window) {
		if (is_embedded()) {
			mouse_in_window = true;
			_propagate_window_notification(this, NOTIFICATION_WM_MOUSE_ENTER);
		}
	}

	bool new_in = get_visible_rect().has_point(in_pos_arg);
	if (new_in == gui.mouse_in_viewport) {
		if (new_in) {
			Viewport::_update_mouse_over(in_pos_arg);
		}
		return;
	}

	if (new_in) {
		notification(NOTIFICATION_VP_MOUSE_ENTER);
		Viewport::_update_mouse_over(in_pos_arg);
	} else {
		Viewport::_mouse_leave_viewport();
	}
}

void Window::_mouse_leave_viewport() {
	Viewport::_mouse_leave_viewport();
	if (is_embedded()) {
		mouse_in_window = false;
		_propagate_window_notification(this, NOTIFICATION_WM_MOUSE_EXIT);
	}
}

// Gives the title to whoever draws it, and makes room for it.
void Window::_send_displayed_title() {
	if (embedder) {
		embedder->_sub_window_update(this);
		return;
	}
	if (window_id == DisplaySystemEnums::INVALID_WINDOW_ID) {
		return;
	}
	DisplaySystem *display = DisplaySystem::get_singleton();
	display->window_set_title(displayed_title, window_id);
	if (!keep_title_visible) {
		return;
	}
	const Size2i title_size = display->window_get_title_size(displayed_title, window_id);
	const Size2i size_limit = get_clamped_minimum_size();
	if (title_size.x > size_limit.x || title_size.y > size_limit.y) {
		_update_window_size();
	}
}

void Window::_update_displayed_title() {
	displayed_title = atr(title.is_empty() ? default_title : title);

#ifdef DEBUG_ENABLED
	const bool titles_running_project = window_id == DisplaySystemEnums::MAIN_WINDOW_ID && !Engine::get_singleton()->is_project_manager_hint();
	// A debug build runs slower, so the running project says that it is one.
	if (titles_running_project) {
		displayed_title = vformat("%s (DEBUG)", displayed_title);
	}
#endif // DEBUG_ENABLED

	_send_displayed_title();

#ifdef DEBUG_ENABLED
	if (EngineDebugger::get_singleton() && titles_running_project) {
		EngineDebugger::get_singleton()->send_message("window:title", { displayed_title });
	}
#endif // DEBUG_ENABLED

	update_configuration_warnings();
	queue_accessibility_update();
}

void Window::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_title", "title"), &Window::set_title);
	ClassRegistry::bind_method(D_METHOD("get_title"), &Window::get_title);

	ClassRegistry::bind_method(D_METHOD("set_initial_position", "initial_position"), &Window::set_initial_position);
	ClassRegistry::bind_method(D_METHOD("get_initial_position"), &Window::get_initial_position);

	ClassRegistry::bind_method(D_METHOD("set_current_screen", "index"), &Window::set_current_screen);
	ClassRegistry::bind_method(D_METHOD("get_current_screen"), &Window::get_current_screen);

	ClassRegistry::bind_method(D_METHOD("set_position", "position"), &Window::set_position);
	ClassRegistry::bind_method(D_METHOD("get_position"), &Window::get_position);
	ClassRegistry::bind_method(D_METHOD("move_to_center"), &Window::move_to_center);

	ClassRegistry::bind_method(D_METHOD("set_size", "size"), &Window::set_size);
	ClassRegistry::bind_method(D_METHOD("get_size"), &Window::get_size);
	ClassRegistry::bind_method(D_METHOD("reset_size"), &Window::reset_size);

	ClassRegistry::bind_method(D_METHOD("get_position_with_decorations"), &Window::get_position_with_decorations);
	ClassRegistry::bind_method(D_METHOD("get_size_with_decorations"), &Window::get_size_with_decorations);

	ClassRegistry::bind_method(D_METHOD("set_max_size", "max_size"), &Window::set_max_size);
	ClassRegistry::bind_method(D_METHOD("get_max_size"), &Window::get_max_size);

	ClassRegistry::bind_method(D_METHOD("set_min_size", "min_size"), &Window::set_min_size);
	ClassRegistry::bind_method(D_METHOD("get_min_size"), &Window::get_min_size);

	ClassRegistry::bind_method(D_METHOD("set_mode", "mode"), &Window::set_mode);
	ClassRegistry::bind_method(D_METHOD("get_mode"), &Window::get_mode);

	ClassRegistry::bind_method(D_METHOD("set_flag", "flag", "enabled"), &Window::set_flag);
	ClassRegistry::bind_method(D_METHOD("get_flag", "flag"), &Window::get_flag);

	ClassRegistry::bind_method(D_METHOD("set_hdr_output_requested", "requested"), &Window::set_hdr_output_requested);
	ClassRegistry::bind_method(D_METHOD("is_hdr_output_requested"), &Window::is_hdr_output_requested);
	ClassRegistry::bind_method(D_METHOD("get_output_max_linear_value"), &Window::get_output_max_linear_value);

	ClassRegistry::bind_method(D_METHOD("set_fullscreen_shortcut_enabled", "enabled"), &Window::set_fullscreen_shortcut_enabled);
	ClassRegistry::bind_method(D_METHOD("is_fullscreen_shortcut_enabled"), &Window::is_fullscreen_shortcut_enabled);

	ClassRegistry::bind_method(D_METHOD("is_maximize_allowed"), &Window::is_maximize_allowed);

	ClassRegistry::bind_method(D_METHOD("request_attention"), &Window::request_attention);

	ClassRegistry::bind_method(D_METHOD("set_taskbar_progress_value", "value"), &Window::set_taskbar_progress_value);
	ClassRegistry::bind_method(D_METHOD("set_taskbar_progress_state", "state"), &Window::set_taskbar_progress_state);

	ClassRegistry::bind_method(D_METHOD("set_visible", "visible"), &Window::set_visible);
	ClassRegistry::bind_method(D_METHOD("is_visible"), &Window::is_visible);

	ClassRegistry::bind_method(D_METHOD("hide"), &Window::hide);
	ClassRegistry::bind_method(D_METHOD("show"), &Window::show);

	ClassRegistry::bind_method(D_METHOD("set_transient", "transient"), &Window::set_transient);
	ClassRegistry::bind_method(D_METHOD("is_transient"), &Window::is_transient);

	ClassRegistry::bind_method(D_METHOD("set_transient_to_focused", "enable"), &Window::set_transient_to_focused);
	ClassRegistry::bind_method(D_METHOD("is_transient_to_focused"), &Window::is_transient_to_focused);

	ClassRegistry::bind_method(D_METHOD("set_exclusive", "exclusive"), &Window::set_exclusive);
	ClassRegistry::bind_method(D_METHOD("is_exclusive"), &Window::is_exclusive);

	ClassRegistry::bind_method(D_METHOD("set_unparent_when_invisible", "unparent"), &Window::set_unparent_when_invisible);

	ClassRegistry::bind_method(D_METHOD("can_draw"), &Window::can_draw);
	ClassRegistry::bind_method(D_METHOD("has_focus"), &Window::has_focus);
	ClassRegistry::bind_method(D_METHOD("grab_focus"), &Window::grab_focus);

	ClassRegistry::bind_method(D_METHOD("start_drag"), &Window::start_drag);
	ClassRegistry::bind_method(D_METHOD("start_resize", "edge"), &Window::start_resize);

	ClassRegistry::bind_method(D_METHOD("set_ime_active", "active"), &Window::set_ime_active);
	ClassRegistry::bind_method(D_METHOD("set_ime_position", "position"), &Window::set_ime_position);
	ClassRegistry::bind_method(D_METHOD("set_ime_rect", "rect"), &Window::set_ime_rect);

	ClassRegistry::bind_method(D_METHOD("is_embedded"), &Window::is_embedded);

	ClassRegistry::bind_method(D_METHOD("get_contents_minimum_size"), &Window::get_contents_minimum_size);

	ClassRegistry::bind_method(D_METHOD("set_force_native", "force_native"), &Window::set_force_native);
	ClassRegistry::bind_method(D_METHOD("get_force_native"), &Window::get_force_native);

	ClassRegistry::bind_method(D_METHOD("set_content_scale_size", "size"), &Window::set_content_scale_size);
	ClassRegistry::bind_method(D_METHOD("get_content_scale_size"), &Window::get_content_scale_size);

	ClassRegistry::bind_method(D_METHOD("set_content_scale_mode", "mode"), &Window::set_content_scale_mode);
	ClassRegistry::bind_method(D_METHOD("get_content_scale_mode"), &Window::get_content_scale_mode);

	ClassRegistry::bind_method(D_METHOD("set_content_scale_aspect", "aspect"), &Window::set_content_scale_aspect);
	ClassRegistry::bind_method(D_METHOD("get_content_scale_aspect"), &Window::get_content_scale_aspect);

	ClassRegistry::bind_method(D_METHOD("set_content_scale_stretch", "stretch"), &Window::set_content_scale_stretch);
	ClassRegistry::bind_method(D_METHOD("get_content_scale_stretch"), &Window::get_content_scale_stretch);

	ClassRegistry::bind_method(D_METHOD("set_nonclient_area", "area"), &Window::set_nonclient_area);
	ClassRegistry::bind_method(D_METHOD("get_nonclient_area"), &Window::get_nonclient_area);

	ClassRegistry::bind_method(D_METHOD("set_keep_title_visible", "title_visible"), &Window::set_keep_title_visible);
	ClassRegistry::bind_method(D_METHOD("get_keep_title_visible"), &Window::get_keep_title_visible);

	ClassRegistry::bind_method(D_METHOD("set_content_scale_factor", "factor"), &Window::set_content_scale_factor);
	ClassRegistry::bind_method(D_METHOD("get_content_scale_factor"), &Window::get_content_scale_factor);

	ClassRegistry::bind_method(D_METHOD("set_mouse_passthrough_polygon", "polygon"), &Window::set_mouse_passthrough_polygon);
	ClassRegistry::bind_method(D_METHOD("get_mouse_passthrough_polygon"), &Window::get_mouse_passthrough_polygon);

	ClassRegistry::bind_method(D_METHOD("set_wrap_controls", "enable"), &Window::set_wrap_controls);
	ClassRegistry::bind_method(D_METHOD("is_wrapping_controls"), &Window::is_wrapping_controls);
	ClassRegistry::bind_method(D_METHOD("child_controls_changed"), &Window::child_controls_changed);

	ClassRegistry::bind_method(D_METHOD("set_theme", "theme"), &Window::set_theme);
	ClassRegistry::bind_method(D_METHOD("get_theme"), &Window::get_theme);

	ClassRegistry::bind_method(D_METHOD("set_theme_type_variation", "theme_type"), &Window::set_theme_type_variation);
	ClassRegistry::bind_method(D_METHOD("get_theme_type_variation"), &Window::get_theme_type_variation);

	ClassRegistry::bind_method(D_METHOD("begin_bulk_theme_override"), &Window::begin_bulk_theme_override);
	ClassRegistry::bind_method(D_METHOD("end_bulk_theme_override"), &Window::end_bulk_theme_override);

	ClassRegistry::bind_method(D_METHOD("add_theme_icon_override", "name", "texture"), &Window::add_theme_icon_override);
	ClassRegistry::bind_method(D_METHOD("add_theme_stylebox_override", "name", "stylebox"), &Window::add_theme_style_override);
	ClassRegistry::bind_method(D_METHOD("add_theme_font_override", "name", "font"), &Window::add_theme_font_override);
	ClassRegistry::bind_method(D_METHOD("add_theme_font_size_override", "name", "font_size"), &Window::add_theme_font_size_override);
	ClassRegistry::bind_method(D_METHOD("add_theme_color_override", "name", "color"), &Window::add_theme_color_override);
	ClassRegistry::bind_method(D_METHOD("add_theme_constant_override", "name", "constant"), &Window::add_theme_constant_override);
	ClassRegistry::bind_method(D_METHOD("add_theme_sound_override", "name", "sound"), &Window::add_theme_sound_override);

	ClassRegistry::bind_method(D_METHOD("remove_theme_icon_override", "name"), &Window::remove_theme_icon_override);
	ClassRegistry::bind_method(D_METHOD("remove_theme_stylebox_override", "name"), &Window::remove_theme_style_override);
	ClassRegistry::bind_method(D_METHOD("remove_theme_font_override", "name"), &Window::remove_theme_font_override);
	ClassRegistry::bind_method(D_METHOD("remove_theme_font_size_override", "name"), &Window::remove_theme_font_size_override);
	ClassRegistry::bind_method(D_METHOD("remove_theme_color_override", "name"), &Window::remove_theme_color_override);
	ClassRegistry::bind_method(D_METHOD("remove_theme_constant_override", "name"), &Window::remove_theme_constant_override);
	ClassRegistry::bind_method(D_METHOD("remove_theme_sound_override", "name"), &Window::remove_theme_sound_override);

	ClassRegistry::bind_method(D_METHOD("get_theme_icon", "name", "theme_type"), &Window::get_theme_icon, DEFVAL(StringName()));
	ClassRegistry::bind_method(D_METHOD("get_theme_stylebox", "name", "theme_type"), &Window::get_theme_stylebox, DEFVAL(StringName()));
	ClassRegistry::bind_method(D_METHOD("get_theme_font", "name", "theme_type"), &Window::get_theme_font, DEFVAL(StringName()));
	ClassRegistry::bind_method(D_METHOD("get_theme_font_size", "name", "theme_type"), &Window::get_theme_font_size, DEFVAL(StringName()));
	ClassRegistry::bind_method(D_METHOD("get_theme_color", "name", "theme_type"), &Window::get_theme_color, DEFVAL(StringName()));
	ClassRegistry::bind_method(D_METHOD("get_theme_constant", "name", "theme_type"), &Window::get_theme_constant, DEFVAL(StringName()));
	ClassRegistry::bind_method(D_METHOD("get_theme_sound", "name", "theme_type"), &Window::get_theme_sound, DEFVAL(StringName()));

	ClassRegistry::bind_method(D_METHOD("has_theme_icon_override", "name"), &Window::has_theme_icon_override);
	ClassRegistry::bind_method(D_METHOD("has_theme_stylebox_override", "name"), &Window::has_theme_stylebox_override);
	ClassRegistry::bind_method(D_METHOD("has_theme_font_override", "name"), &Window::has_theme_font_override);
	ClassRegistry::bind_method(D_METHOD("has_theme_font_size_override", "name"), &Window::has_theme_font_size_override);
	ClassRegistry::bind_method(D_METHOD("has_theme_color_override", "name"), &Window::has_theme_color_override);
	ClassRegistry::bind_method(D_METHOD("has_theme_constant_override", "name"), &Window::has_theme_constant_override);
	ClassRegistry::bind_method(D_METHOD("has_theme_sound_override", "name"), &Window::has_theme_sound_override);

	ClassRegistry::bind_method(D_METHOD("has_theme_icon", "name", "theme_type"), &Window::has_theme_icon, DEFVAL(StringName()));
	ClassRegistry::bind_method(D_METHOD("has_theme_stylebox", "name", "theme_type"), &Window::has_theme_stylebox, DEFVAL(StringName()));
	ClassRegistry::bind_method(D_METHOD("has_theme_font", "name", "theme_type"), &Window::has_theme_font, DEFVAL(StringName()));
	ClassRegistry::bind_method(D_METHOD("has_theme_font_size", "name", "theme_type"), &Window::has_theme_font_size, DEFVAL(StringName()));
	ClassRegistry::bind_method(D_METHOD("has_theme_color", "name", "theme_type"), &Window::has_theme_color, DEFVAL(StringName()));
	ClassRegistry::bind_method(D_METHOD("has_theme_constant", "name", "theme_type"), &Window::has_theme_constant, DEFVAL(StringName()));
	ClassRegistry::bind_method(D_METHOD("has_theme_sound", "name", "theme_type"), &Window::has_theme_sound, DEFVAL(StringName()));

	ClassRegistry::bind_method(D_METHOD("get_theme_default_base_scale"), &Window::get_theme_default_base_scale);
	ClassRegistry::bind_method(D_METHOD("get_theme_default_font"), &Window::get_theme_default_font);
	ClassRegistry::bind_method(D_METHOD("get_theme_default_font_size"), &Window::get_theme_default_font_size);

	ClassRegistry::bind_method(D_METHOD("get_window_id"), &Window::get_window_id);

	ClassRegistry::bind_method(D_METHOD("set_accessibility_name", "name"), &Window::set_accessibility_name);
	ClassRegistry::bind_method(D_METHOD("get_accessibility_name"), &Window::get_accessibility_name);
	ClassRegistry::bind_method(D_METHOD("set_accessibility_description", "description"), &Window::set_accessibility_description);
	ClassRegistry::bind_method(D_METHOD("get_accessibility_description"), &Window::get_accessibility_description);

	ClassRegistry::bind_static_method("Window", D_METHOD("get_focused_window"), &Window::get_focused_window);

	ClassRegistry::bind_method(D_METHOD("set_layout_direction", "direction"), &Window::set_layout_direction);
	ClassRegistry::bind_method(D_METHOD("get_layout_direction"), &Window::get_layout_direction);
	ClassRegistry::bind_method(D_METHOD("is_layout_rtl"), &Window::is_layout_rtl);

	ClassRegistry::bind_method(D_METHOD("popup", "rect"), &Window::popup, DEFVAL(Rect2i()));
	ClassRegistry::bind_method(D_METHOD("popup_on_parent", "parent_rect"), &Window::popup_on_parent);
	ClassRegistry::bind_method(D_METHOD("popup_centered", "minsize"), &Window::popup_centered, DEFVAL(Size2i()));
	ClassRegistry::bind_method(D_METHOD("popup_centered_ratio", "ratio"), &Window::popup_centered_ratio, DEFVAL(0.8));
	ClassRegistry::bind_method(D_METHOD("popup_centered_clamped", "minsize", "fallback_ratio"), &Window::popup_centered_clamped, DEFVAL(Size2i()), DEFVAL(0.75));

	ClassRegistry::bind_method(D_METHOD("popup_exclusive", "from_node", "rect"), &Window::popup_exclusive, DEFVAL(Rect2i()));
	ClassRegistry::bind_method(D_METHOD("popup_exclusive_on_parent", "from_node", "parent_rect"), &Window::popup_exclusive_on_parent);
	ClassRegistry::bind_method(D_METHOD("popup_exclusive_centered", "from_node", "minsize"), &Window::popup_exclusive_centered, DEFVAL(Size2i()));
	ClassRegistry::bind_method(D_METHOD("popup_exclusive_centered_ratio", "from_node", "ratio"), &Window::popup_exclusive_centered_ratio, DEFVAL(0.8));
	ClassRegistry::bind_method(D_METHOD("popup_exclusive_centered_clamped", "from_node", "minsize", "fallback_ratio"), &Window::popup_exclusive_centered_clamped, DEFVAL(Size2i()), DEFVAL(0.75));

	// Keep the enum values in sync with the `Mode` enum.
	ADD_PROPERTY(PropertyInfo(Variant::INT, "mode", PROPERTY_HINT_ENUM, "Windowed,Minimized,Maximized,Fullscreen,Exclusive Fullscreen"), "set_mode", "get_mode");

	ADD_PROPERTY(PropertyInfo(Variant::STRING, "title"), "set_title", "get_title");

	// Keep the enum values in sync with the `WindowInitialPosition` enum.
	ADD_PROPERTY(PropertyInfo(Variant::INT, "initial_position", PROPERTY_HINT_ENUM, "Absolute,Center of Primary Screen,Center of Main Window Screen,Center of Other Screen,Center of Screen With Mouse Pointer,Center of Screen With Keyboard Focus"), "set_initial_position", "get_initial_position");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR2I, "position", PROPERTY_HINT_NONE, "suffix:px"), "set_position", "get_position");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR2I, "size", PROPERTY_HINT_NONE, "suffix:px"), "set_size", "get_size");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "current_screen", PROPERTY_HINT_RANGE, "0,64,1,or_greater"), "set_current_screen", "get_current_screen");
	ADD_PROPERTY(PropertyInfo(Variant::RECT2I, "nonclient_area", PROPERTY_HINT_NONE, ""), "set_nonclient_area", "get_nonclient_area");

	ADD_PROPERTY(PropertyInfo(Variant::PACKED_VECTOR2_ARRAY, "mouse_passthrough_polygon"), "set_mouse_passthrough_polygon", "get_mouse_passthrough_polygon");

	ADD_GROUP("Flags", "");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "visible"), "set_visible", "is_visible");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "wrap_controls"), "set_wrap_controls", "is_wrapping_controls");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "transient"), "set_transient", "is_transient");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "transient_to_focused"), "set_transient_to_focused", "is_transient_to_focused");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "exclusive"), "set_exclusive", "is_exclusive");
	ADD_PROPERTYI(PropertyInfo(Variant::BOOL, "unresizable"), "set_flag", "get_flag", FLAG_RESIZE_DISABLED);
	ADD_PROPERTYI(PropertyInfo(Variant::BOOL, "borderless"), "set_flag", "get_flag", FLAG_BORDERLESS);
	ADD_PROPERTYI(PropertyInfo(Variant::BOOL, "always_on_top"), "set_flag", "get_flag", FLAG_ALWAYS_ON_TOP);
	ADD_PROPERTYI(PropertyInfo(Variant::BOOL, "transparent"), "set_flag", "get_flag", FLAG_TRANSPARENT);
	ADD_PROPERTYI(PropertyInfo(Variant::BOOL, "unfocusable"), "set_flag", "get_flag", FLAG_NO_FOCUS);
	ADD_PROPERTYI(PropertyInfo(Variant::BOOL, "popup_window"), "set_flag", "get_flag", FLAG_POPUP);
	ADD_PROPERTYI(PropertyInfo(Variant::BOOL, "extend_to_title"), "set_flag", "get_flag", FLAG_EXTEND_TO_TITLE);
	ADD_PROPERTYI(PropertyInfo(Variant::BOOL, "mouse_passthrough"), "set_flag", "get_flag", FLAG_MOUSE_PASSTHROUGH);
	ADD_PROPERTYI(PropertyInfo(Variant::BOOL, "sharp_corners"), "set_flag", "get_flag", FLAG_SHARP_CORNERS);
	ADD_PROPERTYI(PropertyInfo(Variant::BOOL, "exclude_from_capture"), "set_flag", "get_flag", FLAG_EXCLUDE_FROM_CAPTURE);
	ADD_PROPERTYI(PropertyInfo(Variant::BOOL, "popup_wm_hint"), "set_flag", "get_flag", FLAG_POPUP_WM_HINT);
	ADD_PROPERTYI(PropertyInfo(Variant::BOOL, "minimize_disabled"), "set_flag", "get_flag", FLAG_MINIMIZE_DISABLED);
	ADD_PROPERTYI(PropertyInfo(Variant::BOOL, "maximize_disabled"), "set_flag", "get_flag", FLAG_MAXIMIZE_DISABLED);
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "fullscreen_shortcut_enabled"), "set_fullscreen_shortcut_enabled", "is_fullscreen_shortcut_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "force_native"), "set_force_native", "get_force_native");

	ADD_GROUP("Limits", "");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR2I, "min_size", PROPERTY_HINT_NONE, "suffix:px"), "set_min_size", "get_min_size");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR2I, "max_size", PROPERTY_HINT_NONE, "suffix:px"), "set_max_size", "get_max_size");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "keep_title_visible"), "set_keep_title_visible", "get_keep_title_visible");

	ADD_GROUP("Content Scale", "content_scale_");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR2I, "content_scale_size"), "set_content_scale_size", "get_content_scale_size");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "content_scale_mode", PROPERTY_HINT_ENUM, "Disabled,Canvas Items,Viewport"), "set_content_scale_mode", "get_content_scale_mode");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "content_scale_aspect", PROPERTY_HINT_ENUM, "Ignore,Keep,Keep Width,Keep Height,Expand"), "set_content_scale_aspect", "get_content_scale_aspect");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "content_scale_stretch", PROPERTY_HINT_ENUM, "Fractional,Integer"), "set_content_scale_stretch", "get_content_scale_stretch");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "content_scale_factor", PROPERTY_HINT_RANGE, "0.5,8.0,0.01"), "set_content_scale_factor", "get_content_scale_factor");

	ADD_GROUP("HDR Output", "hdr_output_");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "hdr_output_requested"), "set_hdr_output_requested", "is_hdr_output_requested");

	ADD_GROUP("Accessibility", "accessibility_");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "accessibility_name"), "set_accessibility_name", "get_accessibility_name");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "accessibility_description"), "set_accessibility_description", "get_accessibility_description");

	ADD_GROUP("Theme", "theme_");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "theme", PROPERTY_HINT_RESOURCE_TYPE, Theme::get_static_class_name()), "set_theme", "get_theme");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "theme_type_variation", PROPERTY_HINT_ENUM_SUGGESTION), "set_theme_type_variation", "get_theme_type_variation");

	ADD_SIGNAL(MethodInfo("window_input", PropertyInfo(Variant::OBJECT, "event", PROPERTY_HINT_RESOURCE_TYPE, InputEvent::get_static_class_name())));
	ADD_SIGNAL(MethodInfo("nonclient_window_input", PropertyInfo(Variant::OBJECT, "event", PROPERTY_HINT_RESOURCE_TYPE, InputEvent::get_static_class_name())));
	ADD_SIGNAL(MethodInfo("files_dropped", PropertyInfo(Variant::PACKED_STRING_ARRAY, "files")));
	ADD_SIGNAL(MethodInfo("mouse_entered"));
	ADD_SIGNAL(MethodInfo("mouse_exited"));
	ADD_SIGNAL(MethodInfo("focus_entered"));
	ADD_SIGNAL(MethodInfo("focus_exited"));
	ADD_SIGNAL(MethodInfo("close_requested"));
	ADD_SIGNAL(MethodInfo("go_back_requested"));
	ADD_SIGNAL(MethodInfo("visibility_changed"));
	ADD_SIGNAL(MethodInfo("about_to_popup"));
	ADD_SIGNAL(MethodInfo("theme_changed"));
	ADD_SIGNAL(MethodInfo("dpi_changed"));
	ADD_SIGNAL(MethodInfo("titlebar_changed"));
	ADD_SIGNAL(MethodInfo("title_changed"));
	ADD_SIGNAL(MethodInfo("output_max_linear_value_changed", PropertyInfo(Variant::FLOAT, "output_max_linear_value")));

	BIND_CONSTANT(NOTIFICATION_VISIBILITY_CHANGED);
	BIND_CONSTANT(NOTIFICATION_THEME_CHANGED);

	BIND_ENUM_VALUE(MODE_WINDOWED);
	BIND_ENUM_VALUE(MODE_MINIMIZED);
	BIND_ENUM_VALUE(MODE_MAXIMIZED);
	BIND_ENUM_VALUE(MODE_FULLSCREEN);
	BIND_ENUM_VALUE(MODE_EXCLUSIVE_FULLSCREEN);

	BIND_ENUM_VALUE(FLAG_RESIZE_DISABLED);
	BIND_ENUM_VALUE(FLAG_BORDERLESS);
	BIND_ENUM_VALUE(FLAG_ALWAYS_ON_TOP);
	BIND_ENUM_VALUE(FLAG_TRANSPARENT);
	BIND_ENUM_VALUE(FLAG_NO_FOCUS);
	BIND_ENUM_VALUE(FLAG_POPUP);
	BIND_ENUM_VALUE(FLAG_EXTEND_TO_TITLE);
	BIND_ENUM_VALUE(FLAG_MOUSE_PASSTHROUGH);
	BIND_ENUM_VALUE(FLAG_SHARP_CORNERS);
	BIND_ENUM_VALUE(FLAG_EXCLUDE_FROM_CAPTURE);
	BIND_ENUM_VALUE(FLAG_POPUP_WM_HINT);
	BIND_ENUM_VALUE(FLAG_MINIMIZE_DISABLED);
	BIND_ENUM_VALUE(FLAG_MAXIMIZE_DISABLED);
	BIND_ENUM_VALUE(FLAG_MAX);

	BIND_ENUM_VALUE(CONTENT_SCALE_MODE_DISABLED);
	BIND_ENUM_VALUE(CONTENT_SCALE_MODE_CANVAS_ITEMS);
	BIND_ENUM_VALUE(CONTENT_SCALE_MODE_VIEWPORT);

	BIND_ENUM_VALUE(CONTENT_SCALE_ASPECT_IGNORE);
	BIND_ENUM_VALUE(CONTENT_SCALE_ASPECT_KEEP);
	BIND_ENUM_VALUE(CONTENT_SCALE_ASPECT_KEEP_WIDTH);
	BIND_ENUM_VALUE(CONTENT_SCALE_ASPECT_KEEP_HEIGHT);
	BIND_ENUM_VALUE(CONTENT_SCALE_ASPECT_EXPAND);

	BIND_ENUM_VALUE(CONTENT_SCALE_STRETCH_FRACTIONAL);
	BIND_ENUM_VALUE(CONTENT_SCALE_STRETCH_INTEGER);

	BIND_ENUM_VALUE(LAYOUT_DIRECTION_INHERITED);
	BIND_ENUM_VALUE(LAYOUT_DIRECTION_APPLICATION_LOCALE);
	BIND_ENUM_VALUE(LAYOUT_DIRECTION_LTR);
	BIND_ENUM_VALUE(LAYOUT_DIRECTION_RTL);
	BIND_ENUM_VALUE(LAYOUT_DIRECTION_SYSTEM_LOCALE);
	BIND_ENUM_VALUE(LAYOUT_DIRECTION_MAX);

	BIND_ENUM_VALUE(WINDOW_INITIAL_POSITION_ABSOLUTE);
	BIND_ENUM_VALUE(WINDOW_INITIAL_POSITION_CENTER_PRIMARY_SCREEN);
	BIND_ENUM_VALUE(WINDOW_INITIAL_POSITION_CENTER_MAIN_WINDOW_SCREEN);
	BIND_ENUM_VALUE(WINDOW_INITIAL_POSITION_CENTER_OTHER_SCREEN);
	BIND_ENUM_VALUE(WINDOW_INITIAL_POSITION_CENTER_SCREEN_WITH_MOUSE_FOCUS);
	BIND_ENUM_VALUE(WINDOW_INITIAL_POSITION_CENTER_SCREEN_WITH_KEYBOARD_FOCUS);

	ORBLIT_VIRTUAL_BIND(_get_contents_minimum_size);

	BIND_THEME_ITEM(Theme::DATA_TYPE_STYLEBOX, Window, embedded_border);
	BIND_THEME_ITEM(Theme::DATA_TYPE_STYLEBOX, Window, embedded_unfocused_border);

	BIND_THEME_ITEM(Theme::DATA_TYPE_FONT, Window, title_font);
	BIND_THEME_ITEM(Theme::DATA_TYPE_FONT_SIZE, Window, title_font_size);
	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, Window, title_color);
	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, Window, title_height);
	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, Window, title_outline_modulate);
	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, Window, title_outline_size);

	BIND_THEME_ITEM(Theme::DATA_TYPE_ICON, Window, close);
	BIND_THEME_ITEM(Theme::DATA_TYPE_ICON, Window, close_pressed);
	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, Window, close_h_offset);
	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, Window, close_v_offset);

	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, Window, resize_margin);
}

Window::Window() {
	RenderingSystem *rendering_system = RenderingSystem::get_singleton();
	if (rendering_system) {
		max_size = rendering_system->get_maximum_viewport_size();
		max_size_used = max_size; // Update max_size_used.
	}

	theme_owner = heap_new(ThemeOwner(this));
	RS::get_singleton()->viewport_set_update_mode(get_viewport_rid(), RenderingSystemEnums::VIEWPORT_UPDATE_DISABLED);
}

template <typename Map>
void Window::_disconnect_overrides(const Map &overrides) {
	for (const auto &entry : overrides) {
		entry.value->disconnect_changed(member_callable(this, &Window::_notify_theme_override_changed));
	}
}

Window::~Window() {
	if (focused_window == this) {
		focused_window = nullptr;
	}
	heap_delete(theme_owner);

	// Disconnected while the window is still whole, ahead of the cleanup in Object.
	_disconnect_overrides(theme_icon_override);
	_disconnect_overrides(theme_style_override);
	_disconnect_overrides(theme_font_override);
}
