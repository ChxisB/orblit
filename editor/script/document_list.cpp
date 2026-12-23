/**************************************************************************/
/*  document_list.cpp                                                     */

#include "core/io/resource_loader.h"
#include "core/object/callable_mp.h"
#include "core/string/fuzzy_search.h"
#include "editor/doc/editor_help.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/inspector/editor_context_menu_plugin.h"
#include "editor/script/script_editor_plugin.h"
#include "editor/script/text_editor.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "scene/stage/entity.h"
#include "scene/ui/item_list.h"
#include "scene/ui/line_edit.h"
#include "scene/ui/popup_menu.h"
#include "scene/ui/tab_container.h"
#include "scene/ui/texture_rect.h"

namespace {

struct ListMenuRow {
	const char *shortcut_id;
	int menu_id;
	bool disabled;
};

void append_list_menu_rows(PopupMenu *in_menu, std::initializer_list<ListMenuRow> in_rows) {
	for (const ListMenuRow &row : in_rows) {
		in_menu->add_shortcut(ED_GET_SHORTCUT(row.shortcut_id), row.menu_id);
		in_menu->set_item_disabled(-1, row.disabled);
	}
}

// Scripts count as used when an entity owned by the scene root carries them.
void collect_scene_scripts(Entity *in_root, Entity *in_node, HashSet<Ref<Script>> &out_scripts) {
	const bool inside_scene = in_node == in_root || in_node->get_owner() == in_root;
	if (!inside_scene) {
		return;
	}
	if (in_node->get_script_instance()) {
		const Ref<Script> attached = in_node->get_script();
		if (attached.is_valid()) {
			out_scripts.insert(attached);
		}
	}
	for (Entity *child : in_node->iterate_children()) {
		collect_scene_scripts(in_root, child, out_scripts);
	}
}

// A drop lands on the tab behind the row under the pointer. A pointer at infinity means a keyboard drop on the selection.
int tab_index_for_drop(ItemList *in_list, const Point2 &in_point) {
	if (in_list->get_item_count() == 0) {
		return 0;
	}
	int row = 0;
	if (in_point != Vector2(Math::INF, Math::INF)) {
		row = in_list->get_item_at_position(in_point);
	} else if (in_list->is_anything_selected()) {
		row = in_list->get_selected_items()[0];
	}
	return in_list->get_item_metadata(row);
}

} // namespace

void DocumentList::_notification(int in_what) {
	if (in_what != NOTIFICATION_THEME_CHANGED) {
		return;
	}
	filter->set_right_icon(get_editor_theme_icon(CACHED_NAME("Search")));
	item_list->set_fixed_icon_size(Vector2i(1, 1) * get_theme_constant("class_icon_size", EditorStringName(Editor)));

	const Ref<Texture2D> &help_icon = get_editor_theme_icon(CACHED_NAME("Help"));
	for (ItemData &entry : items) {
		Control *page = document_editor_container->tab_container->get_tab_control(entry.index);
		if (ScriptEditorBase *script_page = Object::cast_to<ScriptEditorBase>(page)) {
			entry.icon = script_page->get_theme_icon();
		} else if (Object::cast_to<EditorHelp>(page)) {
			entry.icon = help_icon;
		}
	}
	_update_item_list();
}

Variant DocumentList::get_drag_data_fw(const Point2 &in_point, Control *in_from) {
	Entity *dragged = document_editor_container->tab_container->get_current_tab_control();
	if (dragged == nullptr) {
		return Variant();
	}

	String caption;
	Ref<Texture2D> icon;
	if (ScriptEditorBase *script_page = Object::cast_to<ScriptEditorBase>(dragged)) {
		caption = script_page->get_document_name();
		icon = script_page->get_theme_icon();
	}
	if (EditorHelp *help_page = Object::cast_to<EditorHelp>(dragged)) {
		caption = help_page->get_class();
		icon = get_editor_theme_icon(CACHED_NAME("Help"));
	}

	HBoxContainer *preview = heap_new(HBoxContainer);
	if (icon.is_valid()) {
		TextureRect *icon_rect = heap_new(TextureRect);
		icon_rect->set_texture(icon);
		icon_rect->set_stretch_mode(TextureRect::STRETCH_KEEP_CENTERED);
		preview->add_child(icon_rect);
	}
	Label *caption_label = heap_new(Label(caption));
	// Script and class names are identifiers, so they stay as written.
	caption_label->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	preview->add_child(caption_label);
	set_drag_preview(preview);

	Dictionary payload;
	payload["type"] = "script_list_element";
	payload["script_list_element"] = dragged;
	payload["editor"] = document_editor_container->config_section;
	return payload;
}

