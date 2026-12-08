/**************************************************************************/
/*  editor_switcher.cpp                                                   */

#include "editor_switcher.h"

#include "core/input/shortcut.h"
#include "core/io/config_file.h"
#include "core/object/callable_mp.h"
#include "core/os/keyboard.h"
#include "editor/editor_string_names.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "scene/ui/box_container.h"
#include "scene/ui/label.h"
#include "scene/ui/margin_container.h"
#include "scene/ui/panel_container.h"
#include "scene/ui/popup.h"
#include "scene/ui/tab_container.h"
#include "scene/ui/texture_rect.h"

// The design groups the screens into places. The dock name is not translated, so
// the table does not depend on the language. A screen with no entry gets a place
// of its own, named after its tab.
struct PlaceSpec {
	const char *title;
	const char *subtitle;
	const char *shortcut;
	const char *icon;
	const char *screens[2];
	// A place that pairs its two screens also offers them side by side.
	bool pairs;
	// A place whose one screen holds a visual and a code editor offers a toggle for them.
	bool script_modes;
};

static const PlaceSpec PLACE_SPECS[] = {
	{ TTRC("World"), TTRC("Build and arrange your world, in 2D or 3D."), "editor/place_world", "Environment", { "2D", "3D" }, true, false },
	{ TTRC("Logic"), TTRC("Write the rules of your game."), "editor/place_logic", "Script", { "Script", nullptr }, false, true },
	{ TTRC("Game"), TTRC("Play the game and watch it while it runs."), "editor/place_game", "Game", { "Game", nullptr }, false, false },
};

// Keeps each side of the Both screen wide enough to use.
static constexpr int BOTH_GAP = 8;
static constexpr int BOTH_LEAST = 256;
static const char *const BOTH_LEFT_KEY = "both_left_screen";
static const char *const BOTH_RATIO_KEY = "both_ratio";

static const PlaceSpec *_get_spec(const String &in_screen) {
	for (const PlaceSpec &spec : PLACE_SPECS) {
		for (const char *screen : spec.screens) {
			if (screen != nullptr && in_screen == screen) {
				return &spec;
			}
		}
	}
	return nullptr;
}

static Label *_make_label(const String &in_text, const StringName &in_variation) {
	Label *label = heap_new(Label(in_text));
	label->set_theme_type_variation(in_variation);
	label->set_vertical_alignment(VERTICAL_ALIGNMENT_CENTER);
	label->set_mouse_filter(Control::MOUSE_FILTER_IGNORE);
	return label;
}

// A button draws no children of its own, so the row of content fills it by anchors.
static HBoxContainer *_fill_with_row(Control *in_host, int in_pad) {
	MarginContainer *margin = heap_new(MarginContainer);
	margin->set_mouse_filter(Control::MOUSE_FILTER_IGNORE);
	margin->add_theme_constant_override("margin_left", EDSCALE_RND(in_pad));
	margin->add_theme_constant_override("margin_right", EDSCALE_RND(in_pad));
	in_host->add_child(margin);
	margin->set_anchors_and_offsets_preset(Control::PRESET_FULL_RECT);

	HBoxContainer *row = heap_new(HBoxContainer);
	row->set_mouse_filter(Control::MOUSE_FILTER_IGNORE);
	row->add_theme_constant_override("separation", EDSCALE_RND(10));
	margin->add_child(row);
	return row;
}

static TextureRect *_make_icon(const Ref<Texture2D> &in_icon, const Color &in_tint) {
	TextureRect *icon = heap_new(TextureRect);
	icon->set_texture(in_icon);
	icon->set_stretch_mode(TextureRect::STRETCH_KEEP_CENTERED);
	icon->set_self_modulate(in_tint);
	icon->set_mouse_filter(Control::MOUSE_FILTER_IGNORE);
	return icon;
}

