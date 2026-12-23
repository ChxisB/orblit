/**************************************************************************/
/*  document_outline.cpp                                                  */

#include "core/object/callable_mp.h"
#include "core/string/fuzzy_search.h"
#include "editor/doc/editor_help.h"
#include "editor/editor_string_names.h"
#include "editor/script/script_editor_plugin.h"
#include "editor/script/text_editor.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "editor/widgets/code_editor.h"
#include "editor/widgets/filter_line_edit.h"
#include "scene/ui/tree.h"

namespace {

// An entry reads "Outer.Inner.name:line". The dotted prefix becomes group rows, shared by name.
void add_outline_member_row(Tree *in_tree, const String &in_entry, const String &in_selected, const Color &in_group_color, HashMap<String, TreeItem *> &io_groups) {
	const String dotted_name = in_entry.get_slicec(':', 0);
	const Vector<String> parts = dotted_name.split(".");

	TreeItem *parent = in_tree->get_root();
	for (int depth = 0; depth + 1 < parts.size(); depth++) {
		TreeItem *&group = io_groups[parts[depth]];
		if (group == nullptr) {
			group = in_tree->create_item(parent);
			group->set_text(0, parts[depth]);
			group->set_selectable(0, false);
			group->set_custom_color(0, in_group_color);
		}
		parent = group;
	}

	TreeItem *row = in_tree->create_item(parent);
	row->set_text(0, parts.is_empty() ? dotted_name : parts[parts.size() - 1]);
	row->set_metadata(0, in_entry.get_slicec(':', 1).to_int() - 1);
	row->set_meta("function", in_entry);
	if (in_selected == in_entry) {
		row->select(0);
	}
}

} // namespace

void DocumentOutline::_notification(int in_what) {
	if (in_what != NOTIFICATION_THEME_CHANGED) {
		return;
	}
	sort_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("Sort")));
	update_visibility();
}

void DocumentOutline::_tree_selected() {
	if (updating_outline) {
		return;
	}
	const int target_line = tree->get_selected()->get_metadata(0);
	Control *shown = document_editor_container->get_active_editor();
	if (TextEditorBase *text_page = Object::cast_to<TextEditorBase>(shown)) {
		text_page->goto_line_centered(target_line);
	} else if (EditorHelp *help_page = Object::cast_to<EditorHelp>(shown)) {
		help_page->scroll_to_section(target_line);
	}
}

void DocumentOutline::_toggle_sort(bool in_alphabetic_sort) {
	EditorSettings::get_singleton()->set("text_editor/script_list/sort_members_outline_alphabetically", in_alphabetic_sort);
	update_outline();
}

void DocumentOutline::update_editor_settings() {
	help_overview_enabled = GET_EDITOR_SETTING("text_editor/help/show_help_index");
	members_overview_enabled = GET_EDITOR_SETTING("text_editor/script_list/show_members_overview");
	update_visibility();
}

void DocumentOutline::_fill_members(CodeEditorBase *in_editor, const String &in_selected) {
	PackedStringArray entries = in_editor->get_functions();
	if (GET_EDITOR_SETTING("text_editor/script_list/sort_members_outline_alphabetically")) {
		entries.sort();
	}

	// A filter lists only the fuzzy matches, best first, matched on the name without its line.
	PackedStringArray shown_entries = entries;
	const String needle = filter->get_text();
	if (!needle.is_empty()) {
		PackedStringArray names;
		for (const String &entry : entries) {
			names.append(entry.get_slicec(':', 0));
		}
		FuzzySearch matcher;
		matcher.set_case_sensitive(false);
		shown_entries.clear();
		for (const Ref<FuzzySearchMatch> &hit : matcher.search_all(needle, names)) {
			shown_entries.append(entries[hit->get_original_index()]);
		}
	}

	HashMap<String, TreeItem *> groups;
	const Color group_color = get_theme_color(CACHED_NAME("font_disabled_color"), EditorStringName(Editor));
	for (const String &entry : shown_entries) {
		add_outline_member_row(tree, entry, in_selected, group_color, groups);
	}
}

