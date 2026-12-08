/**************************************************************************/
/*  editor_command_palette.cpp                                            */

#include "editor_command_palette.h"

#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "core/os/keyboard.h"
#include "core/os/os.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "editor/widgets/editor_toaster.h"
#include "editor/widgets/filter_line_edit.h"
#include "scene/ui/margin_container.h"
#include "scene/ui/tree.h"

EditorCommandPalette *EditorCommandPalette::singleton = nullptr;

static Rect2i prev_rect = Rect2i();
static bool was_showed = false;

float EditorCommandPalette::_score_path(const String &in_search, const String &in_path) {
	float score = 0.9f + .1f * (in_search.length() / (float)in_path.length());

	// Positive bias for matches close to the beginning of the file name.
	int pos = in_path.findn(in_search);
	if (pos != -1) {
		return score * (1.0f - 0.1f * (float(pos) / in_path.length()));
	}

	// Positive bias for matches close to the end of the path.
	pos = in_path.rfindn(in_search);
	if (pos != -1) {
		return score * (0.8f - 0.1f * (float(in_path.length() - pos) / in_path.length()));
	}

	// Remaining results belong to the same class of results.
	return score * 0.69f;
}

void EditorCommandPalette::_update_command_search(const String &search_text) {
	RETURN_IF(commands.is_empty());

	HashMap<String, TreeItem *> sections;
	TreeItem *first_section = nullptr;

	// Filter possible candidates.
	Vector<CommandEntry> entries;
	for (const KeyValue<String, Command> &E : commands) {
		CommandEntry r;
		r.key_name = E.key;
		r.display_name = E.value.name;
		r.shortcut_text = E.value.shortcut_text;
		r.last_used = E.value.last_used;

		bool is_subsequence_of_key_name = search_text.is_subsequence_ofn(r.key_name);
		bool is_subsequence_of_display_name = search_text.is_subsequence_ofn(r.display_name);

		if (is_subsequence_of_key_name || is_subsequence_of_display_name) {
			if (!search_text.is_empty()) {
				float key_name_score = is_subsequence_of_key_name ? _score_path(search_text, r.key_name.to_lower()) : .0f;
				float display_name_score = is_subsequence_of_display_name ? _score_path(search_text, r.display_name.to_lower()) : .0f;

				r.score = MAX(key_name_score, display_name_score);
			}

			entries.push_back(r);
		}
	}

	TreeItem *root = search_options->get_root();
	root->clear_children();

	if (entries.is_empty()) {
		get_ok_button()->set_disabled(true);

		return;
	}

	if (!search_text.is_empty()) {
		SortArray<CommandEntry, CommandEntryComparator> sorter;
		sorter.sort(entries.ptrw(), entries.size());
	} else {
		SortArray<CommandEntry, CommandHistoryComparator> sorter;
		sorter.sort(entries.ptrw(), entries.size());
	}

	const int entry_limit = MIN(entries.size(), 300);
	for (int i = 0; i < entry_limit; i++) {
		String section_name = entries[i].key_name.get_slicec('/', 0);
		TreeItem *section;

		if (sections.has(section_name)) {
			section = sections[section_name];
		} else {
			section = search_options->create_item(root);

			if (!first_section) {
				first_section = section;
			}

			String item_name = section_name.capitalize();
			section->set_text(0, item_name);
			section->set_selectable(0, false);
			section->set_selectable(1, false);
			section->set_custom_bg_color(0, get_theme_color(CACHED_NAME("prop_subsection"), EditorStringName(Editor)));
			section->set_custom_bg_color(1, get_theme_color(CACHED_NAME("prop_subsection"), EditorStringName(Editor)));

			sections[section_name] = section;
		}

		TreeItem *ti = search_options->create_item(section);
		String shortcut_text = entries[i].shortcut_text == "None" ? "" : entries[i].shortcut_text;
		ti->set_text(0, entries[i].display_name);
		ti->set_metadata(0, entries[i].key_name);
		ti->set_text_alignment(1, HORIZONTAL_ALIGNMENT_RIGHT);
		ti->set_text(1, keycode_compact_text(shortcut_text));
		Color c = get_theme_color(SCENE_NAME(font_color), EditorStringName(Editor)) * Color(1, 1, 1, 0.5);
		ti->set_custom_color(1, c);
	}

	TreeItem *to_select = first_section->get_first_child();
	to_select->select(0);
	search_options->ensure_cursor_is_visible();
}

void EditorCommandPalette::register_members() {
	ClassRegistry::bind_method(D_METHOD("add_command", "command_name", "key_name", "binded_callable", "shortcut_text"), &EditorCommandPalette::_add_command, DEFVAL("None"));
	ClassRegistry::bind_method(D_METHOD("remove_command", "key_name"), &EditorCommandPalette::remove_command);
}

