/**************************************************************************/
/*  editor_settings_dialog_shortcuts.cpp                                  */

// The list on the Shortcuts tab.

#include "core/input/input_event.h"
#include "core/input/input_map.h"
#include "core/input/shortcut.h"
#include "editor/editor_string_names.h"
#include "editor/inspector/editor_property_name_processor.h"
#include "editor/settings/editor_event_search_bar.h"
#include "editor/settings/editor_settings.h"
#include "editor/settings/editor_settings_dialog.h"
#include "scene/ui/tree.h"

// Records what is folded, by identifier where a row has one, as titles can repeat.
static void _editor_settings_collect_folds(TreeItem *in_item, HashMap<String, bool> &r_folds) {
	for (TreeItem *child = in_item->get_first_child(); child; child = child->get_next()) {
		const bool identified = child->get_first_child() && child->has_meta("shortcut_identifier");
		const String key = identified ? String(child->get_meta("shortcut_identifier")) : child->get_text(0);
		r_folds[key] = child->is_collapsed();
		_editor_settings_collect_folds(child, r_folds);
	}
}

// The first two bindings, then how many more there are. The first must be set.
static String _editor_settings_binding_summary(const Array &in_events) {
	String summary = Ref<InputEvent>(in_events[0])->as_text();
	const Ref<InputEvent> second = in_events.size() > 1 ? Ref<InputEvent>(in_events[1]) : Ref<InputEvent>();
	if (second.is_null()) {
		return summary;
	}
	summary += ", " + second->as_text();
	if (in_events.size() > 2) {
		summary += " (+" + itos(in_events.size() - 2) + ")";
	}
	return summary;
}

static bool _editor_settings_has_match(const Array &in_events, const Ref<InputEvent> &in_wanted) {
	for (int i = 0; i < in_events.size(); i++) {
		const Ref<InputEvent> event = in_events[i];
		if (event.is_valid() && event->is_match(in_wanted, true)) {
			return true;
		}
	}
	return false;
}

bool EditorSettingsDialog::_should_display_shortcut(const String &in_path, const Array &in_events, const String &in_name_arg) const {
	const Ref<InputEvent> wanted = shortcut_search_bar->get_event();
	if (wanted.is_valid() && !_editor_settings_has_match(in_events, wanted)) {
		return false;
	}

	const String text = shortcut_search_bar->get_name();
	return text.is_empty() || text.is_subsequence_ofn(in_name_arg) || text.is_subsequence_ofn(TTR(in_name_arg)) || text.is_subsequence_ofn(in_path);
}

TreeItem *EditorSettingsDialog::_create_section_row(const String &in_title, const ListState &in_state) {
	TreeItem *section = shortcuts->create_item(shortcuts->get_root());
	section->set_text(0, in_title);
	const Color background = get_theme_color(CACHED_NAME("prop_subsection"), EditorStringName(Editor));
	for (int column = 0; column < 2; column++) {
		section->set_selectable(column, false);
		section->set_custom_bg_color(column, background);
	}
	if (const bool *folded = in_state.folds.getptr(in_title)) {
		section->set_collapsed(*folded);
	}
	return section;
}

TreeItem *EditorSettingsDialog::_create_shortcut_row(TreeItem *in_parent, const ShortcutRow &in_row) {
	TreeItem *item = shortcuts->create_item(in_parent);
	item->set_collapsed(in_row.folded);
	item->set_text(0, in_row.title);
	item->set_tooltip_text(0, in_row.identifier);
	item->set_meta("type", "shortcut");
	item->set_meta("shortcut_identifier", in_row.identifier);
	item->set_meta("events", in_row.events);
	item->set_meta("is_action", in_row.is_action);

	const bool bound = !in_row.events.is_empty() && Ref<InputEvent>(in_row.events[0]).is_valid();
	const String binding = bound ? _editor_settings_binding_summary(in_row.events) : String(TTRC("None"));
	item->set_text(1, binding);
	if (bound) {
		item->set_auto_translate_mode(1, AUTO_TRANSLATE_MODE_DISABLED);
	}
	if (binding == "None") {
		// Unbound rows are faded so that bound ones stand out.
		item->set_custom_color(1, get_theme_color(SCENE_NAME(font_color), CACHED_NAME("Label")) * Color(1, 1, 1, 0.5));
	}

	if (in_row.revertible) {
		item->add_button(1, get_editor_theme_icon(CACHED_NAME("Reload")), SHORTCUT_REVERT);
	}
	item->add_button(1, get_editor_theme_icon(CACHED_NAME("Add")), SHORTCUT_ADD);
	item->add_button(1, get_editor_theme_icon(CACHED_NAME("Close")), SHORTCUT_ERASE, in_row.events.is_empty());

	for (int i = 0; i < in_row.events.size(); i++) {
		if (Ref<InputEvent>(in_row.events[i]).is_valid()) {
			_create_event_row(item, in_row, i);
		}
	}
	return item;
}