Vector<EditorSwitcher::Place> EditorSwitcher::_get_places() const {
	Vector<Place> places;
	for (int i = 0; i < tabs->get_tab_count(); i++) {
		if (tabs->is_tab_hidden(i)) {
			continue;
		}
		const PlaceSpec *spec = _get_spec(tabs->get_tab_control(i)->get_name());
		const String title = spec != nullptr ? TTR(spec->title) : tabs->get_tab_title(i);
		int at = 0;
		while (at < places.size() && places[at].title != title) {
			at++;
		}
		if (at == places.size()) {
			Place place;
			place.title = title;
			place.icon = spec != nullptr ? get_editor_theme_icon(spec->icon) : tabs->get_tab_icon(i);
			if (spec != nullptr) {
				place.subtitle = TTR(spec->subtitle);
				place.shortcut = spec->shortcut;
				place.pairs = spec->pairs;
				place.script_modes = spec->script_modes;
			}
			places.push_back(place);
		}
		places.write[at].screens.push_back(i);
	}
	return places;
}

int EditorSwitcher::_get_target(const Place &in_place_arg) const {
	const int *last = last_screen.getptr(in_place_arg.title);
	return last != nullptr && in_place_arg.screens.has(*last) ? *last : in_place_arg.screens[0];
}

static String _get_script_mode_title(LogicModes::Mode in_mode) {
	switch (in_mode) {
		case LogicModes::MODE_VISUAL:
			return TTR("Visual");
		case LogicModes::MODE_CODE:
			return TTR("Code");
		default:
			return String();
	}
}

String EditorSwitcher::_get_mode_title(const Place &in_place_arg) const {
	if (in_place_arg.script_modes && logic_modes != nullptr) {
		return _get_script_mode_title(logic_modes->get_mode());
	}
	if (in_place_arg.screens.size() < 2) {
		return String();
	}
	return tabs->get_side_tab() >= 0 ? TTR("Both") : tabs->get_tab_title(tabs->get_current_tab());
}

void EditorSwitcher::update_header() {
	const int current = tabs->get_current_tab();
	Place place;
	for (const Place &candidate : _get_places()) {
		if (candidate.screens.has(current)) {
			place = candidate;
		}
	}
	place_icon->set_texture(place.icon);
	place_icon->set_self_modulate(get_theme_color(CACHED_NAME("accent_color"), EditorStringName(Editor)));
	place_title->set_text(place.title);
	const String mode = _get_mode_title(place);
	mode_title->set_text(mode.is_empty() ? String() : vformat(U"· %s", mode));
	chevron->set_texture(get_editor_theme_icon(CACHED_NAME("GuiDropdown")));
}

void EditorSwitcher::_on_tab_changed() {
	const int current = tabs->get_current_tab();
	for (const Place &place : _get_places()) {
		if (place.screens.has(current)) {
			last_screen[place.title] = current;
		}
	}
	update_header();
}

void EditorSwitcher::_open_screen(int in_screen) {
	popup->hide();
	tabs->set_side_tab(-1);
	tabs->set_current_tab(in_screen);
	update_header();
}

// The first screen of the place goes on the left and the second on the right.
void EditorSwitcher::_open_both(int in_left_arg, int in_right_arg) {
	popup->hide();
	tabs->set_current_tab(in_right_arg);
	_show_pair(in_left_arg);
}

void EditorSwitcher::_show_pair(int in_left_arg) {
	tabs->set_side_tab(in_left_arg, EDSCALE_RND(BOTH_GAP), EDSCALE_RND(BOTH_LEAST));
	update_header();
}

void EditorSwitcher::save_both_to_config(Ref<ConfigFile> in_config, const String &in_section) const {
	in_config->set_value(in_section, BOTH_RATIO_KEY, tabs->get_side_ratio());
	const int left = tabs->get_side_tab();
	if (left >= 0) {
		in_config->set_value(in_section, BOTH_LEFT_KEY, String(tabs->get_tab_control(left)->get_name()));
	} else if (in_config->has_section_key(in_section, BOTH_LEFT_KEY)) {
		in_config->erase_section_key(in_section, BOTH_LEFT_KEY);
	}
}

// Only the screens of the place that the current screen belongs to can pair.
void EditorSwitcher::load_both_from_config(Ref<ConfigFile> in_config, const String &in_section) {
	tabs->set_side_ratio(in_config->get_value(in_section, BOTH_RATIO_KEY, 0.5));
	const String left = in_config->get_value(in_section, BOTH_LEFT_KEY, String());
	const int current = tabs->get_current_tab();
	for (const Place &place : _get_places()) {
		if (!place.pairs || !place.screens.has(current)) {
			continue;
		}
		for (const int screen : place.screens) {
			if (screen != current && String(tabs->get_tab_control(screen)->get_name()) == left) {
				_show_pair(screen);
			}
		}
	}
}

