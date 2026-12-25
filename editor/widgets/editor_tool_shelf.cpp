/**************************************************************************/
/*  editor_tool_shelf.cpp                                                 */

#include "editor/widgets/editor_tool_shelf.h"

#include "core/object/callable_mp.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "editor/widgets/editor_toolbar_group.h"
#include "scene/ui/box_container.h"
#include "scene/ui/check_button.h"
#include "scene/ui/label.h"
#include "scene/ui/menu_button.h"
#include "scene/ui/popup.h"
#include "scene/ui/popup_menu.h"
#include "scene/ui/texture_rect.h"

static constexpr int ROW_WIDTH = 250;
static constexpr int ICON_SIZE = 16;
static constexpr int POPUP_GAP = 8;

static EditorToolbarGroup *_get_pill(const Control *in_control) {
	for (Entity *entity = in_control->get_parent(); entity; entity = entity->get_parent()) {
		EditorToolbarGroup *pill = Object::cast_to<EditorToolbarGroup>(entity);
		if (pill) {
			return pill;
		}
	}
	return nullptr;
}

static bool _takes_key(const Button *in_button, const Ref<InputEvent> &in_event) {
	const Ref<Shortcut> shortcut = in_button->get_shortcut();
	return in_button->is_focus_owner_in_shortcut_context() && shortcut.is_valid() && shortcut->matches_event(in_event);
}

EditorToolShelf::EditorToolShelf(const String &in_setting) {
	setting = in_setting;
	set_theme_type_variation(SCENE_NAME(FlatButton));
	set_tooltip_text(TTRC("Choose which tools show on the toolbar."));
	set_accessibility_name(TTRC("More tools"));
	set_shortcut_input_enabled(true);

	popup = heap_new(PopupPanel);
	add_child(popup);
	VBoxContainer *content = heap_new(VBoxContainer);
	popup->add_child(content);

	Label *title = heap_new(Label(TTRC("Tools")));
	title->set_theme_type_variation("HeaderSmall");
	content->add_child(title);
	Label *hint = heap_new(Label(TTRC("Switch a tool on to keep it on the bar.")));
	hint->set_modulate(Color(1, 1, 1, 0.6));
	content->add_child(hint);

	columns = heap_new(HBoxContainer);
	columns->add_theme_constant_override("separation", 24 * EDSCALE);
	content->add_child(columns);
	add_column();

	HBoxContainer *footer = heap_new(HBoxContainer);
	content->add_child(footer);
	Button *reset = heap_new(Button);
	reset->set_text(TTRC("Reset to default"));
	reset->set_theme_type_variation(SCENE_NAME(FlatButton));
	reset->connect(SCENE_NAME(pressed), member_callable(this, &EditorToolShelf::reset_to_default));
	footer->add_child(reset);
	footer->add_spacer();
	count = heap_new(Label);
	count->set_modulate(Color(1, 1, 1, 0.6));
	footer->add_child(count);
}

void EditorToolShelf::add_column() {
	column = heap_new(VBoxContainer);
	columns->add_child(column);
}

void EditorToolShelf::add_section(const String &in_title) {
	Label *section = heap_new(Label(in_title));
	section->set_modulate(Color(1, 1, 1, 0.6));
	column->add_child(section);
}

void EditorToolShelf::add_tool(const Tool &in_tool) {
	Row row;
	row.tool = in_tool;

	HBoxContainer *line = heap_new(HBoxContainer);
	line->set_custom_minimum_size(Size2(ROW_WIDTH * EDSCALE, 0));
	column->add_child(line);

	row.icon = heap_new(TextureRect);
	row.icon->set_custom_minimum_size(Size2(ICON_SIZE, ICON_SIZE) * EDSCALE);
	row.icon->set_expand_mode(TextureRect::EXPAND_IGNORE_SIZE);
	row.icon->set_stretch_mode(TextureRect::STRETCH_KEEP_ASPECT_CENTERED);
	line->add_child(row.icon);

	Label *name = heap_new(Label(in_tool.name));
	name->set_h_size_flags(SIZE_EXPAND_FILL);
	line->add_child(name);

	row.key = heap_new(Label);
	row.key->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	row.key->set_modulate(Color(1, 1, 1, 0.6));
	line->add_child(row.key);

	row.toggle = heap_new(CheckButton);
	row.toggle->set_name(in_tool.id);
	row.toggle->set_accessibility_name(in_tool.name);
	row.toggle->connect(SCENE_NAME(toggled), member_callable(this, &EditorToolShelf::_toggle_tool).bind(in_tool.id));
	line->add_child(row.toggle);

	rows.push_back(row);
}