bool DocumentList::can_drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from) const {
	Dictionary payload = in_data_arg;
	const String kind = payload.get("type", "");

	if (kind == "script_list_element") {
		if (payload["editor"] != document_editor_container->config_section) {
			return false;
		}
		Entity *dragged = Object::cast_to<Entity>(payload["script_list_element"]);
		return Object::cast_to<ScriptEditorBase>(dragged) || Object::cast_to<EditorHelp>(dragged);
	}

	if (kind != "files") {
		return false;
	}
	const Vector<String> dropped = payload["files"];
	for (const String &path : dropped) {
		if (document_editor_container->can_open_file(path)) {
			return true;
		}
	}
	return false;
}

void DocumentList::drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from) {
	if (!can_drop_data_fw(in_point, in_data_arg, in_from)) {
		return;
	}

	Dictionary payload = in_data_arg;
	TabContainer *tabs = document_editor_container->tab_container;
	const int destination = tab_index_for_drop(item_list, in_point);

	// can_drop_data_fw accepted the payload, so it is either a moved tab or a list of files.
	if (String(payload.get("type", "")) == "script_list_element") {
		tabs->move_child(Object::cast_to<Entity>(payload["script_list_element"]), destination);
		tabs->set_current_tab(destination);
		update_list();
		return;
	}

	const Vector<String> dropped = payload["files"];
	int tabs_seen = tabs->get_tab_count();
	for (const String &path : dropped) {
		if (!document_editor_container->can_open_file(path)) {
			continue;
		}
		if (document_editor_container->open_file(path).is_null()) {
			continue;
		}
		const int tabs_now = tabs->get_tab_count();
		if (tabs_now > tabs_seen) {
			tabs->move_child(tabs->get_tab_control(tabs_now - 1), destination);
			tabs_seen = tabs_now;
		} else if (tabs_now > 0) {
			// The file was already open, so its tab is the current one.
			tabs->move_child(tabs->get_current_tab_control(), destination);
		}
	}
	if (tabs->get_tab_count() > 0) {
		tabs->set_current_tab(destination);
	}
	update_list();
}

void DocumentList::_document_selected(int in_index) {
	document_editor_container->_go_to_tab(item_list->get_item_metadata(in_index), true);
}

void DocumentList::_document_clicked(int in_index, Vector2 in_local_mouse_pos, MouseButton in_mouse_button_index) {
	switch (in_mouse_button_index) {
		case MouseButton::MIDDLE: {
			_document_selected(in_index);
			document_editor_container->_menu_option(DocumentEditorContainer::FILE_MENU_CLOSE);
		} break;
		case MouseButton::RIGHT: {
			_show_context_menu();
		} break;
		default: {
		} break;
	}
}