void EditorSwitcher::_open_logic(int in_screen, int in_mode) {
	_open_screen(in_screen);
	logic_modes->show_mode(LogicModes::Mode(in_mode));
}

static HBoxContainer *_make_segment_group(HBoxContainer *in_row_arg) {
	PanelContainer *group = heap_new(PanelContainer);
	group->set_theme_type_variation("SwitcherSegments");
	group->set_v_size_flags(Control::SIZE_SHRINK_CENTER);
	in_row_arg->add_child(group);
	HBoxContainer *segments = heap_new(HBoxContainer);
	group->add_child(segments);
	return segments;
}

static Button *_make_segment(const String &in_text, bool in_lit) {
	Button *segment = heap_new(Button);
	segment->set_theme_type_variation("SwitcherSegment");
	segment->set_toggle_mode(true);
	segment->set_pressed_no_signal(in_lit);
	segment->set_text(in_text);
	return segment;
}

void EditorSwitcher::_add_script_modes(HBoxContainer *in_row_arg, const Place &in_place_arg, int in_current) {
	HBoxContainer *segments = _make_segment_group(in_row_arg);
	const bool here = in_place_arg.screens.has(in_current);
	for (const LogicModes::Mode mode : { LogicModes::MODE_VISUAL, LogicModes::MODE_CODE }) {
		Button *segment = _make_segment(_get_script_mode_title(mode), here && logic_modes->get_mode() == mode);
		segment->connect(SCENE_NAME(pressed), member_callable(this, &EditorSwitcher::_open_logic).bind(_get_target(in_place_arg), mode));
		segments->add_child(segment);
	}
}

void EditorSwitcher::_add_segments(HBoxContainer *in_row_arg, const Place &in_place_arg, int in_current) {
	if (in_place_arg.script_modes && logic_modes != nullptr) {
		_add_script_modes(in_row_arg, in_place_arg, in_current);
		return;
	}
	if (in_place_arg.screens.size() < 2) {
		return;
	}
	HBoxContainer *segments = _make_segment_group(in_row_arg);

	const bool is_paired = tabs->get_side_tab() >= 0;
	for (const int screen : in_place_arg.screens) {
		Button *segment = _make_segment(tabs->get_tab_title(screen), screen == in_current && !is_paired);
		segment->set_button_icon(tabs->get_tab_icon(screen));
		segment->connect(SCENE_NAME(pressed), member_callable(this, &EditorSwitcher::_open_screen).bind(screen));
		segments->add_child(segment);
	}
	if (in_place_arg.pairs) {
		Button *both = _make_segment(TTRC("Both"), in_place_arg.screens.has(in_current) && is_paired);
		both->set_button_icon(get_editor_theme_icon(CACHED_NAME("Panels2")));
		both->connect(SCENE_NAME(pressed), member_callable(this, &EditorSwitcher::_open_both).bind(in_place_arg.screens[0], in_place_arg.screens[1]));
		segments->add_child(both);
	}
}

Button *EditorSwitcher::_make_row(const Place &in_place_arg, int in_current) {
	const bool is_current = in_place_arg.screens.has(in_current);
	Button *row = heap_new(Button);
	row->set_theme_type_variation("SwitcherRow");
	row->set_toggle_mode(true);
	row->set_pressed_no_signal(is_current);
	row->set_custom_minimum_size(Size2(0, 52) * EDSCALE);
	row->set_accessibility_name(in_place_arg.title);
	row->connect(SCENE_NAME(pressed), member_callable(this, &EditorSwitcher::_open_screen).bind(_get_target(in_place_arg)));

	HBoxContainer *content = _fill_with_row(row, 12);
	const Color tint = is_current ? get_theme_color(CACHED_NAME("accent_color"), EditorStringName(Editor)) : get_theme_color(SCENE_NAME(font_color), CACHED_NAME("SwitcherRow"));
	content->add_child(_make_icon(in_place_arg.icon, tint));

	VBoxContainer *words = heap_new(VBoxContainer);
	words->set_h_size_flags(SIZE_EXPAND_FILL);
	words->set_alignment(BoxContainer::ALIGNMENT_CENTER);
	words->set_mouse_filter(Control::MOUSE_FILTER_IGNORE);
	words->add_theme_constant_override("separation", 0);
	words->add_child(_make_label(in_place_arg.title, "SwitcherTitle"));
	words->add_child(_make_label(in_place_arg.subtitle, "SwitcherNote"));
	content->add_child(words);

	_add_segments(content, in_place_arg, in_current);

	const String hint = in_place_arg.shortcut.is_empty() ? String() : keycode_compact_text(ED_GET_SHORTCUT(in_place_arg.shortcut)->get_as_text());
	Label *key = _make_label(hint, "SwitcherKey");
	key->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_RIGHT);
	key->set_custom_minimum_size(Size2(40, 0) * EDSCALE);
	content->add_child(key);
	return row;
}