void EditorToolShelf::add_menu(MenuButton *in_menu) {
	if (in_menu->get_parent()) {
		in_menu->get_parent()->remove_child(in_menu);
	}
	in_menu->set_text_alignment(HORIZONTAL_ALIGNMENT_LEFT);
	column->add_child(in_menu);
	menus.push_back(in_menu);
}

PackedStringArray EditorToolShelf::_get_hidden() const {
	return EditorSettings::get_singleton()->get_setting(setting);
}

void EditorToolShelf::apply() {
	const PackedStringArray hidden = _get_hidden();
	for (const Row &row : rows) {
		EditorToolbarGroup *pill = _get_pill(row.tool.control);
		if (pill) {
			pill->hide();
		}
	}
	for (const Row &row : rows) {
		const bool shown = !hidden.has(row.tool.id);
		row.tool.control->set_visible(shown);
		row.toggle->set_pressed_no_signal(shown);
		EditorToolbarGroup *pill = _get_pill(row.tool.control);
		if (shown && pill) {
			pill->show();
		}
	}
	count->set_text(vformat(TTR("%d on the bar"), get_shown_count()));
}

void EditorToolShelf::set_tool_shown(const String &in_id, bool in_shown) {
	PackedStringArray hidden = _get_hidden();
	hidden.erase(in_id);
	if (!in_shown) {
		hidden.push_back(in_id);
	}
	EditorSettings::get_singleton()->set_setting(setting, hidden);
	apply();
}

void EditorToolShelf::_toggle_tool(bool in_shown, const String &in_id) {
	set_tool_shown(in_id, in_shown);
}

void EditorToolShelf::reset_to_default() {
	EditorSettings *settings = EditorSettings::get_singleton();
	settings->set_setting(setting, settings->property_get_revert(setting));
	apply();
}

int EditorToolShelf::get_shown_count() const {
	int shown = 0;
	for (const Row &row : rows) {
		shown += row.tool.control->is_visible() ? 1 : 0;
	}
	return shown;
}

// Icons come from the theme and shortcuts can be rebound, so both are read when the list opens.
void EditorToolShelf::_refresh_rows() {
	for (const Row &row : rows) {
		const Button *button = row.tool.buttons[0];
		row.icon->set_texture(button->get_button_icon());
		const Ref<Shortcut> shortcut = button->get_shortcut();
		row.key->set_text(shortcut.is_valid() && shortcut->has_valid_event() ? shortcut->get_as_text() : String());
	}
}

void EditorToolShelf::pressed() {
	_refresh_rows();
	const Size2i size = popup->get_contents_minimum_size();
	const Rect2 button = get_screen_rect();
	const int gap = POPUP_GAP * EDSCALE;
	Point2i position(button.get_center().x - size.x / 2, button.position.y - size.y - gap);
	// A toolbar along the top has no room above it.
	if (position.y < get_window()->get_position().y) {
		position.y = button.get_end().y + gap;
	}
	popup->popup(Rect2i(position, size));
}

bool EditorToolShelf::_press_hidden_tool(const Ref<InputEvent> &in_event) {
	for (const Row &row : rows) {
		if (row.tool.control->is_visible()) {
			continue;
		}
		for (Button *button : row.tool.buttons) {
			// A button inside the hidden control can also be hidden by its owner, as Unlock is
			// while nothing is locked. It takes no key then.
			const bool available = button == row.tool.control || button->is_visible();
			if (available && _takes_key(button, in_event)) {
				button->press();
				return true;
			}
		}
	}
	return false;
}

bool EditorToolShelf::_press_hidden_menu(const Ref<InputEvent> &in_event) {
	for (MenuButton *menu : menus) {
		if (menu->is_focus_owner_in_shortcut_context() && menu->get_popup()->activate_item_by_event(in_event, false)) {
			return true;
		}
	}
	return false;
}

void EditorToolShelf::shortcut_input(const Ref<InputEvent> &in_event) {
	RETURN_IF(in_event.is_null());

	// Out of sight with its toolbar, the shelf must not answer keys meant for another screen.
	if (!in_event->is_pressed() || in_event->is_echo() || !is_visible_in_stage()) {
		return;
	}
	if (_press_hidden_tool(in_event) || _press_hidden_menu(in_event)) {
		accept_event();
	}
}

void EditorToolShelf::_notification(int in_what) {
	if (in_what == NOTIFICATION_THEME_CHANGED) {
		set_button_icon(get_editor_theme_icon(CACHED_NAME("GuiTabMenuHl")));
	}
}