void DocumentList::_show_context_menu() {
	context_menu->clear();

	TabContainer *tabs = document_editor_container->tab_container;
	const int current = tabs->get_current_tab();
	if (current < 0) {
		return;
	}
	const int last_tab = tabs->get_tab_count() - 1;
	const bool main_editor = document_editor_container->is_main_editor;

	ScriptEditorBase *script_page = Object::cast_to<ScriptEditorBase>(tabs->get_tab_control(current));
	const Ref<Resource> edited = script_page ? script_page->get_edited_resource() : Ref<Resource>();
	const Ref<Script> script = edited;
	const bool is_tool_script = script.is_valid() && script->is_tool();
	const bool has_no_file = edited.is_null() || edited->get_path().is_empty();
	const bool has_no_uid = edited.is_null() || ResourceLoader::get_resource_uid(edited->get_path()) == ResourceUID::INVALID_ID;

	// A current tab always exists here, so the close rows are never disabled.
	if (script_page) {
		append_list_menu_rows(context_menu, { { "script_editor/save", DocumentEditorContainer::FILE_MENU_SAVE, false } });
		context_menu->add_separator();
	}
	append_list_menu_rows(context_menu, {
												{ "script_editor/close_file", DocumentEditorContainer::FILE_MENU_CLOSE, false },
												{ "script_editor/close_other_tabs", DocumentEditorContainer::FILE_MENU_CLOSE_OTHER_TABS, last_tab < 1 },
												{ "script_editor/close_tabs_below", DocumentEditorContainer::FILE_MENU_CLOSE_TABS_BELOW, current >= last_tab },
												{ "script_editor/close_all", DocumentEditorContainer::FILE_MENU_CLOSE_ALL, false },
										});
	if (main_editor) {
		append_list_menu_rows(context_menu, { { "script_editor/close_docs", DocumentEditorContainer::FILE_MENU_CLOSE_DOCS, !document_editor_container->_has_docs_tab() } });
	}
	context_menu->add_separator();

	if (main_editor && is_tool_script) {
		append_list_menu_rows(context_menu, {
													{ "script_editor/reload_script_soft", DocumentEditorContainer::FILE_MENU_SOFT_RELOAD_TOOL, false },
													{ "script_editor/run_file", DocumentEditorContainer::FILE_MENU_RUN, false },
											});
		context_menu->add_separator();
	}

	if (script_page) {
		append_list_menu_rows(context_menu, {
													{ "script_editor/copy_path", DocumentEditorContainer::FILE_MENU_COPY_PATH, has_no_file },
													{ "script_editor/copy_uid", DocumentEditorContainer::FILE_MENU_COPY_UID, has_no_uid },
													{ "script_editor/show_in_file_system", DocumentEditorContainer::FILE_MENU_SHOW_IN_FILE_SYSTEM, has_no_file },
											});
		if (!main_editor) {
			context_menu->add_shortcut(ED_SHORTCUT("script_editor/open_in_inspector", TTRC("Open File in Inspector")), DocumentEditorContainer::FILE_MENU_INSPECT);
			context_menu->add_shortcut(ED_SHORTCUT("script_editor/inspect_native_code", TTRC("Inspect Native Shader Code...")), DocumentEditorContainer::FILE_MENU_INSPECT_NATIVE_SHADER_CODE);
		}
		context_menu->add_separator();
	}

	append_list_menu_rows(context_menu, {
												{ "script_editor/move_document_up", DocumentEditorContainer::FILE_MENU_MOVE_UP, current <= 0 },
												{ "script_editor/move_document_down", DocumentEditorContainer::FILE_MENU_MOVE_DOWN, current >= last_tab },
												{ "script_editor/sort_documents", DocumentEditorContainer::FILE_MENU_SORT, last_tab < 1 },
										});

	EditorContextMenuPluginManager *plugin_manager = EditorContextMenuPluginManager::get_singleton();
	if (plugin_manager->has_plugins_for_slot(EditorContextMenuPlugin::CONTEXT_SLOT_SCRIPT_EDITOR)) {
		const EditorContextMenuPlugin::OptionsData plugin_data = DocumentEditorContainer::get_context_data(tabs->get_tab_control(current));
		plugin_manager->add_options_from_plugins(context_menu, EditorContextMenuPlugin::CONTEXT_SLOT_SCRIPT_EDITOR, plugin_data);
	}

	context_menu->set_position(get_screen_position() + get_local_mouse_position());
	context_menu->reset_size();
	context_menu->popup();
}

DocumentList::ItemData DocumentList::_describe_tab(int in_tab, const Ref<Texture2D> &in_help_icon, const HashSet<Ref<Script>> &in_scene_scripts) const {
	TabContainer *tabs = document_editor_container->tab_container;
	ItemData described;
	described.index = in_tab;
	described.display_name = tabs->get_tab_title(in_tab);

	Control *page = tabs->get_tab_control(in_tab);
	if (ScriptEditorBase *script_page = Object::cast_to<ScriptEditorBase>(page)) {
		const String file_path = script_page->get_edited_resource()->get_path();
		described.tooltip = file_path.is_empty() ? TTR("Unsaved file.") : file_path;
		described.icon = script_page->get_theme_icon();

		if (TextEditorBase *text_page = Object::cast_to<TextEditorBase>(script_page)) {
			described.has_error = !text_page->get_validation_success();
		}

		const Ref<Script> script = script_page->get_edited_resource();
		if (script.is_valid()) {
			described.used_in_scene = in_scene_scripts.has(script);
			described.tool = script->is_tool();
		}
	}
	if (EditorHelp *help_page = Object::cast_to<EditorHelp>(page)) {
		described.tooltip = vformat(TTR("%s Class Reference"), DocumentEditorContainer::_help_page_label(help_page));
		described.icon = in_help_icon;
	}
	return described;
}

void DocumentList::_apply_filter() {
	const String needle = filter->get_text();
	if (needle.is_empty()) {
		return;
	}

	PackedStringArray titles;
	for (ItemData &entry : items) {
		entry.hidden = true;
		titles.append(entry.display_name);
	}

	FuzzySearch matcher;
	matcher.set_case_sensitive(false);
	for (const Ref<FuzzySearchMatch> &hit : matcher.search_all(needle, titles)) {
		items[hit->get_original_index()].hidden = false;
	}
}

void DocumentList::update_list() {
	TabContainer *tabs = document_editor_container->tab_container;
	const int tab_count = tabs->get_tab_count();

	HashSet<Ref<Script>> scene_scripts;
	Entity *scene_root = EditorNode::get_singleton()->get_edited_scene();
	if (document_editor_container->highlight_scene_scripts && tab_count > 0 && scene_root) {
		collect_scene_scripts(scene_root, scene_root, scene_scripts);
	}

	const Ref<Texture2D> &help_icon = get_editor_theme_icon(CACHED_NAME("Help"));
	items.clear();
	items.reserve(tab_count);
	for (int tab = 0; tab < tab_count; tab++) {
		items.push_back(_describe_tab(tab, help_icon, scene_scripts));
	}

	_apply_filter();
	_update_item_list();
}