// The list is built each time it opens, so a screen a plugin adds or hides shows at once.
void EditorSwitcher::_fill_rows() {
	while (rows->get_child_count() > 0) {
		Entity *old = rows->get_child(0);
		rows->remove_child(old);
		old->queue_destroy();
	}
	const int current = tabs->get_current_tab();
	for (const Place &place : _get_places()) {
		rows->add_child(_make_row(place, current));
	}
}

void EditorSwitcher::pressed() {
	if (popup->is_visible()) {
		popup->hide();
		return;
	}
	_fill_rows();
	const int width = EDSCALE_RND(584);
	const Rect2 host = get_global_rect();
	popup->set_min_size(Size2i(width, 0));
	popup->popup_on_parent(Rect2i(int(host.position.x + (host.size.x - width) / 2), int(host.get_end().y) + EDSCALE_RND(6), width, 0));
}

void EditorSwitcher::shortcut_input(const Ref<InputEvent> &in_event) {
	if (!in_event->is_pressed() || in_event->is_echo()) {
		return;
	}
	for (const Place &place : _get_places()) {
		if (!place.shortcut.is_empty() && ED_IS_SHORTCUT(place.shortcut, in_event)) {
			_open_screen(_get_target(place));
			get_viewport()->set_input_as_handled();
			return;
		}
	}
}

void EditorSwitcher::set_logic_modes(LogicModes *in_modes) {
	logic_modes = in_modes;
	logic_modes->set_mode_listener(member_callable(this, &EditorSwitcher::update_header));
	update_header();
}

void EditorSwitcher::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_THEME_CHANGED: {
			update_header();
		} break;
	}
}

EditorSwitcher::EditorSwitcher(TabContainer *in_tabs) :
		tabs(in_tabs) {
	set_theme_type_variation("HeaderSwitcher");
	set_toggle_mode(true);
	set_action_mode(ACTION_MODE_BUTTON_PRESS);
	set_focus_mode(FOCUS_ACCESSIBILITY);
	// Wide enough for the icon, "World · Both" and the chevron, so the header row stays short.
	set_custom_minimum_size(Size2(170, 36) * EDSCALE);
	set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	set_accessibility_name(TTRC("Main screen"));
	set_shortcut_input_enabled(true);

	HBoxContainer *content = _fill_with_row(this, 14);
	content->add_theme_constant_override("separation", EDSCALE_RND(6));
	place_icon = _make_icon(Ref<Texture2D>(), Color(1, 1, 1));
	place_title = _make_label(String(), "SwitcherPlace");
	mode_title = _make_label(String(), "SwitcherMode");
	mode_title->set_h_size_flags(SIZE_EXPAND_FILL);
	chevron = _make_icon(Ref<Texture2D>(), Color(1, 1, 1));
	content->add_child(place_icon);
	content->add_child(place_title);
	content->add_child(mode_title);
	content->add_child(chevron);

	popup = heap_new(PopupPanel);
	popup->set_theme_type_variation("SwitcherPopup");
	add_child(popup);
	rows = heap_new(VBoxContainer);
	rows->add_theme_constant_override("separation", EDSCALE_RND(4));
	popup->add_child(rows);

	popup->connect("popup_hide", member_callable(static_cast<BaseButton *>(this), &BaseButton::set_pressed).bind(false));
	// The dock code restores the saved screen with the container's signals blocked, so listen to the bar.
	tabs->get_tab_bar()->connect("tab_changed", member_callable(this, &EditorSwitcher::_on_tab_changed).unbind(1));
}