void EditorCommandPalette::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_VISIBILITY_CHANGED: {
			if (!is_visible()) {
				prev_rect = Rect2i(get_position(), get_size());
				was_showed = true;
			}
		} break;

		case EditorSettings::NOTIFICATION_EDITOR_SETTINGS_CHANGED: {
			if (!EditorSettings::get_singleton()->check_changed_settings_in_group("shortcuts")) {
				break;
			}

			for (KeyValue<String, Command> &kv : commands) {
				Command &c = kv.value;
				if (c.shortcut.is_valid()) {
					c.shortcut_text = c.shortcut->get_as_text();
				}
			}
		} break;

		case NOTIFICATION_PREDELETE: {
			// A test frees the palette it made, and the next test makes its own.
			if (singleton == this) {
				singleton = nullptr;
			}
		} break;
	}
}

void EditorCommandPalette::_confirmed() {
	TreeItem *selected_option = search_options->get_selected();
	const String command_key = selected_option != nullptr ? selected_option->get_metadata(0) : "";
	if (!command_key.is_empty()) {
		hide();
		execute_command(command_key);
	}
}

void EditorCommandPalette::open_popup() {
	_update_command_search(String());
	if (was_showed) {
		popup(prev_rect);
	} else {
		popup_centered_clamped(Size2(600, 440) * EDSCALE, 0.8f);
	}

	command_search_box->clear();
	command_search_box->grab_focus();

	search_options->scroll_to_item(search_options->get_root());
}

void EditorCommandPalette::get_actions_list(List<String> *in_list_arg) const {
	for (const KeyValue<String, Command> &E : commands) {
		in_list_arg->push_back(E.key);
	}
}

void EditorCommandPalette::remove_command(String in_key_name) {
	RETURN_IF_MSG(!commands.has(in_key_name), "The Command '" + String(in_key_name) + "' doesn't exists. Unable to remove it.");

	commands.erase(in_key_name);
}

void EditorCommandPalette::add_command(String in_command_name, String in_key_name, Callable in_action_arg, const Ref<Shortcut> &in_shortcut) {
	RETURN_IF_MSG(commands.has(in_key_name), "The Command '" + String(in_command_name) + "' already exists. Unable to add it.");

	Command command;
	command.name = in_command_name;
	command.callable = in_action_arg;
	if (in_shortcut.is_null()) {
		command.shortcut_text = "None";
	} else {
		command.shortcut = in_shortcut;
		command.shortcut_text = in_shortcut->get_as_text();
	}

	commands[in_key_name] = command;
}

void EditorCommandPalette::_add_command(String in_command_name, String in_key_name, Callable in_binded_action, String in_shortcut_text) {
	RETURN_IF_MSG(commands.has(in_key_name), "The Command '" + String(in_command_name) + "' already exists. Unable to add it.");

	Command command;
	command.name = in_command_name;
	command.callable = in_binded_action;
	command.shortcut_text = in_shortcut_text;

	// Commands added from plugins don't exist yet when the history is loaded, so we assign the last use time here if it was recorded.
	Dictionary command_history = EditorSettings::get_singleton()->get_project_metadata("command_palette", "command_history", Dictionary());
	if (command_history.has(in_key_name)) {
		command.last_used = command_history[in_key_name];
	}

	commands[in_key_name] = command;
}

void EditorCommandPalette::execute_command(const String &in_command_key) {
	RETURN_IF_MSG(!commands.has(in_command_key), in_command_key + " not found.");
	commands[in_command_key].last_used = OS::get_singleton()->get_unix_time();
	_save_history();

	Variant ret;
	Callable::CallError ce;
	const Callable &callable = commands[in_command_key].callable;
	callable.callp(nullptr, 0, ret, ce);

	if (ce.error != Callable::CallError::CALL_OK) {
		EditorToaster::get_singleton()->popup_str(vformat(TTR("Failed to execute command \"%s\":\n%s."), in_command_key, Variant::get_callable_error_text(callable, nullptr, 0, ce)), EditorToaster::SEVERITY_ERROR);
	}
}