void DocumentList::_apply_temperature_colors() {
	if (!script_temperature_enabled) {
		return;
	}
	TabContainer *tabs = document_editor_container->tab_container;

	Color hot_color = get_theme_color(CACHED_NAME("accent_color"), EditorStringName(Editor));
	hot_color.set_s(hot_color.get_s() * 0.9);
	const Color cold_color = get_theme_color(SCENE_NAME(font_color), EditorStringName(Editor));
	const int history_window = temperature_history_size == 0 ? 1 : temperature_history_size;

	for (int row = 0; row < item_list->get_item_count(); row++) {
		Control *page = tabs->get_tab_control(item_list->get_item_metadata(row));
		if (!page) {
			continue;
		}
		const int visited_pass = page->get_meta("__editor_pass", -1);
		if (visited_pass < 0) {
			continue;
		}
		const int age = document_editor_container->edit_pass - visited_pass;
		if (age > temperature_history_size) {
			continue;
		}
		const float heat = Math::ease(age / float(history_window), 0.4);
		item_list->set_item_custom_fg_color(row, hot_color.lerp(cold_color, heat));
	}
}

void DocumentList::_update_item_list() {
	item_list->clear();
	if (items.is_empty()) {
		return;
	}

	const int active_tab = document_editor_container->tab_container->get_current_tab();
	Color tool_tint = get_theme_color(CACHED_NAME("accent_color"), EditorStringName(Editor));
	tool_tint.set_s(tool_tint.get_s() * 1.5);
	const Color scene_script_bg(0.5, 0.5, 0.5, 0.125);
	const Ref<Texture2D> &error_icon = get_editor_theme_icon(CACHED_NAME("Error"));

	for (const ItemData &entry : items) {
		if (entry.hidden) {
			continue;
		}
		item_list->add_item(entry.display_name, entry.icon);
		// The row keeps the tab index, because the visible rows can be a filtered subset.
		item_list->set_item_metadata(-1, entry.index);
		item_list->set_item_tooltip(-1, entry.tooltip);
		if (entry.tool) {
			item_list->set_item_icon_modulate(-1, tool_tint);
		}
		if (entry.used_in_scene) {
			item_list->set_item_custom_bg_color(-1, scene_script_bg);
		}
		if (entry.has_error) {
			item_list->set_item_tag_icon(-1, error_icon);
		}
		if (entry.index == active_tab) {
			item_list->select(item_list->get_item_count() - 1);
		}
	}
	item_list->ensure_current_is_visible();

	_apply_temperature_colors();
}

void DocumentList::ensure_current_is_visible() {
	item_list->ensure_current_is_visible();
}

void DocumentList::goto_next_document(bool in_previous) {
	const int row_count = item_list->get_item_count();
	if (row_count == 0) {
		return;
	}
	const int target_row = Math::wrapi(item_list->get_current() + (in_previous ? -1 : 1), 0, row_count);
	document_editor_container->_go_to_tab(item_list->get_item_metadata(target_row), true);
}

void DocumentList::update_editor_settings() {
	temperature_history_size = GET_EDITOR_SETTING("text_editor/script_list/script_temperature_history_size");
	script_temperature_enabled = GET_EDITOR_SETTING("text_editor/script_list/script_temperature_enabled");
	update_list();
}

DocumentList::DocumentList(DocumentEditorContainer *in_document_editor_container) {
	set_v_size_flags(SIZE_EXPAND_FILL);
	document_editor_container = in_document_editor_container;

	filter = heap_new(LineEdit);
	filter->set_placeholder(TTRC("Filter Documents"));
	filter->set_accessibility_name(TTRC("Filter Documents"));
	filter->set_clear_button_enabled(true);
	filter->connect(SCENE_NAME(text_changed), member_callable(this, &DocumentList::update_list).unbind(1));
	add_child(filter);

	item_list = heap_new(ItemList);
	item_list->set_v_size_flags(SIZE_EXPAND_FILL);
	item_list->set_allow_rmb_select(true);
	item_list->set_theme_type_variation("ItemListSecondary");
	item_list->set_custom_minimum_size(Size2(60, 40) * EDSCALE);
	item_list->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	item_list->connect(SCENE_NAME(item_selected), member_callable(this, &DocumentList::_document_selected));
	item_list->connect("item_clicked", member_callable(this, &DocumentList::_document_clicked));
	add_child(item_list);
	SET_DRAG_FORWARDING_GCD(item_list, DocumentList);

	context_menu = heap_new(PopupMenu);
	add_child(context_menu);
	context_menu->connect(SCENE_NAME(id_pressed), member_callable(document_editor_container, &DocumentEditorContainer::_menu_option));
}