void DocumentOutline::_fill_sections(EditorHelp *in_help, const String &in_selected) {
	for (const Pair<String, int> &section : in_help->get_sections()) {
		TreeItem *row = tree->create_item();
		row->set_text(0, section.first);
		row->set_metadata(0, section.second);
		row->set_meta("function", section.first);
		if (in_selected == section.first) {
			row->select(0);
		}
	}
}

void DocumentOutline::update_outline() {
	Control *shown = document_editor_container->get_active_editor();

	String kept_selection;
	// A different script or page starts without a selection.
	if (tree->is_anything_selected() && current_editor == shown) {
		kept_selection = tree->get_selected()->get_meta("function");
	}
	current_editor = shown;

	updating_outline = true;
	tree->clear();
	tree->create_item();

	if (CodeEditorBase *code_page = Object::cast_to<CodeEditorBase>(shown)) {
		_fill_members(code_page, kept_selection);
	} else if (EditorHelp *help_page = Object::cast_to<EditorHelp>(shown)) {
		_fill_sections(help_page, kept_selection);
	}
	updating_outline = false;
}

void DocumentOutline::update_visibility() {
	Control *shown = document_editor_container->get_active_editor();
	ScriptEditorBase *script_page = Object::cast_to<ScriptEditorBase>(shown);

	const bool show_members = members_overview_enabled && script_page && script_page->show_members_overview();
	const bool show_help_index = help_overview_enabled && Object::cast_to<EditorHelp>(shown);

	buttons_hbox->set_visible(show_members);
	set_visible(show_members || show_help_index);

	const bool wants_mono = show_members && GET_EDITOR_SETTING("interface/theme/use_monospace_font_for_editor_symbols");
	if (!wants_mono) {
		if (tree->has_theme_font_override(SCENE_NAME(font))) {
			tree->remove_theme_font_override(SCENE_NAME(font));
		}
		return;
	}
	const Ref<Font> mono = get_theme_font(CACHED_NAME("source"), EditorStringName(EditorFonts));
	if (tree->get_theme_font(SCENE_NAME(font)) != mono) {
		tree->add_theme_font_override(SCENE_NAME(font), mono);
	}
}

DocumentOutline::DocumentOutline(DocumentEditorContainer *in_document_editor_container) {
	document_editor_container = in_document_editor_container;

	filter = heap_new(FilterLineEdit);
	filter->set_h_size_flags(SIZE_EXPAND_FILL);
	filter->set_placeholder(TTRC("Filter Methods"));
	filter->set_accessibility_name(TTRC("Filter Methods"));
	filter->set_clear_button_enabled(true);
	filter->connect(SCENE_NAME(text_changed), member_callable(this, &DocumentOutline::update_outline).unbind(1));

	sort_button = heap_new(Button);
	sort_button->set_toggle_mode(true);
	sort_button->set_theme_type_variation(SCENE_NAME(FlatButton));
	sort_button->set_tooltip_text(TTRC("Toggle alphabetical sorting of the method list."));
	sort_button->set_pressed(GET_EDITOR_SETTING("text_editor/script_list/sort_members_outline_alphabetically"));
	sort_button->connect(SCENE_NAME(toggled), member_callable(this, &DocumentOutline::_toggle_sort));

	buttons_hbox = heap_new(HBoxContainer);
	buttons_hbox->add_child(filter);
	buttons_hbox->add_child(sort_button);
	add_child(buttons_hbox);

	tree = heap_new(Tree);
	filter->set_forward_control(tree);
	tree->set_theme_type_variation("TreeSecondary");
	tree->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	tree->add_theme_constant_override("h_separation", 0);
	tree->set_hide_root(true);
	tree->set_hide_folding(true);
	tree->set_allow_reselect(true);
	tree->set_allow_rmb_select(true);
	tree->set_custom_minimum_size(Size2(0, 40 * EDSCALE));
	tree->set_v_size_flags(SIZE_EXPAND_FILL);
	tree->connect(SCENE_NAME(item_selected), member_callable(this, &DocumentOutline::_tree_selected));
	add_child(tree);
}