void EditorCommandPalette::register_shortcuts_as_command() {
	for (const KeyValue<String, Pair<String, Ref<Shortcut>>> &E : unregistered_shortcuts) {
		String command_name = E.value.first;
		Ref<Shortcut> shortcut = E.value.second;
		Ref<InputEventShortcut> ev;
		ev.instantiate();
		ev->set_shortcut(shortcut);
		add_command(command_name, E.key, member_callable(EditorNode::get_singleton()->get_viewport(), &Viewport::push_input).bind(ev, false), shortcut);
	}
	unregistered_shortcuts.clear();

	// Load command use history.
	Dictionary command_history = EditorSettings::get_singleton()->get_project_metadata("command_palette", "command_history", Dictionary());
	for (const KeyValue<Variant, Variant> &history_kv : command_history) {
		const String &history_key = history_kv.key;
		if (commands.has(history_key)) {
			commands[history_key].last_used = history_kv.value;
		}
	}
}

Ref<Shortcut> EditorCommandPalette::add_shortcut_command(const String &in_command, const String &in_key, Ref<Shortcut> in_shortcut) {
	if (is_inside_stage()) {
		Ref<InputEventShortcut> ev;
		ev.instantiate();
		ev->set_shortcut(in_shortcut);
		add_command(in_command, in_key, member_callable(EditorNode::get_singleton()->get_viewport(), &Viewport::push_input).bind(ev, false), in_shortcut);
	} else {
		const String key_name = String(in_key);
		const String command_name = String(in_command);
		Pair pair = Pair(command_name, in_shortcut);
		unregistered_shortcuts[key_name] = pair;
	}
	return in_shortcut;
}

void EditorCommandPalette::_save_history() const {
	Dictionary command_history;

	for (const KeyValue<String, Command> &E : commands) {
		if (E.value.last_used > 0) {
			command_history[E.key] = E.value.last_used;
		}
	}
	EditorSettings::get_singleton()->set_project_metadata("command_palette", "command_history", command_history);
}

EditorCommandPalette *EditorCommandPalette::get_singleton() {
	if (singleton == nullptr) {
		singleton = heap_new(EditorCommandPalette);
	}
	return singleton;
}

EditorCommandPalette::EditorCommandPalette() {
	set_hide_on_ok(false);
	connect(SCENE_NAME(confirmed), member_callable(this, &EditorCommandPalette::_confirmed));

	VBoxContainer *vbc = heap_new(VBoxContainer);
	add_child(vbc);

	command_search_box = heap_new(FilterLineEdit);
	command_search_box->set_placeholder(TTRC("Filter Commands"));
	command_search_box->set_accessibility_name(TTRC("Filter Commands"));
	command_search_box->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	command_search_box->connect(SCENE_NAME(text_changed), member_callable(this, &EditorCommandPalette::_update_command_search));
	MarginContainer *margin_container_csb = heap_new(MarginContainer);
	margin_container_csb->add_child(command_search_box);
	vbc->add_child(margin_container_csb);
	register_text_enter(command_search_box);

	MarginContainer *mc = heap_new(MarginContainer);
	mc->set_theme_type_variation("NoBorderHorizontalWindow");
	mc->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	mc->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	vbc->add_child(mc);

	search_options = heap_new(Tree);
	command_search_box->set_forward_control(search_options);
	search_options->connect("item_activated", member_callable(this, &EditorCommandPalette::_confirmed));
	search_options->connect(SCENE_NAME(item_selected), member_callable((BaseButton *)get_ok_button(), &BaseButton::set_disabled).bind(false));
	search_options->connect("nothing_selected", member_callable((BaseButton *)get_ok_button(), &BaseButton::set_disabled).bind(true));
	search_options->create_item();
	search_options->set_hide_root(true);
	search_options->set_columns(2);
	search_options->set_column_custom_minimum_width(0, int(8 * EDSCALE));
	search_options->set_scroll_hint_mode(Tree::SCROLL_HINT_MODE_BOTH);
	mc->add_child(search_options, true);
}

Ref<Shortcut> ED_SHORTCUT_AND_COMMAND(const String &in_path, const String &in_name_arg, Key in_keycode, String in_command_name) {
	if (in_command_name.is_empty()) {
		in_command_name = in_name_arg;
	}

	Ref<Shortcut> shortcut = ED_SHORTCUT(in_path, in_name_arg, in_keycode);
	EditorCommandPalette::get_singleton()->add_shortcut_command(in_command_name, in_path, shortcut);
	return shortcut;
}

Ref<Shortcut> ED_SHORTCUT_ARRAY_AND_COMMAND(const String &in_path, const String &in_name_arg, const PackedInt32Array &in_keycodes, String in_command_name) {
	if (in_command_name.is_empty()) {
		in_command_name = in_name_arg;
	}

	Ref<Shortcut> shortcut = ED_SHORTCUT_ARRAY(in_path, in_name_arg, in_keycodes);
	EditorCommandPalette::get_singleton()->add_shortcut_command(in_command_name, in_path, shortcut);
	return shortcut;
}