void EditorSettingsDialog::_create_event_row(TreeItem *in_parent, const ShortcutRow &in_row, int in_index) {
	TreeItem *item = shortcuts->create_item(in_parent);
	// TRANSLATORS: This is the label for the main input event of a shortcut.
	item->set_text(0, in_parent->get_child_count() == 1 ? TTRC("Primary") : "");
	item->set_text(1, Ref<InputEvent>(in_row.events[in_index])->as_text());
	item->set_auto_translate_mode(1, AUTO_TRANSLATE_MODE_DISABLED);
	item->add_button(1, get_editor_theme_icon(CACHED_NAME("Edit")), SHORTCUT_EDIT);
	item->add_button(1, get_editor_theme_icon(CACHED_NAME("Close")), SHORTCUT_ERASE);

	const Color background = get_theme_color(CACHED_NAME("dark_color_3"), EditorStringName(Editor));
	item->set_custom_bg_color(0, background);
	item->set_custom_bg_color(1, background);

	item->set_meta("type", "event");
	item->set_meta("event_index", in_index);
	item->set_meta("is_action", in_row.is_action);
}

// The built-in actions, which live in the input map rather than in the settings.
void EditorSettingsDialog::_add_action_rows(TreeItem *in_section, const ListState &in_state) {
	InputMap *input_map = InputMap::get_singleton();
	const HashMap<String, List<Ref<InputEvent>>> &builtins = input_map->get_builtins_with_feature_overrides_applied();
	for (const KeyValue<StringName, InputMap::Action> &entry : input_map->get_action_map()) {
		ShortcutRow row;
		row.identifier = entry.key;
		const List<Ref<InputEvent>> *defaults = builtins.getptr(row.identifier);
		if (!defaults) {
			continue; // The project's own actions are not editor shortcuts.
		}
		row.title = row.identifier;
		row.events = _get_key_events(entry.value.inputs);
		if (!_should_display_shortcut(row.identifier, row.events)) {
			continue;
		}
		row.revertible = !Shortcut::is_event_array_equal(_get_key_events(*defaults), row.events);
		row.is_action = true;
		const bool *folded = in_state.folds.getptr(row.identifier);
		row.folded = !folded || *folded;

		TreeItem *item = _create_shortcut_row(in_section, row);
		// Names such as "ui_accept" are identifiers, not text to translate.
		item->set_auto_translate_mode(0, AUTO_TRANSLATE_MODE_DISABLED);
		if (!in_state.selected.is_empty() && row.title == in_state.selected) {
			item->select(0);
		}
	}
}

// A section is named by the first part of the paths in it.
void EditorSettingsDialog::_add_editor_sections(const List<String> &in_paths, HashMap<String, TreeItem *> &r_sections, const ListState &in_state) {
	const EditorPropertyNameProcessor::Style name_style = EditorPropertyNameProcessor::get_settings_style();
	const EditorPropertyNameProcessor::Style tooltip_style = EditorPropertyNameProcessor::get_tooltip_style(name_style);
	EditorPropertyNameProcessor *processor = EditorPropertyNameProcessor::get_singleton();
	for (const String &path : in_paths) {
		const String key = path.get_slicec('/', 0);
		if (r_sections.has(key)) {
			continue;
		}
		TreeItem *section = _create_section_row(processor->process_name(key, name_style, path), in_state);
		section->set_tooltip_text(0, processor->process_name(key, tooltip_style, path));
		section->set_auto_translate_mode(0, AUTO_TRANSLATE_MODE_DISABLED); // The processor translates.
		r_sections[key] = section;
	}
}

void EditorSettingsDialog::_add_editor_rows(const List<String> &in_paths, const HashMap<String, TreeItem *> &in_sections, const ListState &in_state) {
	for (const String &path : in_paths) {
		const Ref<Shortcut> shortcut = EditorSettings::get_singleton()->get_shortcut(path);
		if (!shortcut->has_meta("original")) {
			continue;
		}
		if (!_should_display_shortcut(path, shortcut->get_events(), shortcut->get_name())) {
			continue;
		}

		ShortcutRow row;
		row.identifier = path;
		row.title = shortcut->get_name();
		row.events = shortcut->get_events().duplicate(true);
		row.revertible = !Shortcut::is_event_array_equal(shortcut->get_meta("original"), row.events);
		const bool *folded = in_state.folds.getptr(path);
		row.folded = !folded || *folded;

		TreeItem *item = _create_shortcut_row(in_sections[path.get_slicec('/', 0)], row);
		if (!in_state.selected.is_empty() && row.title == in_state.selected) {
			item->select(0);
		}
	}
}

void EditorSettingsDialog::_update_shortcuts() {
	// The list is rebuilt from scratch, so keep what the user folded and selected.
	ListState state;
	if (TreeItem *root = shortcuts->get_root()) {
		_editor_settings_collect_folds(root, state.folds);
	}
	if (shortcuts->get_selected()) {
		state.selected = shortcuts->get_selected()->get_text(0);
	}
	shortcuts->clear();
	TreeItem *root = shortcuts->create_item();

	HashMap<String, TreeItem *> sections;
	TreeItem *common = _create_section_row(TTRC("Common"), state);
	sections["Common"] = common;
	_add_action_rows(common, state);

	List<String> paths;
	EditorSettings::get_singleton()->get_shortcut_list(&paths);
	paths.sort();
	_add_editor_sections(paths, sections, state);
	_add_editor_rows(paths, sections, state);
	if (!state.selected.is_empty()) {
		shortcuts->ensure_cursor_is_visible();
	}

	// A search can leave a section with nothing to show.
	for (const KeyValue<String, TreeItem *> &entry : sections) {
		if (!entry.value->get_first_child()) {
			root->remove_child(entry.value);
			heap_delete(entry.value);
		}
	}
}
