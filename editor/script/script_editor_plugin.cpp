/**************************************************************************/
/*  script_editor_plugin.cpp                                              */

#include "script_editor_plugin.h"

#include "core/config/project_settings.h"
#include "core/io/config_file.h"
#include "core/io/file_access.h"
#include "core/io/json.h"
#include "core/io/resource_loader.h"
#include "core/io/resource_saver.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "core/object/editor_language.h"
#include "core/os/keyboard.h"
#include "core/os/os.h"
#include "core/string/fuzzy_search.h"
#include "core/variant/dictionary.h"
#include "core/version.h"
#include "editor/debugger/editor_debugger_node.h"
#include "editor/debugger/script_editor_debugger.h"
#include "editor/doc/editor_help.h"
#include "editor/doc/editor_help_search.h"
#include "editor/docks/editor_dock_manager.h"
#include "editor/docks/filesystem_dock.h"
#include "editor/docks/inspector_dock.h"
#include "editor/editor_interface.h"
#include "editor/editor_main_screen.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/file_system/editor_paths.h"
#include "editor/inspector/editor_context_menu_plugin.h"
#include "editor/run/editor_run_bar.h"
#include "editor/scene/editor_scene_tabs.h"
#include "editor/script/code_file_dialog.h"
#include "editor/script/find_in_files.h"
#include "editor/script/graph_script_editor.h"
#include "editor/script/script_editor_base.h"
#include "editor/script/script_editor_navigation_marker.h"
#include "editor/script/script_text_editor.h"
#include "editor/script/syntax_highlighters.h"
#include "editor/script/text_editor.h"
#include "editor/settings/editor_command_palette.h"
#include "editor/settings/editor_settings.h"
#include "editor/shader/shader_create_dialog.h"
#include "editor/shader/shader_editor_plugin.h"
#include "editor/shader/shader_text_editor.h"
#include "editor/themes/editor_scale.h"
#include "editor/themes/editor_theme_manager.h"
#include "editor/widgets/code_editor.h"
#include "editor/widgets/editor_file_dialog.h"
#include "editor/widgets/editor_toaster.h"
#include "editor/widgets/filter_line_edit.h"
#include "editor/widgets/window_wrapper.h"
#include "scene/stage/entity.h"
#include "scene/stage/stage.h"
#include "scene/stage/window.h"
#include "scene/ui/center_container.h"
#include "scene/ui/separator.h"
#include "scene/ui/tab_container.h"
#include "scene/ui/texture_rect.h"
#include "systems/display/display_system.h"

void ScriptEditorQuickOpen::popup_dialog(const Vector<String> &in_functions, bool in_dontclear) {
	popup_centered_ratio(0.6);
	if (in_dontclear) {
		search_box->select_all();
	} else {
		search_box->clear();
	}
	search_box->grab_focus();
	functions = in_functions;
	_update_search();
}

void ScriptEditorQuickOpen::_text_changed(const String &in_newtext) {
	_update_search();
}

void ScriptEditorQuickOpen::_update_search() {
	search_options->clear();
	TreeItem *root = search_options->create_item();

	for (int i = 0; i < functions.size(); i++) {
		String file = functions[i];
		if ((search_box->get_text().is_empty() || file.containsn(search_box->get_text()))) {
			TreeItem *ti = search_options->create_item(root);
			ti->set_text(0, file);
			if (root->get_first_child() == ti) {
				ti->select(0);
			}
		}
	}

	get_ok_button()->set_disabled(root->get_first_child() == nullptr);
}

void ScriptEditorQuickOpen::_confirmed() {
	TreeItem *ti = search_options->get_selected();
	if (!ti) {
		return;
	}
	int line = ti->get_text(0).get_slicec(':', 1).to_int();

	emit_signal(CACHED_NAME("goto_line"), line - 1);
	hide();
}

void ScriptEditorQuickOpen::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_ENTER_STAGE: {
			connect(SCENE_NAME(confirmed), member_callable(this, &ScriptEditorQuickOpen::_confirmed));
		} break;

		case NOTIFICATION_EXIT_STAGE: {
			disconnect(SCENE_NAME(confirmed), member_callable(this, &ScriptEditorQuickOpen::_confirmed));
		} break;
	}
}

void ScriptEditorQuickOpen::register_members() {
	ADD_SIGNAL(MethodInfo("goto_line", PropertyInfo(Variant::INT, "line")));
}

ScriptEditorQuickOpen::ScriptEditorQuickOpen() {
	set_ok_button_text(TTRC("Open"));
	get_ok_button()->set_disabled(true);
	set_hide_on_ok(false);

	VBoxContainer *vbc = heap_new(VBoxContainer);
	add_child(vbc);

	search_box = heap_new(FilterLineEdit);
	vbc->add_margin_child(TTRC("Search:"), search_box);
	search_box->connect(SCENE_NAME(text_changed), member_callable(this, &ScriptEditorQuickOpen::_text_changed));
	register_text_enter(search_box);

	search_options = heap_new(Tree);
	search_box->set_forward_control(search_options);
	search_options->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	search_options->set_hide_root(true);
	search_options->set_hide_folding(true);
	search_options->add_theme_constant_override("draw_guides", 1);
	vbc->add_margin_child(TTRC("Matches:"), search_options, true);
	search_options->connect("item_activated", member_callable(this, &ScriptEditorQuickOpen::_confirmed));
}

/////////////////////////////////

void DocumentList::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_THEME_CHANGED: {
			filter->set_right_icon(get_editor_theme_icon(CACHED_NAME("Search")));
			item_list->set_fixed_icon_size(Vector2i(1, 1) * get_theme_constant("class_icon_size", EditorStringName(Editor)));

			const Ref<Texture2D> &help_icon = get_editor_theme_icon(CACHED_NAME("Help"));
			for (ItemData &item : items) {
				Control *editor = document_editor_container->tab_container->get_tab_control(item.index);
				ScriptEditorBase *seb = Object::cast_to<ScriptEditorBase>(editor);
				EditorHelp *eh = Object::cast_to<EditorHelp>(editor);
				if (seb) {
					item.icon = seb->get_theme_icon();
				} else if (eh) {
					item.icon = help_icon;
				}
			}
			_update_item_list();
		} break;
	}
}

Variant DocumentList::get_drag_data_fw(const Point2 &in_point, Control *in_from) {
	Entity *cur_node = document_editor_container->tab_container->get_current_tab_control();
	if (cur_node == nullptr) {
		return Variant();
	}

	HBoxContainer *drag_preview = heap_new(HBoxContainer);
	String preview_name;
	Ref<Texture2D> preview_icon;

	ScriptEditorBase *seb = Object::cast_to<ScriptEditorBase>(cur_node);
	if (seb) {
		preview_name = seb->get_document_name();
		preview_icon = seb->get_theme_icon();
	}
	EditorHelp *eh = Object::cast_to<EditorHelp>(cur_node);
	if (eh) {
		preview_name = eh->get_class();
		preview_icon = get_editor_theme_icon(CACHED_NAME("Help"));
	}

	if (preview_icon.is_valid()) {
		TextureRect *tf = heap_new(TextureRect);
		tf->set_texture(preview_icon);
		tf->set_stretch_mode(TextureRect::STRETCH_KEEP_CENTERED);
		drag_preview->add_child(tf);
	}
	Label *label = heap_new(Label(preview_name));
	label->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED); // Don't translate script names and class names.
	drag_preview->add_child(label);
	set_drag_preview(drag_preview);

	Dictionary drag_data;
	drag_data["type"] = "script_list_element";
	drag_data["script_list_element"] = cur_node;
	drag_data["editor"] = document_editor_container->config_section;

	return drag_data;
}

bool DocumentList::can_drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from) const {
	Dictionary d = in_data_arg;
	const String type = d.get("type", "");

	if (type == "script_list_element") {
		if (d["editor"] != document_editor_container->config_section) {
			return false;
		}
		Entity *node = Object::cast_to<Entity>(d["script_list_element"]);

		if (Object::cast_to<ScriptEditorBase>(node) || Object::cast_to<EditorHelp>(node)) {
			return true;
		}
	}

	if (type == "files") {
		Vector<String> files = d["files"];

		if (files.is_empty()) {
			return false; // Weird.
		}

		for (const String &file : files) {
			if (document_editor_container->can_open_file(file)) {
				return true;
			}
		}
		return false;
	}

	return false;
}

void DocumentList::drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from) {
	if (!can_drop_data_fw(in_point, in_data_arg, in_from)) {
		return;
	}

	Dictionary d = in_data_arg;
	const String type = d.get("type", "");

	if (type == "script_list_element") {
		Entity *node = Object::cast_to<Entity>(d["script_list_element"]);

		ScriptEditorBase *seb = Object::cast_to<ScriptEditorBase>(node);
		EditorHelp *eh = Object::cast_to<EditorHelp>(node);
		if (seb || eh) {
			int new_index = 0;
			if (item_list->get_item_count() > 0) {
				int pos = 0;
				if (in_point == Vector2(Math::INF, Math::INF)) {
					if (item_list->is_anything_selected()) {
						pos = item_list->get_selected_items()[0];
					}
				} else {
					pos = item_list->get_item_at_position(in_point);
				}
				new_index = item_list->get_item_metadata(pos);
			}
			TabContainer *tab_container = document_editor_container->tab_container;
			tab_container->move_child(node, new_index);
			tab_container->set_current_tab(new_index);
			update_list();
		}
	}

	if (type == "files") {
		Vector<String> files = d["files"];

		int new_index = 0;
		if (item_list->get_item_count() > 0) {
			int pos = 0;
			if (in_point == Vector2(Math::INF, Math::INF)) {
				if (item_list->is_anything_selected()) {
					pos = item_list->get_selected_items()[0];
				}
			} else {
				pos = item_list->get_item_at_position(in_point);
			}
			new_index = item_list->get_item_metadata(pos);
		}
		TabContainer *tab_container = document_editor_container->tab_container;
		int num_tabs_before = tab_container->get_tab_count();
		for (const String &file : files) {
			if (!document_editor_container->can_open_file(file)) {
				continue;
			}

			Ref<Resource> res = document_editor_container->open_file(file);
			if (res.is_valid()) {
				const int num_tabs = tab_container->get_tab_count();
				if (num_tabs > num_tabs_before) {
					tab_container->move_child(tab_container->get_tab_control(tab_container->get_tab_count() - 1), new_index);
					num_tabs_before = num_tabs;
				} else if (num_tabs > 0) { // Maybe script was already open.
					tab_container->move_child(tab_container->get_current_tab_control(), new_index);
				}
			}
		}
		if (tab_container->get_tab_count() > 0) {
			tab_container->set_current_tab(new_index);
		}
		update_list();
	}
}

void DocumentList::_document_selected(int in_index) {
	document_editor_container->_go_to_tab(item_list->get_item_metadata(in_index), true);
}

void DocumentList::_document_clicked(int in_index, Vector2 in_local_mouse_pos, MouseButton in_mouse_button_index) {
	if (in_mouse_button_index == MouseButton::MIDDLE) {
		_document_selected(in_index);
		document_editor_container->_menu_option(DocumentEditorContainer::FILE_MENU_CLOSE);
	}

	if (in_mouse_button_index == MouseButton::RIGHT) {
		_show_context_menu();
	}
}

void DocumentList::_show_context_menu() {
	context_menu->clear();

	int selected = document_editor_container->tab_container->get_current_tab();
	if (selected < 0) {
		return;
	}

	ScriptEditorBase *seb = Object::cast_to<ScriptEditorBase>(document_editor_container->tab_container->get_tab_control(selected));
	const Ref<Resource> res = seb ? seb->get_edited_resource() : Ref<Resource>();
	const Ref<Script> script = res;
	{
		if (seb) {
			context_menu->add_shortcut(ED_GET_SHORTCUT("script_editor/save"), DocumentEditorContainer::FILE_MENU_SAVE);
			context_menu->add_separator();
		}
		context_menu->add_shortcut(ED_GET_SHORTCUT("script_editor/close_file"), DocumentEditorContainer::FILE_MENU_CLOSE);
		context_menu->add_shortcut(ED_GET_SHORTCUT("script_editor/close_other_tabs"), DocumentEditorContainer::FILE_MENU_CLOSE_OTHER_TABS);
		context_menu->add_shortcut(ED_GET_SHORTCUT("script_editor/close_tabs_below"), DocumentEditorContainer::FILE_MENU_CLOSE_TABS_BELOW);
		context_menu->add_shortcut(ED_GET_SHORTCUT("script_editor/close_all"), DocumentEditorContainer::FILE_MENU_CLOSE_ALL);
		if (document_editor_container->is_main_editor) {
			context_menu->add_shortcut(ED_GET_SHORTCUT("script_editor/close_docs"), DocumentEditorContainer::FILE_MENU_CLOSE_DOCS);
		}
		context_menu->add_separator();

		if (document_editor_container->is_main_editor && script.is_valid() && script->is_tool()) {
			context_menu->add_shortcut(ED_GET_SHORTCUT("script_editor/reload_script_soft"), DocumentEditorContainer::FILE_MENU_SOFT_RELOAD_TOOL);
			context_menu->add_shortcut(ED_GET_SHORTCUT("script_editor/run_file"), DocumentEditorContainer::FILE_MENU_RUN);
			context_menu->add_separator();
		}

		if (seb) {
			context_menu->add_shortcut(ED_GET_SHORTCUT("script_editor/copy_path"), DocumentEditorContainer::FILE_MENU_COPY_PATH);
			context_menu->add_shortcut(ED_GET_SHORTCUT("script_editor/copy_uid"), DocumentEditorContainer::FILE_MENU_COPY_UID);
			context_menu->add_shortcut(ED_GET_SHORTCUT("script_editor/show_in_file_system"), DocumentEditorContainer::FILE_MENU_SHOW_IN_FILE_SYSTEM);
			if (!document_editor_container->is_main_editor) {
				context_menu->add_shortcut(ED_SHORTCUT("script_editor/open_in_inspector", TTRC("Open File in Inspector")), DocumentEditorContainer::FILE_MENU_INSPECT);
				context_menu->add_shortcut(ED_SHORTCUT("script_editor/inspect_native_code", TTRC("Inspect Native Shader Code...")), DocumentEditorContainer::FILE_MENU_INSPECT_NATIVE_SHADER_CODE);
			}
			context_menu->add_separator();
		}

		context_menu->add_shortcut(ED_GET_SHORTCUT("script_editor/move_document_up"), DocumentEditorContainer::FILE_MENU_MOVE_UP);
		context_menu->add_shortcut(ED_GET_SHORTCUT("script_editor/move_document_down"), DocumentEditorContainer::FILE_MENU_MOVE_DOWN);
		context_menu->add_shortcut(ED_GET_SHORTCUT("script_editor/sort_documents"), DocumentEditorContainer::FILE_MENU_SORT);
	}

	{
		context_menu->set_item_disabled(context_menu->get_item_index(DocumentEditorContainer::FILE_MENU_SAVE), !seb);
		context_menu->set_item_disabled(context_menu->get_item_index(DocumentEditorContainer::FILE_MENU_CLOSE), document_editor_container->tab_container->get_tab_count() < 1);
		context_menu->set_item_disabled(context_menu->get_item_index(DocumentEditorContainer::FILE_MENU_CLOSE_OTHER_TABS), document_editor_container->tab_container->get_tab_count() <= 1);
		context_menu->set_item_disabled(context_menu->get_item_index(DocumentEditorContainer::FILE_MENU_CLOSE_TABS_BELOW), document_editor_container->tab_container->get_current_tab() >= document_editor_container->tab_container->get_tab_count() - 1);
		context_menu->set_item_disabled(context_menu->get_item_index(DocumentEditorContainer::FILE_MENU_CLOSE_ALL), document_editor_container->tab_container->get_tab_count() < 1);
		if (document_editor_container->is_main_editor) {
			context_menu->set_item_disabled(context_menu->get_item_index(DocumentEditorContainer::FILE_MENU_CLOSE_DOCS), !document_editor_container->_has_docs_tab());
			context_menu->set_item_disabled(context_menu->get_item_index(DocumentEditorContainer::FILE_MENU_SOFT_RELOAD_TOOL), script.is_null() || !script->is_tool());
			context_menu->set_item_disabled(context_menu->get_item_index(DocumentEditorContainer::FILE_MENU_RUN), script.is_null());
		}
		context_menu->set_item_disabled(context_menu->get_item_index(DocumentEditorContainer::FILE_MENU_COPY_PATH), res.is_null() || res->get_path().is_empty());
		context_menu->set_item_disabled(context_menu->get_item_index(DocumentEditorContainer::FILE_MENU_COPY_UID), res.is_null() || ResourceLoader::get_resource_uid(res->get_path()) == ResourceUID::INVALID_ID);
		context_menu->set_item_disabled(context_menu->get_item_index(DocumentEditorContainer::FILE_MENU_SHOW_IN_FILE_SYSTEM), res.is_null() || res->get_path().is_empty());
		if (!document_editor_container->is_main_editor) {
			context_menu->set_item_disabled(context_menu->get_item_index(DocumentEditorContainer::FILE_MENU_INSPECT), !seb);
			context_menu->set_item_disabled(context_menu->get_item_index(DocumentEditorContainer::FILE_MENU_INSPECT_NATIVE_SHADER_CODE), !seb);
		}
		context_menu->set_item_disabled(context_menu->get_item_index(DocumentEditorContainer::FILE_MENU_MOVE_UP), document_editor_container->tab_container->get_current_tab() <= 0);
		context_menu->set_item_disabled(context_menu->get_item_index(DocumentEditorContainer::FILE_MENU_MOVE_DOWN), document_editor_container->tab_container->get_current_tab() >= document_editor_container->tab_container->get_tab_count() - 1);
		context_menu->set_item_disabled(context_menu->get_item_index(DocumentEditorContainer::FILE_MENU_SORT), document_editor_container->tab_container->get_tab_count() <= 1);
	}

	// Context menu plugin.
	if (EditorContextMenuPluginManager::get_singleton()->has_plugins_for_slot(EditorContextMenuPlugin::CONTEXT_SLOT_SCRIPT_EDITOR)) {
		EditorContextMenuPlugin::OptionsData context_data = DocumentEditorContainer::get_context_data(document_editor_container->tab_container->get_tab_control(selected));
		EditorContextMenuPluginManager::get_singleton()->add_options_from_plugins(context_menu, EditorContextMenuPlugin::CONTEXT_SLOT_SCRIPT_EDITOR, context_data);
	}

	context_menu->set_position(get_screen_position() + get_local_mouse_position());
	context_menu->reset_size();
	context_menu->popup();
}

static void _find_scripts(Entity *in_base, Entity *in_current, HashSet<Ref<Script>> &out_used_scripts) {
	if (in_current != in_base && in_current->get_owner() != in_base) {
		return;
	}

	if (in_current->get_script_instance()) {
		Ref<Script> scr = in_current->get_script();
		if (scr.is_valid()) {
			out_used_scripts.insert(scr);
		}
	}

	for (Entity *child : in_current->iterate_children()) {
		_find_scripts(in_base, child, out_used_scripts);
	}
}

void DocumentList::update_list() {
	TabContainer *tab_container = document_editor_container->tab_container;
	const int num_open_editors = tab_container->get_tab_count();
	const Ref<Texture2D> &help_icon = get_editor_theme_icon(CACHED_NAME("Help"));

	HashSet<Ref<Script>> scripts_in_scene;
	if (document_editor_container->highlight_scene_scripts && num_open_editors > 0) {
		Entity *edited = EditorNode::get_singleton()->get_edited_scene();
		if (edited) {
			_find_scripts(edited, edited, scripts_in_scene);
		}
	}

	items.clear();
	items.reserve(num_open_editors);

	for (int i = 0; i < num_open_editors; i++) {
		ItemData item;
		item.index = i;
		item.display_name = tab_container->get_tab_title(i);

		Control *editor = tab_container->get_tab_control(i);
		ScriptEditorBase *seb = Object::cast_to<ScriptEditorBase>(editor);
		EditorHelp *eh = Object::cast_to<EditorHelp>(editor);
		if (seb) {
			const String &path = seb->get_edited_resource()->get_path();

			item.tooltip = path.is_empty() ? TTR("Unsaved file.") : path;
			item.icon = seb->get_theme_icon();

			TextEditorBase *teb = Object::cast_to<TextEditorBase>(seb);
			if (teb) {
				item.has_error = !teb->get_validation_success();
			}

			const Ref<Script> &scr = seb->get_edited_resource();
			if (scr.is_valid()) {
				item.used_in_scene = scripts_in_scene.has(scr);
				item.tool = scr->is_tool();
			}
		}
		if (eh) {
			const String name = eh->get_class().is_empty() ? TTR("Unknown Help Class") : eh->get_class().unquote();
			const String tooltip = vformat(TTR("%s Class Reference"), name);

			item.tooltip = tooltip;
			item.icon = help_icon;
		}

		items.push_back(item);
	}

	const String &filter_text = filter->get_text();
	if (!filter_text.is_empty()) {
		PackedStringArray search_names;
		for (ItemData &item : items) {
			item.hidden = true;
			search_names.append(item.display_name);
		}

		FuzzySearch fuzzy;
		fuzzy.set_case_sensitive(false);
		Vector<Ref<FuzzySearchMatch>> results = fuzzy.search_all(filter_text, search_names);

		for (const Ref<FuzzySearchMatch> &res : results) {
			items[res->get_original_index()].hidden = false;
		}
	}

	_update_item_list();
}

void DocumentList::_update_item_list() {
	item_list->clear();
	if (items.is_empty()) {
		return;
	}

	TabContainer *tab_container = document_editor_container->tab_container;
	const int current_index = tab_container->get_current_tab();

	Color tool_color = get_theme_color(CACHED_NAME("accent_color"), EditorStringName(Editor));
	tool_color.set_s(tool_color.get_s() * 1.5);
	Color used_item_bg_color = Color(0.5, 0.5, 0.5, 0.125);
	const Ref<Texture2D> &error_icon = get_editor_theme_icon(CACHED_NAME("Error"));

	for (const ItemData &item : items) {
		if (item.hidden) {
			continue;
		}
		item_list->add_item(item.display_name, item.icon);
		if (item.tool) {
			item_list->set_item_icon_modulate(-1, tool_color);
		}

		item_list->set_item_tooltip(-1, item.tooltip);
		item_list->set_item_metadata(-1, item.index); // Save the script's index in the tab container and not the filtered one.
		if (item.used_in_scene) {
			item_list->set_item_custom_bg_color(-1, used_item_bg_color);
		}
		if (item.has_error) {
			item_list->set_item_tag_icon(-1, error_icon);
		}
		if (item.index == current_index) {
			item_list->select(item_list->get_item_count() - 1);
		}
	}
	item_list->ensure_current_is_visible();

	// Update colors.
	if (!script_temperature_enabled) {
		return;
	}

	Color hot_color = get_theme_color(CACHED_NAME("accent_color"), EditorStringName(Editor));
	hot_color.set_s(hot_color.get_s() * 0.9);
	Color cold_color = get_theme_color(SCENE_NAME(font_color), EditorStringName(Editor));

	int edit_pass = document_editor_container->edit_pass;

	for (int i = 0; i < item_list->get_item_count(); i++) {
		int index = item_list->get_item_metadata(i);
		Entity *open_editor = tab_container->get_tab_control(index);
		if (!open_editor) {
			continue;
		}

		int pass = open_editor->get_meta("__editor_pass", -1);
		if (pass < 0) {
			continue;
		}

		int h = edit_pass - pass;
		if (h > temperature_history_size) {
			continue;
		}
		int non_zero_hist_size = (temperature_history_size == 0) ? 1 : temperature_history_size;
		float v = Math::ease(h / float(non_zero_hist_size), 0.4);

		item_list->set_item_custom_fg_color(i, hot_color.lerp(cold_color, v));
	}
}

void DocumentList::ensure_current_is_visible() {
	item_list->ensure_current_is_visible();
}

void DocumentList::goto_next_document(bool in_previous) {
	if (item_list->get_item_count() == 0) {
		return;
	}
	int next_tab = item_list->get_current() + (in_previous ? -1 : 1);
	next_tab = Math::wrapi(next_tab, 0, item_list->get_item_count());
	document_editor_container->_go_to_tab(item_list->get_item_metadata(next_tab), true);
}

void DocumentList::update_editor_settings() {
	script_temperature_enabled = GET_EDITOR_SETTING("text_editor/script_list/script_temperature_enabled");
	temperature_history_size = GET_EDITOR_SETTING("text_editor/script_list/script_temperature_history_size");

	update_list();
}

DocumentList::DocumentList(DocumentEditorContainer *in_document_editor_container) {
	document_editor_container = in_document_editor_container;
	set_v_size_flags(SIZE_EXPAND_FILL);

	filter = heap_new(LineEdit);
	filter->set_clear_button_enabled(true);
	filter->set_placeholder(TTRC("Filter Documents"));
	filter->set_accessibility_name(TTRC("Filter Documents"));
	filter->connect(SCENE_NAME(text_changed), member_callable(this, &DocumentList::update_list).unbind(1));
	add_child(filter);

	item_list = heap_new(ItemList);
	item_list->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	item_list->set_custom_minimum_size(Size2(60, 40) * EDSCALE);
	item_list->set_v_size_flags(SIZE_EXPAND_FILL);
	item_list->set_theme_type_variation("ItemListSecondary");
	item_list->set_allow_rmb_select(true);
	item_list->connect("item_clicked", member_callable(this, &DocumentList::_document_clicked));
	item_list->connect(SCENE_NAME(item_selected), member_callable(this, &DocumentList::_document_selected));
	add_child(item_list);
	SET_DRAG_FORWARDING_GCD(item_list, DocumentList);

	context_menu = heap_new(PopupMenu);
	add_child(context_menu);
	context_menu->connect(SCENE_NAME(id_pressed), member_callable(document_editor_container, &DocumentEditorContainer::_menu_option));
}

/////////////////////////////////

void DocumentOutline::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_THEME_CHANGED: {
			sort_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("Sort")));

			update_visibility();
		} break;
	}
}

void DocumentOutline::_tree_selected() {
	if (updating_outline) {
		return;
	}
	Control *active_editor = document_editor_container->get_active_editor();
	int line = tree->get_selected()->get_metadata(0);
	if (TextEditorBase *teb = Object::cast_to<TextEditorBase>(active_editor)) {
		teb->goto_line_centered(line);
	} else if (EditorHelp *eh = Object::cast_to<EditorHelp>(active_editor)) {
		eh->scroll_to_section(line);
	}
}

void DocumentOutline::_toggle_sort(bool in_alphabetic_sort) {
	EditorSettings::get_singleton()->set("text_editor/script_list/sort_members_outline_alphabetically", in_alphabetic_sort);
	update_outline();
}

void DocumentOutline::update_editor_settings() {
	members_overview_enabled = GET_EDITOR_SETTING("text_editor/script_list/show_members_overview");
	help_overview_enabled = GET_EDITOR_SETTING("text_editor/help/show_help_index");
	update_visibility();
}

void DocumentOutline::update_outline() {
	String selected;
	if (tree->is_anything_selected()) {
		selected = tree->get_selected()->get_meta("function");
	}

	Control *active_editor = document_editor_container->get_active_editor();
	if (current_editor != active_editor) {
		selected = ""; // Script/doc changed, forget the last selection.
	}
	current_editor = active_editor;

	updating_outline = true;

	tree->clear();
	tree->create_item();

	if (CodeEditorBase *ceb = Object::cast_to<CodeEditorBase>(active_editor)) {
		PackedStringArray functions = ceb->get_functions();
		if (GET_EDITOR_SETTING("text_editor/script_list/sort_members_outline_alphabetically")) {
			functions.sort();
		}

		const String &filter_text = filter->get_text();
		HashMap<String, TreeItem *> parents;
		Color disabled_color = get_theme_color(CACHED_NAME("font_disabled_color"), EditorStringName(Editor));

		if (filter_text.is_empty()) {
			for (const String &function_name : functions) {
				TreeItem *parent = tree->get_root();
				String name = function_name.get_slicec(':', 0);

				// Organize functions inside subclasses.
				Vector<String> subclasses = name.split(".");
				if (!subclasses.is_empty()) {
					int last = subclasses.size() - 1;
					name = subclasses[last];
					subclasses.remove_at(last); // Remove the function itself.

					for (const String &subclass : subclasses) {
						if (parents.has(subclass)) {
							parent = parents[subclass];
						} else {
							parent = tree->create_item(parent);
							parent->set_text(0, subclass);
							parent->set_selectable(0, false);
							parent->set_custom_color(0, disabled_color);
							parents[subclass] = parent;
						}
					}
				}

				TreeItem *ti = tree->create_item(parent);
				ti->set_text(0, name);
				int line = function_name.get_slicec(':', 1).to_int() - 1;
				ti->set_metadata(0, line);
				ti->set_meta("function", function_name);
				if (selected == function_name) {
					ti->select(0);
				}
			}
		} else {
			PackedStringArray search_names;
			for (const String &function_name : functions) {
				search_names.append(function_name.get_slicec(':', 0));
			}

			FuzzySearch fuzzy;
			fuzzy.set_case_sensitive(false);
			Vector<Ref<FuzzySearchMatch>> results = fuzzy.search_all(filter_text, search_names);

			for (const Ref<FuzzySearchMatch> &res : results) {
				TreeItem *parent = tree->get_root();
				String function_name = functions[res->get_original_index()];
				String name = function_name.get_slicec(':', 0);

				// Organize functions inside subclasses.
				Vector<String> subclasses = name.split(".");
				if (!subclasses.is_empty()) {
					int last = subclasses.size() - 1;
					name = subclasses[last];
					subclasses.remove_at(last); // Remove the function itself.

					for (const String &subclass : subclasses) {
						if (parents.has(subclass)) {
							parent = parents[subclass];
						} else {
							parent = tree->create_item(parent);
							parent->set_text(0, subclass);
							parent->set_selectable(0, false);
							parent->set_custom_color(0, disabled_color);
							parents[subclass] = parent;
						}
					}
				}

				TreeItem *ti = tree->create_item(parent);
				ti->set_text(0, name);
				int line = function_name.get_slicec(':', 1).to_int() - 1;
				ti->set_metadata(0, line);
				ti->set_meta("function", function_name);
				if (selected == function_name) {
					ti->select(0);
				}
			}
		}
	} else if (EditorHelp *eh = Object::cast_to<EditorHelp>(active_editor)) {
		const Vector<Pair<String, int>> sections = eh->get_sections();
		for (const Pair<String, int> &section : sections) {
			TreeItem *ti = tree->create_item();
			ti->set_text(0, section.first);
			ti->set_metadata(0, section.second);
			ti->set_meta("function", section.first);
			if (selected == section.first) {
				ti->select(0);
			}
		}
	}
	updating_outline = false;
}

void DocumentOutline::update_visibility() {
	Control *active_editor = document_editor_container->get_active_editor();
	ScriptEditorBase *seb = Object::cast_to<ScriptEditorBase>(active_editor);
	EditorHelp *eh = Object::cast_to<EditorHelp>(active_editor);

	bool members_overview_visible = members_overview_enabled && seb && seb->show_members_overview();
	bool help_overview_visible = help_overview_enabled && eh;

	buttons_hbox->set_visible(members_overview_visible);
	set_visible(members_overview_visible || help_overview_visible);

	bool use_monospace_font = members_overview_visible && GET_EDITOR_SETTING("interface/theme/use_monospace_font_for_editor_symbols");
	if (use_monospace_font) {
		Ref<Font> monospace_font = get_theme_font(CACHED_NAME("source"), EditorStringName(EditorFonts));
		if (tree->get_theme_font(SCENE_NAME(font)) != monospace_font) {
			tree->add_theme_font_override(SCENE_NAME(font), monospace_font);
		}
	} else if (tree->has_theme_font_override(SCENE_NAME(font))) {
		tree->remove_theme_font_override(SCENE_NAME(font));
	}
}

DocumentOutline::DocumentOutline(DocumentEditorContainer *in_document_editor_container) {
	document_editor_container = in_document_editor_container;
	buttons_hbox = heap_new(HBoxContainer);

	filter = heap_new(FilterLineEdit);
	filter->set_placeholder(TTRC("Filter Methods"));
	filter->set_accessibility_name(TTRC("Filter Methods"));
	filter->set_clear_button_enabled(true);
	filter->set_h_size_flags(SIZE_EXPAND_FILL);
	filter->connect(SCENE_NAME(text_changed), member_callable(this, &DocumentOutline::update_outline).unbind(1));
	buttons_hbox->add_child(filter);

	sort_button = heap_new(Button);
	sort_button->set_theme_type_variation(SCENE_NAME(FlatButton));
	sort_button->set_tooltip_text(TTRC("Toggle alphabetical sorting of the method list."));
	sort_button->set_toggle_mode(true);
	sort_button->set_pressed(GET_EDITOR_SETTING("text_editor/script_list/sort_members_outline_alphabetically"));
	sort_button->connect(SCENE_NAME(toggled), member_callable(this, &DocumentOutline::_toggle_sort));
	buttons_hbox->add_child(sort_button);

	add_child(buttons_hbox);

	tree = heap_new(Tree);
	filter->set_forward_control(tree);
	tree->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	tree->set_theme_type_variation("TreeSecondary");
	tree->add_theme_constant_override("h_separation", 0);
	tree->set_allow_reselect(true);
	tree->set_allow_rmb_select(true);
	tree->set_hide_root(true);
	tree->set_hide_folding(true);
	tree->set_custom_minimum_size(Size2(0, 40 * EDSCALE));
	tree->set_v_size_flags(SIZE_EXPAND_FILL);
	tree->connect(SCENE_NAME(item_selected), member_callable(this, &DocumentOutline::_tree_selected));
	add_child(tree);
}

/*** SCRIPT EDITOR ******/

String DocumentEditorContainer::_get_debug_tooltip(const String &in_text, Entity *in_se) {
	if (GET_EDITOR_SETTING("text_editor/behavior/documentation/enable_tooltips")) {
		return String();
	}

	// NOTE: See also `ScriptTextEditor::_show_symbol_tooltip()` for documentation tooltips enabled.
	String debug_value = EditorDebuggerNode::get_singleton()->get_var_value(in_text);
	if (!debug_value.is_empty()) {
		constexpr int DISPLAY_LIMIT = 1024;
		if (debug_value.size() > DISPLAY_LIMIT) {
			debug_value = debug_value.left(DISPLAY_LIMIT) + "... " + TTR("(truncated)");
		}
		debug_value = TTR("Current value: ") + debug_value;
	}

	return debug_value;
}

void DocumentEditorContainer::_resource_created(Ref<Resource> in_res) {
	EditorNode::get_singleton()->push_item(in_res.ptr());
}

void DocumentEditorContainer::_goto_script_line(Ref<RefCounted> in_script, int in_line) {
	Ref<Script> scr = Object::cast_to<Script>(*in_script);
	if (scr.is_valid() && (scr->has_source_code() || scr->get_path().is_resource_file())) {
		if (edit(in_script, in_line, 0)) {
			EditorNode::get_singleton()->push_item(in_script.ptr());
		}
	}
}

void DocumentEditorContainer::_change_execution(Ref<RefCounted> in_script, int in_line, bool in_set_arg) {
	Ref<Script> scr = Object::cast_to<Script>(*in_script);
	if (scr.is_valid() && (scr->has_source_code() || scr->get_path().is_resource_file())) {
		for (int i = 0; i < tab_container->get_tab_count(); i++) {
			if (TextEditorBase *teb = Object::cast_to<TextEditorBase>(tab_container->get_tab_control(i))) {
				if ((scr.is_valid() && teb->get_edited_resource() == in_script) || teb->get_edited_resource()->get_path() == scr->get_path()) {
					if (in_set_arg) {
						teb->set_executing_line(in_line);
					} else {
						teb->clear_executing_line();
					}
				}
			}
		}
	}
}

void DocumentEditorContainer::_set_breakpoint(Ref<RefCounted> in_script, int in_line, bool in_enabled) {
	Ref<Script> scr = Object::cast_to<Script>(*in_script);
	if (scr.is_valid() && (scr->has_source_code() || scr->get_path().is_resource_file())) {
		// Update if open.
		for (int i = 0; i < tab_container->get_tab_count(); i++) {
			CodeEditorBase *ceb = Object::cast_to<CodeEditorBase>(tab_container->get_tab_control(i));
			if (ceb && ceb->get_edited_resource()->get_path() == scr->get_path()) {
				ceb->set_breakpoint(in_line, in_enabled);
				return;
			}
		}

		// Handle closed.
		Dictionary state = script_editor_cache->get_value(scr->get_path(), "state");
		Array breakpoints;
		if (state.has("breakpoints")) {
			breakpoints = state["breakpoints"];
		}

		if (breakpoints.has(in_line)) {
			if (!in_enabled) {
				breakpoints.erase(in_line);
			}
		} else if (in_enabled) {
			breakpoints.push_back(in_line);
		}
		state["breakpoints"] = breakpoints;
		script_editor_cache->set_value(scr->get_path(), "state", state);
		EditorDebuggerNode::get_singleton()->set_breakpoint(scr->get_path(), in_line + 1, in_enabled);
	}
}

void DocumentEditorContainer::_clear_breakpoints() {
	for (int i = 0; i < tab_container->get_tab_count(); i++) {
		if (CodeEditorBase *ceb = Object::cast_to<CodeEditorBase>(tab_container->get_tab_control(i))) {
			ceb->clear_breakpoints();
		}
	}

	// Clear from closed scripts.
	Vector<String> cached_editors = script_editor_cache->get_sections();
	for (const String &E : cached_editors) {
		Array breakpoints = _get_cached_breakpoints_for_script(E);
		for (int breakpoint : breakpoints) {
			EditorDebuggerNode::get_singleton()->set_breakpoint(E, (int)breakpoint + 1, false);
		}

		if (breakpoints.size() > 0) {
			Dictionary state = script_editor_cache->get_value(E, "state");
			state["breakpoints"] = Array();
			script_editor_cache->set_value(E, "state", state);
		}
	}
}

Array DocumentEditorContainer::_get_cached_breakpoints_for_script(const String &in_path) const {
	if (!ResourceLoader::exists(in_path, "Script") || in_path.begins_with("local://") || !script_editor_cache->has_section_key(in_path, "state")) {
		return Array();
	}

	Dictionary state = script_editor_cache->get_value(in_path, "state");
	if (!state.has("breakpoints")) {
		return Array();
	}
	return state["breakpoints"];
}

ScriptEditorBase *DocumentEditorContainer::_get_current_editor() const {
	return Object::cast_to<ScriptEditorBase>(tab_container->get_current_tab_control());
}

// A tab that is no script, such as a help page, has no mode.
LogicModes::Mode DocumentEditorContainer::_get_tab_mode(const Control *in_tab) {
	if (Object::cast_to<GraphScriptEditor>(in_tab) != nullptr) {
		return MODE_VISUAL;
	}
	return Object::cast_to<ScriptEditorBase>(in_tab) != nullptr ? MODE_CODE : MODE_NONE;
}

Control *DocumentEditorContainer::_find_mode_tab(Mode in_mode) const {
	Control *last = Object::cast_to<Control>(ObjectRegistry::get_instance(last_mode_tab[in_mode]));
	if (last != nullptr && tab_container->get_tab_idx_from_control(last) >= 0) {
		return last;
	}
	for (int i = 0; i < tab_container->get_tab_count(); i++) {
		if (_get_tab_mode(tab_container->get_tab_control(i)) == in_mode) {
			return tab_container->get_tab_control(i);
		}
	}
	return nullptr;
}

bool DocumentEditorContainer::wants_mode_area(Mode in_selected, const Control *in_current) {
	if (in_current == nullptr) {
		return true;
	}
	const Mode shown = _get_tab_mode(in_current);
	return shown != MODE_NONE && shown != in_selected;
}

// The area offers to create or open a file. It never opens a dialog by itself, so the user chooses.
Control *DocumentEditorContainer::_make_mode_area() {
	CenterContainer *area = heap_new(CenterContainer);
	area->set_v_size_flags(SIZE_EXPAND_FILL);
	area->set_h_size_flags(SIZE_EXPAND_FILL);

	VBoxContainer *column = heap_new(VBoxContainer);
	column->add_theme_constant_override("separation", 12 * EDSCALE);
	area->add_child(column);

	mode_area_title = heap_new(Label);
	mode_area_title->set_theme_type_variation("HeaderSmall");
	mode_area_title->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_CENTER);
	column->add_child(mode_area_title);

	HBoxContainer *buttons = heap_new(HBoxContainer);
	buttons->set_alignment(BoxContainer::ALIGNMENT_CENTER);
	column->add_child(buttons);

	mode_area_new = heap_new(Button);
	mode_area_new->set_text(TTRC("New Script..."));
	mode_area_new->connect(SCENE_NAME(pressed), member_callable(this, &DocumentEditorContainer::_menu_option).bind(FILE_MENU_NEW));
	buttons->add_child(mode_area_new);

	Button *open = heap_new(Button);
	open->set_text(TTRC("Open..."));
	open->connect(SCENE_NAME(pressed), member_callable(this, &DocumentEditorContainer::_menu_option).bind(FILE_MENU_OPEN));
	buttons->add_child(open);
	return area;
}

void DocumentEditorContainer::_update_mode_area() {
	if (mode_area == nullptr) {
		return;
	}
	const bool shown = wants_mode_area(mode_selected, tab_container->get_current_tab_control());
	mode_area->set_visible(shown);
	tab_container->set_visible(!shown);

	const bool code = mode_selected == MODE_CODE;
	mode_area_title->set_text(code ? TTR("No code file is open.") : TTR("No graph script is open."));
}

void DocumentEditorContainer::_register_text_file(const String &in_file) {
	if (EditorFileSystem::get_singleton() && textfile_extensions.has(in_file.get_extension())) {
		EditorFileSystem::get_singleton()->update_file(in_file);
	}
}

void DocumentEditorContainer::_code_files_created(const PackedStringArray &in_paths) {
	for (const String &path : in_paths) {
		_register_text_file(path);
		open_file(path);
	}
}

// One place changes the selected mode, so the area and the header never disagree with it.
void DocumentEditorContainer::_select_mode(Mode in_mode) {
	mode_selected = in_mode;
	_update_mode_area();
	if (mode_listener.is_valid()) {
		mode_listener.call();
	}
}

// The selection follows the tab the user goes to. A help page has no mode and leaves it as it was.
void DocumentEditorContainer::_follow_current_tab() {
	const Mode shown = _get_tab_mode(tab_container->get_current_tab_control());
	_select_mode(shown == MODE_NONE ? mode_selected : shown);
}

// A mode with no tab open shows its area, so the user can create a file or leave.
void DocumentEditorContainer::show_mode(Mode in_mode) {
	if (in_mode == MODE_NONE) {
		return;
	}
	Control *tab = _find_mode_tab(in_mode);
	if (tab != nullptr) {
		tab_container->set_current_tab(tab_container->get_tab_idx_from_control(tab));
	}
	_select_mode(in_mode);
}

void DocumentEditorContainer::_update_history_arrows() {
	script_back->set_disabled(history_pos <= 0);
	script_forward->set_disabled(history_pos >= history.size() - 1);
}

void DocumentEditorContainer::_save_new_history(const Dictionary &in_state_arg, Control *in_control) {
	if (restoring_layout) {
		return;
	}

	if (history_pos >= 0 && history_pos < history.size()) {
		if (history[history_pos].control == in_control) {
			if (history[history_pos].state == in_state_arg) {
				return;
			}
			if (in_state_arg["row"] == history[history_pos].state["row"]) {
				_save_previous_state(in_state_arg, in_control);
				return;
			}
		}
	}

	ScriptHistory sh;
	sh.control = in_control;
	sh.state = in_state_arg;

	history.resize(history_pos + 1);
	history.push_back(sh);
	_compress_history_patterns(true);

	for (int i = history.size() - 1; i >= 0; i--) {
		if (history[i].control == tab_container->get_current_tab_control()) {
			history_pos = i;
			break;
		}
	}

	_update_history_arrows();
}

void DocumentEditorContainer::_save_previous_state(const Dictionary &in_state_arg, Control *in_control) {
	if (history_pos < 0 || history_pos >= history.size()) {
		return;
	}
	ScriptHistory sh = history[history_pos];
	if (sh.control != in_control) {
		return;
	}
	history.write[history_pos].state = in_state_arg;
}

// Compress the history and remove duplicate patterns.
// Example 1: If the history is ...ABAB..., it will be compressed to ...AB....
// Example 2: If the history is ...ABCABC..., it will be compressed to ...ABC....
void DocumentEditorContainer::_compress_history_patterns(bool in_once) {
	bool stop = false;
	bool changed = true;
	int iterations = 0;

	while (!stop && changed && history.size() > 1 && iterations++ < 100) {
		changed = false;
		for (int end_idx = history.size() - 1; end_idx >= 1; end_idx--) {
			bool found_duplicate = false;
			int max_possible_len = (end_idx + 1) / 2;

			for (int len = 1; len <= max_possible_len; len++) {
				// Compare [first_start, first_start + len) and [second_start, second_start + len)
				int second_start = end_idx - len + 1;
				int first_start = second_start - len;

				if (first_start < 0) {
					continue;
				}

				bool is_match = true;

				for (int k = 0; k < len; k++) {
					const ScriptHistory &h1 = history[first_start + k];
					const ScriptHistory &h2 = history[second_start + k];

					if (h1.control != h2.control || h1.state["row"] != h2.state["row"]) {
						is_match = false;
						break;
					}
				}

				if (is_match) {
					for (int r = 0; r < len; r++) {
						history.remove_at(first_start);
					}

					if (history_pos >= second_start) {
						history_pos -= len;
					} else if (first_start <= history_pos && history_pos < second_start) {
						history_pos = first_start;
					}

					found_duplicate = true;
					changed = true;
					stop = in_once;
					break;
				}
			}

			if (found_duplicate) {
				break;
			}
		}
	}

	if (history.is_empty()) {
		history_pos = -1;
	} else {
		if (history_pos >= history.size()) {
			history_pos = history.size() - 1;
		}
		if (history_pos < -1) {
			history_pos = -1;
		}
	}
}

void DocumentEditorContainer::_go_to_tab(int in_idx_arg, bool in_save_history) {
	if (restoring_layout) {
		return;
	}
	if (ScriptEditorBase *current = _get_current_editor()) {
		if (current->is_unsaved()) {
			current->apply_code();
		}
	}

	Control *c = tab_container->get_tab_control(in_idx_arg);
	if (!c) {
		return;
	}

	tab_container->set_current_tab(in_idx_arg);
	_follow_current_tab();

	c = tab_container->get_current_tab_control();

	if (ScriptEditorBase *seb = Object::cast_to<ScriptEditorBase>(c)) {
		if (is_visible_in_stage() && !grab_focus_block) {
			seb->ensure_focus();
		}

		TextEditorBase *teb = Object::cast_to<TextEditorBase>(c);
		if (in_save_history && teb) {
			ScriptEditorNavigationMarker::get_singleton()->locate_begin();
			teb->trigger_history_save_on_navigate();
			ScriptEditorNavigationMarker::get_singleton()->locate_end();
		}

		Ref<Script> scr = seb->get_edited_resource();
		if (scr.is_valid()) {
			ScriptEditor::get_singleton()->notify_script_changed(scr);
		}

		seb->validate_script();
	}

	if (EditorHelp *eh = Object::cast_to<EditorHelp>(c)) {
		if (is_visible_in_stage()) {
			eh->set_focused();
		}

		if (in_save_history) {
			ScriptEditorNavigationMarker::get_singleton()->locate_begin();
			eh->trigger_history_save_on_navigate();
			ScriptEditorNavigationMarker::get_singleton()->locate_end();
		}
	}

	c->set_meta("__editor_pass", ++edit_pass);
	_update_history_arrows();
}

void DocumentEditorContainer::_add_recent_script(const String &in_path) {
	if (in_path.is_empty()) {
		return;
	}

	Array rc = EditorSettings::get_singleton()->get_project_metadata("recent_files", config_section, Array());
	if (rc.has(in_path)) {
		rc.erase(in_path);
	}
	rc.push_front(in_path);
	if (rc.size() > 10) {
		rc.resize(10);
	}

	EditorSettings::get_singleton()->set_project_metadata("recent_files", config_section, rc);
	_update_recent_scripts();
}

void DocumentEditorContainer::_update_recent_scripts() {
	Array rc = EditorSettings::get_singleton()->get_project_metadata("recent_files", config_section, Array());
	recent_scripts->clear();

	String path;
	for (int i = 0; i < rc.size(); i++) {
		path = rc[i];
		recent_scripts->add_item(path.replace("res://", ""));
	}

	recent_scripts->add_separator();
	recent_scripts->add_shortcut(ED_GET_SHORTCUT("script_editor/clear_recent"));
	recent_scripts->set_item_auto_translate_mode(-1, AUTO_TRANSLATE_MODE_ALWAYS);
	recent_scripts->set_item_disabled(-1, rc.is_empty());

	recent_scripts->reset_size();
}

void DocumentEditorContainer::_open_recent_script(int in_idx_arg) {
	// clear button
	if (in_idx_arg == recent_scripts->get_item_count() - 1) {
		EditorSettings::get_singleton()->set_project_metadata("recent_files", config_section, Array());
		member_callable(this, &DocumentEditorContainer::_update_recent_scripts).call_deferred();
		return;
	}

	Array rc = EditorSettings::get_singleton()->get_project_metadata("recent_files", config_section, Array());
	RETURN_IF_BAD_INDEX(in_idx_arg, rc.size());

	String path = rc[in_idx_arg];
	// if its not on disk its a help file or deleted
	if (FileAccess::exists(path)) {
		if (_get_recognized_extensions().find(path.get_extension())) {
			Ref<Resource> scr = ResourceLoader::load(path);
			if (scr.is_valid()) {
				edit(scr, true);
				return;
			}
		}

		Error err;
		Ref<TextFile> text_file = _load_text_file(path, &err);
		if (text_file.is_valid()) {
			edit(text_file, true);
			return;
		}
		// if it's a path then it's most likely a deleted file not help
	} else if (path.contains("::")) {
		// built-in script
		String res_path = path.get_slice("::", 0);
		EditorNode::get_singleton()->load_scene_or_resource(res_path, false, false);

		Ref<Script> scr = ResourceLoader::load(path);
		if (scr.is_valid()) {
			edit(scr, true);
			return;
		}
	} else if (!path.is_resource_file()) {
		_help_class_open(path);
		return;
	}

	rc.remove_at(in_idx_arg);
	EditorSettings::get_singleton()->set_project_metadata("recent_files", config_section, rc);
	_update_recent_scripts();
	_show_error_dialog(path);
}

void DocumentEditorContainer::_show_error_dialog(const String &in_path) {
	error_dialog->set_text(vformat(TTR("Can't open '%s'. The file could have been moved or deleted."), in_path));
	error_dialog->popup_centered();
}

void DocumentEditorContainer::_close_tab(int in_idx_arg, bool in_save) {
	int selected = in_idx_arg;
	if (selected < 0 || selected >= tab_container->get_tab_count()) {
		return;
	}

	Entity *tselected = tab_container->get_tab_control(selected);

	if (ScriptEditorBase *current = Object::cast_to<ScriptEditorBase>(tselected)) {
		Ref<Resource> file = current->get_edited_resource();
		if (in_save && file.is_valid()) {
			// Do not try to save internal scripts, but prompt to save in-memory
			// scripts which are not saved to disk yet (have empty path).
			if (!file->is_built_in()) {
				save_current_script();
			}
		}
		if (file.is_valid()) {
			if (!file->get_path().is_empty()) {
				// Only saved scripts can be restored.
				previous_scripts.push_back(file->get_path());
			}

			Ref<Script> scr = file;
			if (scr.is_valid()) {
				ScriptEditor::get_singleton()->notify_script_close(scr);
			}
		}
	}

	// Roll back to previous tab instead of just previous history state
	_roll_back_to_pre_tab();

	// Remove all history states related to the closed tab.
	for (int i = 0; i < history.size(); i++) {
		if (history[i].control == tselected) {
			history.remove_at(i);
			i--;
			history_pos--;
		}
	}

	_compress_history_patterns(false);

	int idx = tab_container->get_current_tab();
	if (TextEditorBase *current = Object::cast_to<TextEditorBase>(tselected)) {
		_save_editor_state(current);
	}
	heap_delete(tselected);

	if (script_close_queue.is_empty()) {
		if (idx >= tab_container->get_tab_count()) {
			idx = tab_container->get_tab_count() - 1;
		}
		if (idx >= 0) {
			if (history_pos >= 0) {
				idx = tab_container->get_tab_idx_from_control(history[history_pos].control);
			}
			_go_to_tab(idx, true);
		} else {
			_update_history_arrows();
			_update_mode_area();
		}

		_update_filenames();
		_save_layout();
		_update_find_replace_bar();
	}
}

void DocumentEditorContainer::_close_current_tab(bool in_save) {
	_close_tab(tab_container->get_current_tab(), in_save);
}

void DocumentEditorContainer::_close_discard_current_tab(const String &in_str) {
	ScriptEditorBase *seb = _get_current_editor();
	if (seb) {
		Ref<Script> scr = seb->get_edited_resource();
		if (scr.is_valid()) {
			scr->reload_from_file();
		}
	}
	_close_tab(tab_container->get_current_tab(), false);
	erase_tab_confirm->hide();
}

void DocumentEditorContainer::_close_docs_tab() {
	int child_count = tab_container->get_tab_count();
	for (int i = child_count - 1; i >= 0; i--) {
		if (Object::cast_to<EditorHelp>(tab_container->get_tab_control(i))) {
			_close_tab(i, true);
		}
	}
}

void DocumentEditorContainer::_copy_script_path() {
	if (ScriptEditorBase *seb = _get_current_editor()) {
		Ref<Resource> scr = seb->get_edited_resource();
		DisplaySystem::get_singleton()->clipboard_set(scr->get_path());
	}
}

void DocumentEditorContainer::_copy_script_uid() {
	if (ScriptEditorBase *seb = _get_current_editor()) {
		Ref<Resource> scr = seb->get_edited_resource();
		ResourceUID::ID uid = ResourceLoader::get_resource_uid(scr->get_path());
		DisplaySystem::get_singleton()->clipboard_set(ResourceUID::get_singleton()->id_to_text(uid));
	}
}

void DocumentEditorContainer::_close_other_tabs() {
	int current_idx = tab_container->get_current_tab();
	for (int i = tab_container->get_tab_count() - 1; i >= 0; i--) {
		if (i != current_idx) {
			script_close_queue.push_back(i);
		}
	}
	_queue_close_tabs();
}

void DocumentEditorContainer::_close_tabs_below() {
	int current_idx = tab_container->get_current_tab();
	for (int i = tab_container->get_tab_count() - 1; i > current_idx; i--) {
		script_close_queue.push_back(i);
	}
	_go_to_tab(current_idx, true);
	_queue_close_tabs();
}

void DocumentEditorContainer::_close_all_tabs() {
	for (int i = tab_container->get_tab_count() - 1; i >= 0; i--) {
		script_close_queue.push_back(i);
	}
	_queue_close_tabs();
}

void DocumentEditorContainer::_queue_close_tabs() {
	while (!script_close_queue.is_empty()) {
		int idx = script_close_queue.front()->get();
		script_close_queue.pop_front();

		tab_container->set_current_tab(idx);
		ScriptEditorBase *seb = Object::cast_to<ScriptEditorBase>(tab_container->get_tab_control(idx));
		if (seb) {
			// Maybe there are unsaved changes.
			if (seb->is_unsaved()) {
				_ask_close_current_unsaved_tab(seb);
				erase_tab_confirm->connect(SCENE_NAME(visibility_changed), member_callable(this, &DocumentEditorContainer::_queue_close_tabs), CONNECT_ONE_SHOT);
				break;
			}
		}

		_close_current_tab(false);
	}
	_update_find_replace_bar();
}

void DocumentEditorContainer::_ask_close_current_unsaved_tab(ScriptEditorBase *in_seb) {
	erase_tab_confirm->set_text(TTR("Close and save changes?") + "\n\"" + in_seb->get_document_name() + "\"");
	erase_tab_confirm->popup_centered();
}

void DocumentEditorContainer::_resave_scripts(const String &in_str) {
	apply_scripts();

	for (int i = 0; i < tab_container->get_tab_count(); i++) {
		ScriptEditorBase *seb = Object::cast_to<ScriptEditorBase>(tab_container->get_tab_control(i));
		if (!seb) {
			continue;
		}

		Ref<Resource> scr = seb->get_edited_resource();

		if (scr->is_built_in()) {
			continue; // Internal script, who cares.
		}

		_auto_format_text(seb);

		Ref<TextFile> text_file = scr;
		if (text_file.is_valid()) {
			seb->apply_code();
			_save_text_file(text_file, text_file->get_path());
			break;
		} else {
			EditorNode::get_singleton()->save_resource(scr);
		}
		seb->tag_saved_version();
	}

	disk_changed->hide();
}

void DocumentEditorContainer::_res_saved_callback(const Ref<Resource> &in_res) {
	for (int i = 0; i < tab_container->get_tab_count(); i++) {
		if (ScriptEditorBase *seb = Object::cast_to<ScriptEditorBase>(tab_container->get_tab_control(i))) {
			if (seb->get_edited_resource() == in_res) {
				seb->tag_saved_version();
				// Whoever saved it, the file now matches the tab, so there is no change on disk to ask about.
				seb->edited_file_data.last_modified_time = FileAccess::get_modified_time(in_res->get_path());
			}
		}
	}

	if (in_res.is_valid()) {
		// In case the Resource has built-in scripts.
		_mark_built_in_scripts_as_saved(in_res->get_path());
	}

	_update_filenames();
	Ref<Script> scr = in_res;
	if (scr.is_valid()) {
		trigger_live_script_reload(scr->get_path());
	}
}

void DocumentEditorContainer::_scene_saved_callback(const String &in_path) {
	// If scene was saved, mark all built-in scripts from that scene as saved.
	_mark_built_in_scripts_as_saved(in_path);
}

void DocumentEditorContainer::_mark_built_in_scripts_as_saved(const String &in_parent_path) {
	for (int i = 0; i < tab_container->get_tab_count(); i++) {
		ScriptEditorBase *seb = Object::cast_to<ScriptEditorBase>(tab_container->get_tab_control(i));
		if (!seb) {
			continue;
		}

		Ref<Resource> edited_res = seb->get_edited_resource();
		if (!edited_res->is_built_in()) {
			continue; // External script, who cares.
		}

		if (edited_res->get_path().get_slice("::", 0) != in_parent_path) {
			continue; // Wrong scene.
		}
		seb->tag_saved_version();

		Ref<Script> scr = edited_res;
		if (scr.is_valid()) {
			trigger_live_script_reload(scr->get_path());
			clear_docs_from_script(scr);
			if (scr->is_tool()) {
				scr->get_language()->reload_tool_script(edited_res);
			} else {
				scr->get_language()->reload_scripts({ scr });
			}
			update_docs_from_script(scr);
		}
	}
}

void DocumentEditorContainer::trigger_live_script_reload(const String &in_script_path) {
	if (!script_paths_to_reload.has(in_script_path)) {
		Ref<Script> reloaded_script = ResourceCache::get_ref(in_script_path);
		if (reloaded_script.is_null()) {
			reloaded_script = ResourceLoader::load(in_script_path);
		}
		if (reloaded_script.is_valid()) {
			if (!reloaded_script->get_language()->get_editor_language()->validate(reloaded_script->get_source_code(), in_script_path, nullptr, nullptr, nullptr, nullptr)) {
				// Script has errors, don't live reload.
				return;
			}
		}

		script_paths_to_reload.append(in_script_path);
	}
	if (!pending_auto_reload && auto_reload_running_scripts) {
		member_callable(this, &DocumentEditorContainer::_live_auto_reload_running_scripts).call_deferred();
		pending_auto_reload = true;
	}
}

void DocumentEditorContainer::_live_auto_reload_running_scripts() {
	pending_auto_reload = false;
	EditorDebuggerNode::get_singleton()->reload_scripts(script_paths_to_reload);
	script_paths_to_reload.clear();
}

bool DocumentEditorContainer::_test_script_times_on_disk(Ref<Resource> in_for_script) {
	disk_changed_list->clear();
	TreeItem *r = disk_changed_list->create_item();

	bool need_ask = false;
	bool need_reload = false;
	bool use_autoreload = GET_EDITOR_SETTING("text_editor/behavior/files/auto_reload_scripts_on_external_change");

	for (int i = 0; i < tab_container->get_tab_count(); i++) {
		ScriptEditorBase *seb = Object::cast_to<ScriptEditorBase>(tab_container->get_tab_control(i));
		if (!seb) {
			continue;
		}

		Ref<Resource> edited_res = seb->get_edited_resource();
		if (in_for_script.is_valid() && edited_res.is_valid() && in_for_script != edited_res) {
			continue;
		}

		if (edited_res->is_built_in()) {
			continue; // Internal script, who cares.
		}

		uint64_t last_date = seb->edited_file_data.last_modified_time;
		uint64_t date = FileAccess::get_modified_time(seb->edited_file_data.path);

		if (last_date != date) {
			TreeItem *ti = disk_changed_list->create_item(r);
			ti->set_text(0, seb->edited_file_data.path.get_file());

			if (!use_autoreload || seb->is_unsaved()) {
				need_ask = true;
			}
			need_reload = true;
		}
	}

	if (need_reload) {
		if (!need_ask) {
			reload_scripts();
			need_reload = false;
		} else {
			member_callable((Window *)disk_changed, &Window::popup_centered_ratio).call_deferred(0.3);
		}
	}

	return need_reload;
}

static void _find_changed_scripts_for_external_editor(Entity *in_base, Entity *in_current, HashSet<Ref<Script>> &out_scripts_arg) {
	if (in_current->get_owner() != in_base && in_base != in_current) {
		return;
	}
	Ref<Script> c = in_current->get_script();

	if (c.is_valid()) {
		out_scripts_arg.insert(c);
	}

	for (int i = 0; i < in_current->get_child_count(); i++) {
		_find_changed_scripts_for_external_editor(in_base, in_current->get_child(i), out_scripts_arg);
	}
}

void DocumentEditorContainer::_update_modified_scripts_for_external_editor(Ref<Script> in_for_script) {
	bool use_external_editor = bool(GET_EDITOR_SETTING("text_editor/external/use_external_editor"));

	RETURN_IF_NULL(get_stage());

	HashSet<Ref<Script>> scripts;

	Entity *base = get_stage()->get_edited_scene_root();
	if (base) {
		_find_changed_scripts_for_external_editor(base, base, scripts);
	}

	for (const Ref<Script> &E : scripts) {
		Ref<Script> scr = E;

		if (!use_external_editor && !scr->get_language()->overrides_external_editor()) {
			continue; // We're not using an external editor for this script.
		}

		if (in_for_script.is_valid() && in_for_script != scr) {
			continue;
		}

		if (scr->is_built_in()) {
			continue; //internal script, who cares, though weird
		}

		uint64_t last_date = scr->get_last_modified_time();
		uint64_t date = FileAccess::get_modified_time(scr->get_path());

		if (last_date != date) {
			Ref<Script> rel_scr = ResourceLoader::load(scr->get_path(), scr->get_class(), ResourceFormatLoader::CACHE_MODE_IGNORE);
			CONTINUE_IF(rel_scr.is_null());
			scr->set_source_code(rel_scr->get_source_code());
			scr->set_last_modified_time(rel_scr->get_last_modified_time());
			scr->update_exports();

			trigger_live_script_reload(scr->get_path());
		}
	}
}

void _import_text_editor_theme(const String &in_file) {
	if (in_file.get_extension() != "tet") {
		EditorToaster::get_singleton()->popup_str(TTR("Importing theme failed. File is not a text editor theme file (.tet)."), EditorToaster::SEVERITY_ERROR);
		return;
	}
	const String theme_name = in_file.get_file().get_basename();
	if (EditorSettings::is_default_text_editor_theme(theme_name.to_lower())) {
		EditorToaster::get_singleton()->popup_str(TTR("Importing theme failed. File name cannot be 'Default', 'Custom', or 'Orblit 2'."), EditorToaster::SEVERITY_ERROR);
		return;
	}

	const String theme_dir = EditorPaths::get_singleton()->get_text_editor_themes_dir();
	Ref<DirAccess> d = DirAccess::open(theme_dir);
	Error err = FAILED;
	if (d.is_valid()) {
		err = d->copy(in_file, theme_dir.path_join(in_file.get_file()));
	}

	if (err != OK) {
		EditorToaster::get_singleton()->popup_str(TTR("Importing theme failed. Failed to copy theme file."), EditorToaster::SEVERITY_ERROR);
		return;
	}

	// Reload themes and switch to new theme.
	EditorSettings::get_singleton()->update_text_editor_themes_list();
	EditorSettings::get_singleton()->set_manually("text_editor/theme/color_theme", theme_name, true);
	EditorSettings::get_singleton()->notify_changes();
}

void _save_text_editor_theme_as(const String &in_file) {
	String file = in_file;
	if (in_file.get_extension() != "tet") {
		file += ".tet";
	}

	const String theme_name = file.get_file().get_basename();
	if (EditorSettings::is_default_text_editor_theme(theme_name.to_lower())) {
		EditorToaster::get_singleton()->popup_str(TTR("Saving theme failed. File name cannot be 'Default', 'Custom', or 'Orblit 2'."), EditorToaster::SEVERITY_ERROR);
		return;
	}

	const String theme_section = "color_theme";
	const Ref<ConfigFile> cf = heap_new(ConfigFile);

	// Use the keys from the Orblit 2 theme to know which settings to save.
	HashMap<StringName, Color> text_colors = EditorSettings::get_orblit2_text_editor_theme();
	text_colors.sort();
	for (const KeyValue<StringName, Color> &text_color : text_colors) {
		const Color val = EditorSettings::get_singleton()->get_setting(text_color.key);
		const String &key = text_color.key.string().replace("text_editor/theme/highlighting/", "");
		cf->set_value(theme_section, key, val.to_html());
	}

	const Error err = cf->save(file);
	if (err != OK) {
		EditorToaster::get_singleton()->popup_str(TTR("Saving theme failed."), EditorToaster::SEVERITY_ERROR);
		return;
	}

	// Reload themes and switch to saved theme.
	EditorSettings::get_singleton()->update_text_editor_themes_list();
	if (in_file.get_base_dir() == EditorPaths::get_singleton()->get_text_editor_themes_dir()) {
		// Don't need to emit signal or notify changes as the colors are already set.
		EditorSettings::get_singleton()->set_manually("text_editor/theme/color_theme", theme_name, false);
	}
}

bool DocumentEditorContainer::_script_exists(const String &in_path) const {
	if (in_path.is_empty()) {
		return false;
	} else if (in_path.is_resource_file()) {
		return FileAccess::exists(in_path);
	} else {
		return FileAccess::exists(in_path.get_slice("::", 0));
	}
}

void DocumentEditorContainer::_file_dialog_action(const String &in_file) {
	switch (file_dialog_option) {
		case FILE_MENU_NEW_TEXTFILE: {
			Error err;
			{
				Ref<FileAccess> file = FileAccess::open(in_file, FileAccess::WRITE, &err);
				if (err) {
					EditorNode::get_singleton()->show_warning(TTR("Error writing TextFile:") + "\n" + in_file, TTR("Error!"));
					break;
				}
			}

			_register_text_file(in_file);
			[[fallthrough]];
		}
		case FILE_MENU_OPEN: {
			open_file(in_file);
		} break;
		case FILE_MENU_SAVE_AS: {
			if (ScriptEditorBase *current = _get_current_editor()) {
				Ref<Resource> resource = current->get_edited_resource();
				String path = ProjectSettings::get_singleton()->localize_path(in_file);
				Error err = _save_text_file(resource, path);

				if (err != OK) {
					EditorNode::get_singleton()->show_warning(TTR("Error saving file!"));
					return;
				}

				resource->set_path(path);
				_update_filenames();
			}
		} break;
		case THEME_SAVE_AS: {
			_save_text_editor_theme_as(in_file);
		} break;
		case THEME_IMPORT: {
			_import_text_editor_theme(in_file);
		} break;
	}
	file_dialog_option = -1;
}

Dictionary DocumentEditorContainer::get_context_data(Control *in_tab_control) {
	Ref<Resource> current_resource;
	String res_path;
	ScriptEditorBase *seb = Object::cast_to<ScriptEditorBase>(in_tab_control);
	if (seb) {
		current_resource = seb->get_edited_resource();
		if (current_resource.is_valid()) {
			res_path = current_resource->get_path();
		}
	} else {
		EditorHelp *help = Object::cast_to<EditorHelp>(in_tab_control);
		if (help) {
			res_path = "help:" + help->get_class().unquote();
		}
	}
	EditorContextMenuPlugin::OptionsData context_data;
	context_data["selected_resource"] = current_resource;
	context_data["path"] = res_path;
	return context_data;
}

List<String> DocumentEditorContainer::_get_recognized_extensions() {
	List<String> extensions;
	for (const String &type : handled_resource_types) {
		ResourceLoader::get_recognized_extensions_for_type(type, &extensions);
	}
	return extensions;
}

void DocumentEditorContainer::_menu_option(int in_option) {
	Entity *current_editor = tab_container->get_current_tab_control();
	ScriptEditorBase *seb = Object::cast_to<ScriptEditorBase>(current_editor);
	EditorHelp *eh = Object::cast_to<EditorHelp>(current_editor);
	switch (in_option) {
		case FILE_MENU_NEW: {
			if (mode_selected == MODE_CODE) {
				code_file_dialog->config(FileSystemDock::get_singleton()->get_current_directory());
				code_file_dialog->popup_centered();
			} else {
				_menu_option(FILE_MENU_NEW_SCRIPT);
			}
		} break;
		case FILE_MENU_NEW_SCRIPT: {
			script_create_dialog->config("Entity", "new_script", false, false);
			script_create_dialog->popup_centered();
		} break;
		case FILE_MENU_NEW_TEXTFILE: {
			file_dialog->set_file_mode(EditorFileDialog::FILE_MODE_SAVE_FILE);
			file_dialog->set_access(EditorFileDialog::ACCESS_FILESYSTEM);
			file_dialog_option = FILE_MENU_NEW_TEXTFILE;

			file_dialog->clear_filters();
			for (const String &E : textfile_extensions) {
				file_dialog->add_filter("*." + E, E.to_upper());
			}
			file_dialog->set_title(TTRC("New Text File..."));
			file_dialog->popup_file_dialog();
		} break;
		case FILE_MENU_NEW_SHADER: {
			String base_path = FileSystemDock::get_singleton()->get_current_path().get_base_dir();
			shader_create_dialog->config(base_path.path_join("new_shader"), false, false, "Shader");
			shader_create_dialog->popup_centered();
		} break;
		case FILE_MENU_NEW_INCLUDE: {
			String base_path = FileSystemDock::get_singleton()->get_current_path().get_base_dir();
			shader_create_dialog->config(base_path.path_join("new_shader"), false, false, "ShaderInclude");
			shader_create_dialog->popup_centered();
		} break;
		case FILE_MENU_OPEN: {
			file_dialog->set_file_mode(EditorFileDialog::FILE_MODE_OPEN_FILE);
			file_dialog->set_access(EditorFileDialog::ACCESS_FILESYSTEM);
			file_dialog_option = FILE_MENU_OPEN;

			List<String> extensions;
			ResourceLoader::get_recognized_extensions_for_type("Script", &extensions);
			file_dialog->clear_filters();
			for (const String &extension : extensions) {
				file_dialog->add_filter("*." + extension, extension.to_upper());
			}

			for (const String &E : textfile_extensions) {
				file_dialog->add_filter("*." + E, E.to_upper());
			}

			file_dialog->set_title(TTRC("Open File"));
			file_dialog->popup_file_dialog();
			return;
		} break;
		case FILE_MENU_OPEN_SHADER: {
			InspectorDock::get_singleton()->open_resource("Shader");
		} break;
		case FILE_MENU_OPEN_INCLUDE: {
			InspectorDock::get_singleton()->open_resource("ShaderInclude");
		} break;
		case FILE_MENU_REOPEN_CLOSED: {
			if (previous_scripts.is_empty()) {
				return;
			}

			String path = previous_scripts.back()->get();
			previous_scripts.pop_back();

			bool built_in = !path.is_resource_file();

			if (_get_recognized_extensions().find(path.get_extension()) || built_in) {
				if (built_in) {
					String res_path = path.get_slice("::", 0);
					EditorNode::get_singleton()->load_scene_or_resource(res_path, false, false);
				}

				Ref<Resource> scr = ResourceLoader::load(path);
				if (scr.is_null()) {
					EditorNode::get_singleton()->show_warning(TTR("Could not load file at:") + "\n\n" + path, TTR("Error!"));
					file_dialog_option = -1;
					return;
				}

				edit(scr);
				file_dialog_option = -1;
			} else {
				Error error;
				Ref<TextFile> text_file = _load_text_file(path, &error);
				if (error != OK) {
					EditorNode::get_singleton()->show_warning(TTR("Could not load file at:") + "\n\n" + path, TTR("Error!"));
				}

				if (text_file.is_valid()) {
					edit(text_file);
					file_dialog_option = -1;
				}
			}
		} break;
		case FILE_MENU_SAVE_ALL: {
			if (_test_script_times_on_disk()) {
				return;
			}

			save_all_scripts();
		} break;
		case FILE_MENU_INSPECT: {
			if (seb && seb->get_edited_resource().is_valid()) {
				EditorNode::get_singleton()->push_item(seb->get_edited_resource().ptr());
			}
		} break;
		case FILE_MENU_INSPECT_NATIVE_SHADER_CODE: {
			if (seb) {
				Ref<Shader> shader = seb->get_edited_resource();
				if (shader.is_valid()) {
					shader->inspect_native_shader_code();
				}
			}
		} break;
		case SEARCH_IN_FILES:
		case REPLACE_IN_FILES: {
			FindInFiles::get_singleton()->open_dock("", REPLACE_IN_FILES == in_option);
		}; break;
		case SEARCH_HELP: {
			_help_search();
		} break;
		case SEARCH_WEBSITE: {
			bool native_class_doc = false;
			if (eh) {
				const HashMap<String, DocData::ClassDoc>::ConstIterator E = EditorHelp::get_doc_data()->class_list.find(eh->get_class());
				native_class_doc = E && !E->value.is_script_doc;
			}
			if (native_class_doc) {
				String name = eh->get_class().to_lower();
				String doc_url = vformat(ORBLIT_VERSION_DOCS_URL "/classes/class_%s.html", name);
				OS::get_singleton()->shell_open(doc_url);
			} else if (seb) {
				String doc_url = vformat(ORBLIT_VERSION_DOCS_URL "%s", seb->get_doc_url_path());
				OS::get_singleton()->shell_open(doc_url);
			} else {
				OS::get_singleton()->shell_open(ORBLIT_VERSION_DOCS_URL "/");
			}
		} break;
		case FILE_MENU_HISTORY_NEXT: {
			_history_forward();
		} break;
		case FILE_MENU_HISTORY_PREV: {
			_history_back();
		} break;
		case FILE_MENU_SORT: {
			sort_document_editors();
		} break;
		case FILE_MENU_CLOSE: {
			if (seb && seb->is_unsaved()) {
				_ask_close_current_unsaved_tab(seb);
			} else {
				_close_current_tab(false);
			}
		} break;
		case FILE_MENU_CLOSE_DOCS: {
			_close_docs_tab();
		} break;
		case FILE_MENU_CLOSE_OTHER_TABS: {
			_close_other_tabs();
		} break;
		case FILE_MENU_CLOSE_TABS_BELOW: {
			_close_tabs_below();
		} break;
		case FILE_MENU_CLOSE_ALL: {
			_close_all_tabs();
		} break;
		case FILE_MENU_MOVE_UP: {
			if (tab_container->get_current_tab() > 0) {
				tab_container->move_child(current_editor, tab_container->get_current_tab() - 1);
				document_list->update_list();
			}
		} break;
		case FILE_MENU_MOVE_DOWN: {
			if (tab_container->get_current_tab() < tab_container->get_tab_count() - 1) {
				tab_container->move_child(current_editor, tab_container->get_current_tab() + 1);
				document_list->update_list();
			}
		} break;
	}

	if (in_option >= EditorContextMenuPlugin::BASE_ID) {
		EditorContextMenuPluginManager::get_singleton()->activate_custom_option(EditorContextMenuPlugin::CONTEXT_SLOT_SCRIPT_EDITOR, in_option);
		return;
	}

	if (seb) {
		switch (in_option) {
			case FILE_MENU_SAVE: {
				save_current_script();
			} break;
			case FILE_MENU_SAVE_AS: {
				_auto_format_text(seb);

				Ref<Resource> resource = seb->get_edited_resource();
				Ref<TextFile> text_file = resource;
				Ref<Script> scr = resource;

				if (text_file.is_valid()) {
					file_dialog->set_file_mode(EditorFileDialog::FILE_MODE_SAVE_FILE);
					file_dialog->set_access(EditorFileDialog::ACCESS_FILESYSTEM);
					file_dialog_option = FILE_MENU_SAVE_AS;

					List<String> extensions;
					ResourceLoader::get_recognized_extensions_for_type("Script", &extensions);
					file_dialog->clear_filters();
					file_dialog->set_current_dir(text_file->get_path().get_base_dir());
					file_dialog->set_current_file(text_file->get_path().get_file());
					file_dialog->set_title(TTRC("Save File As..."));
					file_dialog->popup_file_dialog();
					break;
				}

				if (scr.is_valid()) {
					clear_docs_from_script(scr);
				}

				EditorNode::get_singleton()->push_item(resource.ptr());
				EditorNode::get_singleton()->save_resource_as(resource);

				if (scr.is_valid()) {
					update_docs_from_script(scr);
				}
			} break;

			case FILE_MENU_SOFT_RELOAD_TOOL: {
				Ref<Script> scr = seb->get_edited_resource();
				if (scr.is_null()) {
					EditorNode::get_singleton()->show_warning(TTR("Can't obtain the script for reloading."));
					break;
				}
				if (!scr->is_tool()) {
					EditorNode::get_singleton()->show_warning(TTR("Reload only takes effect on tool scripts."));
					return;
				}
				scr->reload(true);

			} break;

			case FILE_MENU_RUN: {
				Ref<Script> scr = seb->get_edited_resource();
				if (scr.is_null()) {
					EditorToaster::get_singleton()->popup_str(TTR("Cannot run the edited file because it's not a script."), EditorToaster::SEVERITY_WARNING);
					break;
				}

				seb->apply_code();

				EditorNode::get_singleton()->run_editor_script(scr);
			} break;
			case FILE_MENU_COPY_PATH: {
				_copy_script_path();
			} break;
			case FILE_MENU_COPY_UID: {
				_copy_script_uid();
			} break;
			case FILE_MENU_SHOW_IN_FILE_SYSTEM: {
				const Ref<Resource> res = seb->get_edited_resource();
				String path = res->get_path();
				if (!path.is_empty()) {
					if (res->is_built_in()) {
						path = path.get_slice("::", 0); // Show the scene instead.
					}

					FileSystemDock::get_singleton()->navigate_to_path(path);
				}
			} break;
		}
	} else if (eh) {
		switch (in_option) {
			case HELP_SEARCH_FIND: {
				eh->popup_search();
			} break;
			case HELP_SEARCH_FIND_NEXT: {
				eh->search_again();
			} break;
			case HELP_SEARCH_FIND_PREVIOUS: {
				eh->search_again(true);
			} break;
		}
	}
}

void DocumentEditorContainer::_theme_option(int in_option) {
	switch (in_option) {
		case THEME_IMPORT: {
			file_dialog->set_file_mode(EditorFileDialog::FILE_MODE_OPEN_FILE);
			file_dialog->set_access(EditorFileDialog::ACCESS_FILESYSTEM);
			file_dialog_option = THEME_IMPORT;
			file_dialog->clear_filters();
			file_dialog->add_filter("*.tet");
			file_dialog->set_title(TTRC("Import Theme"));
			file_dialog->popup_file_dialog();
		} break;
		case THEME_RELOAD: {
			EditorSettings::get_singleton()->mark_setting_changed("text_editor/theme/color_theme");
			EditorSettings::get_singleton()->notify_changes();
		} break;
		case THEME_SAVE_AS: {
			DocumentEditorContainer::_show_save_theme_as_dialog();
		} break;
	}
}

void DocumentEditorContainer::_show_save_theme_as_dialog() {
	file_dialog->set_file_mode(EditorFileDialog::FILE_MODE_SAVE_FILE);
	file_dialog->set_access(EditorFileDialog::ACCESS_FILESYSTEM);
	file_dialog_option = THEME_SAVE_AS;
	file_dialog->clear_filters();
	file_dialog->add_filter("*.tet");
	file_dialog->set_current_path(EditorPaths::get_singleton()->get_text_editor_themes_dir().path_join(GET_EDITOR_SETTING("text_editor/theme/color_theme")) + " New");
	file_dialog->set_title(TTRC("Save Theme As..."));
	file_dialog->popup_file_dialog();
}

bool DocumentEditorContainer::_has_docs_tab() const {
	const int child_count = tab_container->get_tab_count();
	for (int i = 0; i < child_count; i++) {
		if (Object::cast_to<EditorHelp>(tab_container->get_tab_control(i))) {
			return true;
		}
	}
	return false;
}

bool DocumentEditorContainer::_has_script_tab() const {
	const int child_count = tab_container->get_tab_count();
	for (int i = 0; i < child_count; i++) {
		if (Object::cast_to<ScriptEditorBase>(tab_container->get_tab_control(i))) {
			return true;
		}
	}
	return false;
}

void DocumentEditorContainer::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_ENTER_STAGE: {
			_apply_editor_settings();
			[[fallthrough]];
		}

		case NOTIFICATION_TRANSLATION_CHANGED: {
			_update_filenames();
			_update_online_doc();
			[[fallthrough]];
		}
		case NOTIFICATION_LAYOUT_DIRECTION_CHANGED:
		case NOTIFICATION_THEME_CHANGED: {
			tab_container->add_theme_style_override(SCENE_NAME(panel), get_theme_stylebox(CACHED_NAME("ScriptEditor"), EditorStringName(EditorStyles)));

			_calculate_script_name_button_size();

			if (is_main_editor) {
				help_search->set_button_icon(get_editor_theme_icon(CACHED_NAME("HelpSearch")));
			}
			site_search->set_button_icon(get_editor_theme_icon(CACHED_NAME("ExternalLink")));

			if (is_layout_rtl()) {
				script_forward->set_button_icon(get_editor_theme_icon(CACHED_NAME("Back")));
				script_back->set_button_icon(get_editor_theme_icon(CACHED_NAME("Forward")));
			} else {
				script_forward->set_button_icon(get_editor_theme_icon(CACHED_NAME("Forward")));
				script_back->set_button_icon(get_editor_theme_icon(CACHED_NAME("Back")));
			}

			recent_scripts->reset_size();

			toggle_files_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("SidebarLeft")));
			// There is no shrink icon, so the button also says it in words.
			whole_window_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("Close")));
		} break;

		case EditorSettings::NOTIFICATION_EDITOR_SETTINGS_CHANGED: {
			if (EditorThemeManager::is_generated_theme_outdated() ||
					EditorSettings::get_singleton()->check_changed_settings_in_group("interface/editor/fonts") ||
					EditorSettings::get_singleton()->check_changed_settings_in_group("text_editor") ||
					EditorSettings::get_singleton()->check_changed_settings_in_group("docks/filesystem")) {
				_apply_editor_settings();
			}
		} break;

		case NOTIFICATION_START: {
			if (is_main_editor) {
				InspectorDock::get_singleton()->connect("request_help", member_callable(this, &DocumentEditorContainer::_help_class_open));
				EditorNode::get_singleton()->connect("request_help_search", member_callable(this, &DocumentEditorContainer::_help_search));
				EditorNode::get_singleton()->connect("script_add_function_request", member_callable(this, &DocumentEditorContainer::_add_callback));
				EditorNode::get_singleton()->connect("distraction_free_mode_changed", member_callable(this, &DocumentEditorContainer::_on_distraction_free_changed));
			}
			EditorNode::get_singleton()->connect("scene_closed", member_callable(this, &DocumentEditorContainer::_close_builtin_scripts_from_scene));
			EditorNode::get_singleton()->connect("resource_saved", member_callable(this, &DocumentEditorContainer::_res_saved_callback));
			EditorNode::get_singleton()->connect("scene_saved", member_callable(this, &DocumentEditorContainer::_scene_saved_callback));
			// Connect to scene_root child entered instead of scene_changed for new scenes.
			EditorNode::get_singleton()->get_scene_root()->connect("child_entered_stage", member_callable(this, &DocumentEditorContainer::_connect_to_scene).unbind(1));
			FileSystemDock::get_singleton()->connect("files_moved", member_callable(this, &DocumentEditorContainer::_files_moved));
			FileSystemDock::get_singleton()->connect("file_removed", member_callable(this, &DocumentEditorContainer::_file_removed));

			script_split->connect("dragged", member_callable(this, &DocumentEditorContainer::_split_dragged));
			list_split->connect("dragged", member_callable(this, &DocumentEditorContainer::_split_dragged));

			EditorFileSystem::get_singleton()->connect("filesystem_changed", member_callable(this, &DocumentEditorContainer::_update_filenames));
#ifdef ANDROID_ENABLED
			set_frame_enabled(true);
#endif
		} break;

		case NOTIFICATION_VISIBILITY_CHANGED: {
			_update_whole_window();
#ifdef ANDROID_ENABLED
			set_frame_enabled(is_visible_in_stage());
#endif
		} break;

#ifdef ANDROID_ENABLED
		case NOTIFICATION_FRAME: {
			if (!is_visible()) {
				break;
			}

			const int kb_height = DisplaySystem::get_singleton()->virtual_keyboard_get_height();
			if (kb_height == last_kb_height) {
				break;
			}

			last_kb_height = kb_height;
			float spacer_height = 0.0f;

			if (EditorNode::get_singleton()->is_portrait()) {
				// Reset virtual_keyboard_spacer and let EditorNode handle resizing in portrait mode.
				virtual_keyboard_spacer->set_custom_minimum_size(Size2());
			} else {
				const float status_bar_height = 28 * EDSCALE;
				const float control_bottom = get_global_position().y + get_size().y;
				const float extra_bottom = get_viewport_rect().size.y - control_bottom;
				spacer_height = float(kb_height) - extra_bottom - status_bar_height;
				spacer_height = fmax(0, spacer_height);
				virtual_keyboard_spacer->set_custom_minimum_size(Size2(0, spacer_height));
				EditorSceneTabs::get_singleton()->set_visible(kb_height == 0);
			}

			// Make sure caret is visible after resize.
			if (TextEditorBase *editor = Object::cast_to<TextEditorBase>(_get_current_editor())) {
				if (CodeTextEditor *code_editor = editor->get_code_editor()) {
					if (CodeEdit *text_editor = code_editor->get_text_editor()) {
						if (text_editor->has_focus()) {
							text_editor->adjust_viewport_to_caret();
						}
					}
				}
			}
		} break;
#endif
		case NOTIFICATION_APPLICATION_FOCUS_IN: {
			if (is_inside_stage()) {
				_test_script_times_on_disk();
				_update_modified_scripts_for_external_editor();
			}
		} break;
	}
}

void DocumentEditorContainer::_close_builtin_scripts_from_scene(const String &in_scene_arg) {
	for (int i = 0; i < tab_container->get_tab_count(); i++) {
		if (ScriptEditorBase *seb = Object::cast_to<ScriptEditorBase>(tab_container->get_tab_control(i))) {
			Ref<Resource> res = seb->get_edited_resource();
			if (res.is_valid() && res->is_built_in() && res->get_path().begins_with(in_scene_arg)) { // Is an internal script and belongs to scene being closed.
				_close_tab(i, false);
				i--;
			}
		}
	}
}

void DocumentEditorContainer::_toggle_files_pressed(bool in_pressed) {
	RETURN_IF_NULL(list_split);
	EditorSettings::get_singleton()->set_project_metadata("show_files_panel", config_section, in_pressed);
	_update_list_split();
}

GraphScriptEditor *DocumentEditorContainer::_get_current_graph() const {
	return Object::cast_to<GraphScriptEditor>(tab_container->get_current_tab_control());
}

// A graph lists the open scripts on its own rail, so the shared list makes way for it.
void DocumentEditorContainer::_update_list_split() {
	list_split->set_visible(!zen_mode && _get_current_graph() == nullptr && toggle_files_button->is_pressed());
}

// Zen hides the header and the files panel on top of the editor's own distraction-free mode.
// It is never saved, so the next launch opens with the panels back.
void DocumentEditorContainer::_toggle_zen_mode() {
	zen_mode = !zen_mode;
	EditorNode *editor_node = EditorNode::get_singleton();
	if (zen_mode) {
		zen_was_distraction_free = editor_node->is_distraction_free_mode_enabled();
		editor_node->set_distraction_free_mode(true);
	} else {
		editor_node->set_distraction_free_mode(zen_was_distraction_free);
	}
	menu_hb->set_visible(!zen_mode);
	_update_list_split();
}

// A graph opens over the whole window, as a blueprint does in other engines. Exit full screen docks it
// among the panels. Leaving it for another tab or screen, or closing it, puts the docks back as they were.
void DocumentEditorContainer::_update_whole_window() {
	const GraphScriptEditor *graph = _get_current_graph();
	toggle_files_button->set_visible(graph == nullptr);
	_update_list_split();
	const bool wanted = is_main_editor && is_visible_in_stage() && graph != nullptr && graph->takes_whole_window();
	if (wanted != whole_window) {
		whole_window = wanted;
		EditorNode *editor_node = EditorNode::get_singleton();
		if (whole_window) {
			whole_window_was_distraction_free = editor_node->is_distraction_free_mode_enabled();
			editor_node->set_distraction_free_mode(true);
		} else {
			editor_node->set_distraction_free_mode(whole_window_was_distraction_free);
		}
	}
	whole_window_button->set_visible(whole_window);
}

void DocumentEditorContainer::_toggle_whole_window() {
	GraphScriptEditor *graph = _get_current_graph();
	RETURN_IF_NULL(graph);
	graph->set_whole_window(!graph->takes_whole_window());
	// Asking to leave full screen means docked, even if the panels were hidden before the graph opened.
	whole_window_was_distraction_free = false;
	_update_whole_window();
}

// The editor's own full screen button moves the graph too, so the Exit button and Esc never go stale.
// Calls from _update_whole_window set whole_window first, so they stop at the first check.
void DocumentEditorContainer::_on_distraction_free_changed(bool in_enabled) {
	GraphScriptEditor *graph = _get_current_graph();
	if (in_enabled == whole_window || graph == nullptr || !is_visible_in_stage()) {
		return;
	}
	graph->set_whole_window(in_enabled);
	whole_window = in_enabled;
	whole_window_was_distraction_free = false;
	whole_window_button->set_visible(whole_window);
}

// A graph hides the shared list, so its name opens the list on the graph's own rail.
void DocumentEditorContainer::_on_script_name_pressed() {
	GraphScriptEditor *graph = _get_current_graph();
	if (graph != nullptr) {
		graph->show_open_scripts();
	} else {
		document_list->ensure_current_is_visible();
	}
}

void DocumentEditorContainer::edited_scene_changed() {
	_update_modified_scripts_for_external_editor();
}

Vector<String> DocumentEditorContainer::_get_breakpoints() {
	List<String> bpoints_list;
	get_breakpoints(&bpoints_list);

	Vector<String> ret;
	for (const String &E : bpoints_list) {
		ret.push_back(E);
	}

	return ret;
}

void DocumentEditorContainer::get_breakpoints(List<String> *in_breakpoints) {
	HashSet<String> loaded_scripts;
	for (int i = 0; i < tab_container->get_tab_count(); i++) {
		CodeEditorBase *ceb = Object::cast_to<CodeEditorBase>(tab_container->get_tab_control(i));
		if (!ceb) {
			continue;
		}

		Ref<Script> scr = ceb->get_edited_resource();
		if (scr.is_null()) {
			continue;
		}

		String base = scr->get_path();
		loaded_scripts.insert(base);
		if (base.is_empty() || base.begins_with("local://")) {
			continue;
		}

		PackedInt32Array bpoints = ceb->get_breakpoints();
		for (int32_t bpoint : bpoints) {
			in_breakpoints->push_back(base + ":" + itos((int)bpoint + 1));
		}
	}

	// Load breakpoints that are in closed scripts.
	Vector<String> cached_editors = script_editor_cache->get_sections();
	for (const String &E : cached_editors) {
		if (loaded_scripts.has(E)) {
			continue;
		}

		Array breakpoints = _get_cached_breakpoints_for_script(E);
		for (int breakpoint : breakpoints) {
			in_breakpoints->push_back(E + ":" + itos((int)breakpoint + 1));
		}
	}
}

void DocumentEditorContainer::ensure_select_current() {
	if (restoring_layout) {
		return;
	}
	if (tab_container->get_current_tab() >= 0) {
		const Mode mode = _get_tab_mode(tab_container->get_current_tab_control());
		if (mode != MODE_NONE) {
			last_mode_tab[mode] = tab_container->get_current_tab_control()->get_instance_id();
		}
		TextEditorBase *teb = Object::cast_to<TextEditorBase>(_get_current_editor());
		if (teb) {
			teb->enable_editor();
		}
		if (_get_current_editor() && !grab_focus_block && is_visible_in_stage()) {
			_get_current_editor()->ensure_focus();
		}
	}
	_update_find_replace_bar();

	_update_selected_editor_menu();
	_update_online_doc();

	document_list->update_list();

	document_outline->update_outline();
	document_outline->update_visibility();

	_update_document_name_button();
}

void DocumentEditorContainer::_connect_to_scene() {
	if (!highlight_scene_scripts) {
		return;
	}
	Entity *edited_scene = EditorNode::get_singleton()->get_edited_scene();
	if (!edited_scene) {
		return;
	}
	_connect_to_scene_recursive(edited_scene);
}

void DocumentEditorContainer::_connect_to_scene_recursive(Entity *in_current) {
	_queue_update_list();
	const Callable update_callable = member_callable(this, &DocumentEditorContainer::_queue_update_list);
	if (in_current->is_connected(CoreStringName(script_changed), update_callable)) {
		return;
	}
	in_current->connect(CoreStringName(script_changed), update_callable);
	in_current->connect(SCENE_NAME(stage_exited), update_callable);
	// Use `child_entered_stage` to recursively connect to children.
	in_current->connect(CACHED_NAME("child_entered_stage"), member_callable(this, &DocumentEditorContainer::_connect_to_scene_recursive));
}

void DocumentEditorContainer::_update_document_list() {
	document_list->update_list();
	list_update_queued = false;
}

void DocumentEditorContainer::_queue_update_list() {
	if (list_update_queued || !highlight_scene_scripts) {
		return;
	}
	list_update_queued = true;
	member_callable(this, &DocumentEditorContainer::_update_document_list).call_deferred();
}

void DocumentEditorContainer::_update_online_doc() {
	Entity *current = tab_container->get_current_tab_control();

	EditorHelp *eh = Object::cast_to<EditorHelp>(current);
	bool native_class_doc = false;
	if (eh) {
		const HashMap<String, DocData::ClassDoc>::ConstIterator E = EditorHelp::get_doc_data()->class_list.find(eh->get_class());
		native_class_doc = E && !E->value.is_script_doc;
	}
	if (native_class_doc) {
		String name = eh->get_class();
		String tooltip = vformat(TTR("Open '%s' in Orblit online documentation."), name);
		site_search->set_tooltip_text(tooltip);
	} else {
		site_search->set_tooltip_text(TTRC("Open Orblit online documentation."));
	}
}

Ref<TextFile> DocumentEditorContainer::_load_text_file(const String &in_path, Error *out_error_arg) const {
	if (out_error_arg) {
		*out_error_arg = ERR_FILE_CANT_OPEN;
	}

	String local_path = ProjectSettings::get_singleton()->localize_path(in_path);
	String path = ResourceLoader::path_remap(local_path);

	// Reuse an already-open TextFile resource to avoid creating duplicates.
	// This prevents opening the same file multiple times as "unsaved" tabs.
	for (int i = 0; i < tab_container->get_tab_count(); i++) {
		ScriptEditorBase *seb = Object::cast_to<ScriptEditorBase>(tab_container->get_tab_control(i));
		if (!seb) {
			continue;
		}

		if (seb->edited_file_data.path == local_path) {
			Ref<TextFile> existing_text_file = seb->get_edited_resource();
			if (existing_text_file.is_valid()) {
				if (out_error_arg) {
					*out_error_arg = OK;
				}
				return existing_text_file;
			}
		}
	}

	Ref<TextFile> text_file;
	text_file.instantiate();
	Error err = text_file->load_text(path);

	RETURN_VALUE_IF_MSG(err != OK, Ref<Resource>(), "Cannot load text file '" + path + "'.");

	text_file->set_file_path(local_path);
	text_file->set_path(local_path, true);

	if (ResourceLoader::get_timestamp_on_load()) {
		text_file->set_last_modified_time(FileAccess::get_modified_time(path));
	}

	if (out_error_arg) {
		*out_error_arg = OK;
	}

	return text_file;
}

Error DocumentEditorContainer::_save_text_file(Ref<TextFile> in_text_file, const String &in_path) {
	Ref<TextFile> sqscr = in_text_file;
	RETURN_VALUE_IF(sqscr.is_null(), ERR_INVALID_PARAMETER);

	String source = sqscr->get_text();

	Error err;
	{
		Ref<FileAccess> file = FileAccess::open(in_path, FileAccess::WRITE, &err);

		RETURN_VALUE_IF_MSG(err, err, "Cannot save text file '" + in_path + "'.");

		file->store_string(source);
		if (file->get_error() != OK && file->get_error() != ERR_FILE_EOF) {
			return ERR_CANT_CREATE;
		}
	}

	if (ResourceSaver::get_timestamp_on_save()) {
		in_text_file->set_last_modified_time(FileAccess::get_modified_time(in_path));
	}

	EditorFileSystem::get_singleton()->update_file(in_path);

	_res_saved_callback(sqscr);
	return OK;
}

bool DocumentEditorContainer::edit(const Ref<Resource> &in_resource, int in_line, int in_col, bool in_grab_focus) {
	if (in_resource.is_null()) {
		return false;
	}

	Ref<Script> scr = in_resource;

	// Don't open dominant script if using an external editor.
	bool use_external_editor = ScriptEditor::get_singleton()->should_use_external_editor(in_resource);
	const bool open_dominant = GET_EDITOR_SETTING("text_editor/behavior/files/open_dominant_script_on_scene_change");

	const bool should_open = (open_dominant && !use_external_editor) || !EditorNode::get_singleton()->is_changing_scene();

	if (scr.is_valid() && scr->get_language()->overrides_external_editor()) {
		if (should_open) {
			Error err = scr->get_language()->open_in_external_editor(scr, in_line >= 0 ? in_line : 0, in_col);
			if (err != OK) {
				PRINT_ERROR("Couldn't open script in the overridden external text editor");
			}
		}
		return false;
	}

	if (use_external_editor &&
			(EditorDebuggerNode::get_singleton()->get_dump_stack_script() != in_resource || (EditorDebuggerNode::get_singleton()->get_debug_with_external_editor() && scr.is_valid())) &&
			in_resource->get_path().is_resource_file()) {
		if (ScriptEditorPlugin::open_in_external_editor(ProjectSettings::get_singleton()->globalize_path(in_resource->get_path()), in_line, in_col)) {
			return false;
		} else {
			PRINT_ERROR("Couldn't open external text editor, falling back to the internal editor. Review your `text_editor/external/` editor settings.");
		}
	}

	for (int i = 0; i < tab_container->get_tab_count(); i++) {
		ScriptEditorBase *seb = Object::cast_to<ScriptEditorBase>(tab_container->get_tab_control(i));
		if (!seb) {
			continue;
		}

		if ((scr.is_valid() && seb->get_edited_resource() == in_resource) || seb->get_edited_resource()->get_path() == in_resource->get_path()) {
			if (should_open) {
				TextEditorBase *teb = Object::cast_to<TextEditorBase>(seb);
				if (teb) {
					teb->enable_editor();
				}

				if (tab_container->get_current_tab() != i) {
					grab_focus_block = !in_grab_focus;
					_go_to_tab(i, !teb);
					grab_focus_block = false;
				} else if (is_visible_in_stage() && in_grab_focus) {
					seb->ensure_focus();
				}

				if (teb) {
					ScriptEditorNavigationMarker::get_singleton()->locate_begin();
					if (in_line >= 0) {
						teb->goto_line_and_center_if_necessary(in_line, in_col);
					} else {
						teb->trigger_history_save_on_navigate();
					}
					ScriptEditorNavigationMarker::get_singleton()->locate_end();
				}
				document_list->ensure_current_is_visible();
			}
			return true;
		}
	}

	// doesn't have it, make a new one
	ScriptEditorBase *seb = nullptr;

	for (int i = script_editor_func_count - 1; i >= 0; i--) {
		seb = script_editor_funcs[i](in_resource);
		if (seb) {
			break;
		}
	}
	RETURN_VALUE_IF_NULL(seb, false);

	seb->set_edited_resource(in_resource);

	grab_focus_block = !in_grab_focus;
	tab_container->add_child(seb);
	grab_focus_block = false;

	if (TextEditorBase *teb = Object::cast_to<TextEditorBase>(seb)) {
		if (in_grab_focus) {
			teb->enable_editor();
		}

		ScriptEditorBase::EditMenusBase *editor_edit_menu = nullptr;
		for (ScriptEditorBase::EditMenusBase *editor_menu : editor_menus) {
			if (editor_menu->handles(teb)) {
				editor_edit_menu = editor_menu;
				break;
			}
		}
		if (!editor_edit_menu) {
			editor_edit_menu = teb->create_edit_menu(this);
		}
		if (!editor_edit_menu->get_parent()) {
			editor_edit_menu->hide();
			editor_menus.push_back(editor_edit_menu);
			menu_hb->add_child(editor_edit_menu);
			menu_hb->move_child(editor_edit_menu, 3);
			for (int i = 0; i < editor_edit_menu->get_child_count(); ++i) {
				Control *c = Object::cast_to<Control>(editor_edit_menu->get_child(i));
				if (c) {
					c->set_shortcut_context(this);
				}
			}
		}
	}

	_update_filenames();
	grab_focus_block = !in_grab_focus;
	_go_to_tab(tab_container->get_tab_count() - 1);
	ensure_select_current();
	grab_focus_block = false;
	_add_recent_script(in_resource->get_path());

	// If we delete a script within the filesystem, the original resource path
	// is lost, so keep it as `edited_file_data` to figure out the exact tab to delete.
	seb->edited_file_data.path = in_resource->get_path();
	seb->edited_file_data.last_modified_time = FileAccess::get_modified_time(in_resource->get_path());

	seb->connect("name_changed", member_callable(this, &DocumentEditorContainer::_update_filenames));
	seb->connect("_validation_updated", member_callable(this, &DocumentEditorContainer::_validation_updated));

	if (TextEditorBase *teb = Object::cast_to<TextEditorBase>(seb)) {
		// Syntax highlighting.
		bool highlighter_set = false;
		for (int i = 0; i < syntax_highlighters.size(); i++) {
			Ref<EditorSyntaxHighlighter> highlighter = syntax_highlighters[i]->_create();
			if (highlighter.is_null()) {
				continue;
			}
			teb->add_syntax_highlighter(highlighter);

			if (highlighter_set) {
				continue;
			}

			PackedStringArray languages = highlighter->_get_supported_languages();
			// If script try language, else use extension.
			if (scr.is_valid()) {
				if (languages.has(scr->get_language()->get_name())) {
					teb->set_syntax_highlighter(highlighter);
					highlighter_set = true;
				}
				continue;
			}

			if (languages.has(in_resource->get_path().get_extension())) {
				teb->set_syntax_highlighter(highlighter);
				highlighter_set = true;
				continue;
			}

			// For built-in shaders, which do not use file extensions in their path.
			ShaderTextEditor *ste = Object::cast_to<ShaderTextEditor>(teb);
			if (ste && languages.has("oshader")) {
				teb->set_syntax_highlighter(highlighter);
				highlighter_set = true;
			}
		}

		teb->set_tooltip_request_func(member_callable(this, &DocumentEditorContainer::_get_debug_tooltip));

		teb->connect("request_help", member_callable(this, &DocumentEditorContainer::_help_search));
		teb->connect("request_open_script_at_line", member_callable(this, &DocumentEditorContainer::_goto_script_line));
		teb->connect("go_to_help", member_callable(this, &DocumentEditorContainer::_help_class_goto));
		teb->connect("_request_save_new_history", member_callable(this, &DocumentEditorContainer::_save_new_history).bind(teb));
		teb->connect("_request_save_previous_state", member_callable(this, &DocumentEditorContainer::_save_previous_state).bind(teb));
		teb->connect("go_to_method", member_callable(this, &DocumentEditorContainer::script_goto_method));

		if (script_editor_cache->has_section(in_resource->get_path())) {
			teb->set_edit_state(script_editor_cache->get_value(in_resource->get_path(), "state"), in_grab_focus);
			if (ScriptTextEditor *ste = Object::cast_to<ScriptTextEditor>(teb)) {
				ste->store_previous_state();
			}
		}

		if (CodeTextEditor *cte = teb->get_code_editor()) {
			cte->set_zoom_factor(zoom_factor);
			cte->connect("zoomed", member_callable(this, &DocumentEditorContainer::_set_script_zoom_factor));
			cte->connect(SCENE_NAME(visibility_changed), member_callable(this, &DocumentEditorContainer::_update_code_editor_zoom_factor).bind(cte));
		}
	}

	sort_document_editors();
	_save_layout();

	//test for modification, maybe the script was not edited but was loaded

	_test_script_times_on_disk(in_resource);
	_update_modified_scripts_for_external_editor(in_resource);

	if (TextEditorBase *teb = Object::cast_to<TextEditorBase>(seb)) {
		ScriptEditorNavigationMarker::get_singleton()->locate_begin();
		if (in_line >= 0) {
			teb->goto_line_and_center_if_necessary(in_line, in_col);
		} else {
			teb->trigger_history_save_on_navigate();
		}
		ScriptEditorNavigationMarker::get_singleton()->locate_end();
	}

	ScriptEditor::get_singleton()->notify_script_changed(in_resource);
	return true;
}

void DocumentEditorContainer::reload_open_files() {
	_test_script_times_on_disk();
	_update_modified_scripts_for_external_editor();
}

Control *DocumentEditorContainer::get_active_editor() const {
	return tab_container->get_current_tab_control();
}

Vector<Control *> DocumentEditorContainer::get_all_editors() const {
	Vector<Control *> editors;
	editors.reserve(tab_container->get_tab_count());
	for (int i = 0; i < tab_container->get_tab_count(); i++) {
		editors.push_back(tab_container->get_tab_control(i));
	}
	return editors;
}

void DocumentEditorContainer::focus_active_editor() {
	ScriptEditorBase *seb = Object::cast_to<ScriptEditorBase>(get_active_editor());
	EditorHelp *eh = Object::cast_to<EditorHelp>(get_active_editor());
	if (seb && seb->get_base_editor()) {
		seb->get_base_editor()->grab_focus();
	} else if (eh) {
		eh->set_focused();
	}
}

PackedStringArray DocumentEditorContainer::get_unsaved_scripts() const {
	PackedStringArray unsaved_list;

	for (int i = 0; i < tab_container->get_tab_count(); i++) {
		ScriptEditorBase *seb = Object::cast_to<ScriptEditorBase>(tab_container->get_tab_control(i));
		if (seb && seb->is_unsaved()) {
			unsaved_list.append(seb->get_document_name());
		}
	}
	return unsaved_list;
}

PackedStringArray DocumentEditorContainer::get_unsaved_files() const {
	PackedStringArray unsaved_list;

	for (int i = 0; i < tab_container->get_tab_count(); i++) {
		ScriptEditorBase *seb = Object::cast_to<ScriptEditorBase>(tab_container->get_tab_control(i));
		if (seb && seb->is_unsaved()) {
			unsaved_list.append(seb->get_edited_resource()->get_path());
		}
	}
	return unsaved_list;
}

void DocumentEditorContainer::save_current_script() {
	ScriptEditorBase *current = _get_current_editor();
	if (!current || !current->is_unsaved() || _test_script_times_on_disk()) {
		return;
	}

	_auto_format_text(current);

	Ref<Resource> resource = current->get_edited_resource();
	Ref<TextFile> text_file = resource;
	Ref<Script> scr = resource;

	if (text_file.is_valid()) {
		current->apply_code();
		_save_text_file(text_file, text_file->get_path());
		return;
	}

	if (scr.is_valid()) {
		clear_docs_from_script(scr);
	}

	EditorNode::get_singleton()->save_resource(resource);

	if (scr.is_valid()) {
		update_docs_from_script(scr);
	}
}

void DocumentEditorContainer::save_current_script_as() {
	_menu_option(FILE_MENU_SAVE_AS);
}

void DocumentEditorContainer::save_all_scripts() {
	HashSet<String> scenes_to_save;

	for (int i = 0; i < tab_container->get_tab_count(); i++) {
		ScriptEditorBase *seb = Object::cast_to<ScriptEditorBase>(tab_container->get_tab_control(i));
		if (!seb) {
			continue;
		}

		_auto_format_text(seb);

		if (!seb->is_unsaved()) {
			continue;
		}

		Ref<Resource> edited_res = seb->get_edited_resource();
		if (edited_res.is_valid()) {
			seb->apply_code();
		}

		Ref<Script> scr = edited_res;

		if (scr.is_valid()) {
			clear_docs_from_script(scr);
		}

		if (!edited_res->is_built_in()) {
			Ref<TextFile> text_file = edited_res;
			if (text_file.is_valid()) {
				_save_text_file(text_file, text_file->get_path());
				continue;
			}

			// External script, save it.
			EditorNode::get_singleton()->save_resource(edited_res);
		} else {
			// For built-in scripts, save their scenes instead.
			const String scene_path = edited_res->get_path().get_slice("::", 0);
			if (!scene_path.is_empty() && !scenes_to_save.has(scene_path)) {
				scenes_to_save.insert(scene_path);
			}
		}

		if (scr.is_valid()) {
			update_docs_from_script(scr);
		}
	}

	if (!scenes_to_save.is_empty()) {
		EditorNode::get_singleton()->save_scene_list(scenes_to_save);
	}

	_update_filenames();
}

void DocumentEditorContainer::update_script_times() {
	for (int i = 0; i < tab_container->get_tab_count(); i++) {
		if (ScriptEditorBase *seb = Object::cast_to<ScriptEditorBase>(tab_container->get_tab_control(i))) {
			seb->edited_file_data.last_modified_time = FileAccess::get_modified_time(seb->edited_file_data.path);
		}
	}
}

void DocumentEditorContainer::apply_scripts() const {
	for (int i = 0; i < tab_container->get_tab_count(); i++) {
		ScriptEditorBase *seb = Object::cast_to<ScriptEditorBase>(tab_container->get_tab_control(i));
		if (!seb) {
			continue;
		}

		if (TextEditorBase *teb = Object::cast_to<TextEditorBase>(seb)) {
			teb->insert_final_newline();
		}
		seb->apply_code();
	}
}

void DocumentEditorContainer::reload_scripts(bool in_refresh_only) {
	// Call deferred to make sure it runs on the main thread.
	if (!Thread::is_main_thread()) {
		member_callable(this, &DocumentEditorContainer::_reload_scripts).call_deferred(in_refresh_only);
		return;
	}
	_reload_scripts(in_refresh_only);
}

void DocumentEditorContainer::_reload_scripts(bool in_refresh_only) {
	for (int i = 0; i < tab_container->get_tab_count(); i++) {
		ScriptEditorBase *seb = Object::cast_to<ScriptEditorBase>(tab_container->get_tab_control(i));
		if (!seb) {
			continue;
		}

		Ref<Resource> edited_res = seb->get_edited_resource();

		if (edited_res->is_built_in()) {
			continue; // Internal script, who cares.
		}

		if (in_refresh_only) {
			// Make sure the modified time is correct.
			seb->edited_file_data.last_modified_time = FileAccess::get_modified_time(edited_res->get_path());
		} else {
			uint64_t last_date = seb->edited_file_data.last_modified_time;
			uint64_t date = FileAccess::get_modified_time(edited_res->get_path());

			if (last_date == date) {
				continue;
			}
			seb->edited_file_data.last_modified_time = date;

			if (GraphScriptEditor *graph = Object::cast_to<GraphScriptEditor>(seb)) {
				graph->reload_from_file();
				update_docs_from_script(Ref<Script>(edited_res));
				continue;
			}

			Ref<Script> scr = edited_res;
			if (scr.is_valid()) {
				Ref<Script> rel_scr = ResourceLoader::load(scr->get_path(), scr->get_class(), ResourceFormatLoader::CACHE_MODE_IGNORE);
				CONTINUE_IF(rel_scr.is_null());
				scr->set_source_code(rel_scr->get_source_code());
				scr->reload(true);

				update_docs_from_script(scr);
			}

			Ref<JSON> json = edited_res;
			if (json.is_valid()) {
				Ref<JSON> rel_json = ResourceLoader::load(json->get_path(), json->get_class(), ResourceFormatLoader::CACHE_MODE_IGNORE);
				CONTINUE_IF(rel_json.is_null());
				json->parse(rel_json->get_parsed_text(), true);
			}

			Ref<TextFile> text_file = edited_res;
			if (text_file.is_valid()) {
				text_file->reload_from_file();
			}

			ShaderTextEditor *ste = Object::cast_to<ShaderTextEditor>(seb);
			if (ste) {
				Ref<Shader> shader = edited_res;
				Ref<ShaderInclude> shader_inc = edited_res;
				String new_code;
				if (shader.is_valid()) {
					Ref<Shader> rel_sh = ResourceLoader::load(shader->get_path(), shader->get_class(), ResourceFormatLoader::CACHE_MODE_IGNORE);
					CONTINUE_IF(rel_sh.is_null());
					new_code = rel_sh->get_code();
				} else if (shader_inc.is_valid()) {
					Ref<ShaderInclude> rel_sh_inc = ResourceLoader::load(shader_inc->get_path(), shader_inc->get_class(), ResourceFormatLoader::CACHE_MODE_IGNORE);
					CONTINUE_IF(rel_sh_inc.is_null());
					new_code = rel_sh_inc->get_code();
				}
				ste->set_code_block_changed(new_code);
			}
		}

		if (TextEditorBase *teb = Object::cast_to<TextEditorBase>(seb)) {
			Dictionary state = teb->get_edit_state();
			teb->reload_text();
			teb->set_edit_state(state);
		}
	}

	disk_changed->hide();
}

void DocumentEditorContainer::_auto_format_text(ScriptEditorBase *in_seb) {
	if (TextEditorBase *teb = Object::cast_to<TextEditorBase>(in_seb)) {
		if (trim_trailing_whitespace_on_save) {
			teb->trim_trailing_whitespace();
		}
		if (trim_final_newlines_on_save) {
			teb->trim_final_newlines();
		}
		if (convert_indent_on_save) {
			teb->convert_indent();
		}
	}
}

void DocumentEditorContainer::open_script_create_dialog(const String &in_base_name, const String &in_base_path) {
	_menu_option(FILE_MENU_NEW_SCRIPT);
	script_create_dialog->config(in_base_name, in_base_path);
}

void DocumentEditorContainer::open_text_file_create_dialog(const String &in_base_path, const String &in_base_name) {
	_menu_option(FILE_MENU_NEW_TEXTFILE);
	file_dialog->set_current_dir(in_base_path);
	file_dialog->set_current_file(in_base_name);
}

Ref<Resource> DocumentEditorContainer::open_file(const String &in_file) {
	if (_get_recognized_extensions().find(in_file.get_extension())) {
		Ref<Resource> scr = ResourceLoader::load(in_file);
		if (scr.is_null()) {
			EditorNode::get_singleton()->show_warning(TTR("Could not load file at:") + "\n\n" + in_file, TTR("Error!"));
			return Ref<Resource>();
		}

		edit(scr);
		return scr;
	}

	Error error;
	Ref<TextFile> text_file = _load_text_file(in_file, &error);
	if (error != OK) {
		EditorNode::get_singleton()->show_warning(TTR("Could not load file at:") + "\n\n" + in_file, TTR("Error!"));
		return Ref<Resource>();
	}

	if (text_file.is_valid()) {
		edit(text_file);
		return text_file;
	}
	return Ref<Resource>();
}

bool DocumentEditorContainer::can_open_file(const String &in_file) const {
	if (in_file.is_empty() || !FileAccess::exists(in_file)) {
		return false;
	}

	const String &file_type = ResourceLoader::get_resource_type(in_file);
	if (handled_resource_types.has(file_type)) {
		return true;
	}

	if (is_main_editor && textfile_extensions.has(in_file.get_extension())) {
		Error err;
		Ref<TextFile> text_file = _load_text_file(in_file, &err);
		if (text_file.is_valid() && err == OK) {
			return true;
		}
	}
	return false;
}

Error DocumentEditorContainer::close_file(const String &in_file) {
	for (int i = 0; i < tab_container->get_tab_count(); i++) {
		ScriptEditorBase *seb = Object::cast_to<ScriptEditorBase>(tab_container->get_tab_control(i));
		if (seb && seb->get_edited_resource()->get_path() == in_file) {
			if (seb->is_unsaved()) {
				seb->get_edited_resource()->reload_from_file();
			}
			_close_tab(i, false);
			return OK;
		}
	}
	return ERR_FILE_NOT_FOUND;
}

void DocumentEditorContainer::_add_callback(Object *in_obj, const String &in_function, const PackedStringArray &in_args) {
	RETURN_IF_NULL(in_obj);
	Ref<Script> scr = in_obj->get_script();
	RETURN_IF(scr.is_null());

	if (!scr->get_language()->can_make_function()) {
		return;
	}

	EditorNode::get_singleton()->push_item(scr.ptr());

	for (int i = 0; i < tab_container->get_tab_count(); i++) {
		ScriptTextEditor *ste = Object::cast_to<ScriptTextEditor>(tab_container->get_tab_control(i));
		if (!ste || ste->get_edited_resource() != scr) {
			continue;
		}

		ste->add_callback(in_function, in_args);

		_go_to_tab(i, true);

		// Save the current script so the changes can be picked up by an external editor.
		if (!scr.ptr()->is_built_in()) { // But only if it's not built-in script.
			save_current_script();
		} else {
			ste->apply_code();
			scr->reload(true);
		}

		break;
	}

	// Move back to the previously edited node to reselect it in the Inspector and the SignalsDock.
	// We assume that the previous item is the node on which the callbacks were added.
	EditorNode::get_singleton()->edit_previous_item();
}

void DocumentEditorContainer::_save_editor_state(ScriptEditorBase *in_editor_arg) {
	if (restoring_layout) {
		return;
	}

	const String &path = in_editor_arg->get_edited_resource()->get_path();
	if (path.is_empty()) {
		return;
	}

	if (TextEditorBase *teb = Object::cast_to<TextEditorBase>(in_editor_arg)) {
		script_editor_cache->set_value(path, "state", teb->get_edit_state());
	}
	// This is saved later when we save the editor layout.
}

void DocumentEditorContainer::_save_layout() {
	if (restoring_layout) {
		return;
	}

	EditorNode::get_singleton()->save_editor_layout_delayed();
}

void DocumentEditorContainer::_apply_editor_settings() {
	textfile_extensions.clear();
	const Vector<String> textfile_ext = ((String)(GET_EDITOR_SETTING("docks/filesystem/textfile_extensions"))).split(",", false);
	for (const String &E : textfile_ext) {
		textfile_extensions.insert(E);
	}

	trim_trailing_whitespace_on_save = GET_EDITOR_SETTING("text_editor/behavior/files/trim_trailing_whitespace_on_save");
	trim_final_newlines_on_save = GET_EDITOR_SETTING("text_editor/behavior/files/trim_final_newlines_on_save");
	convert_indent_on_save = GET_EDITOR_SETTING("text_editor/behavior/files/convert_indent_on_save");

	document_outline->update_editor_settings();

	_update_autosave_timer();

	DocumentNameDisplayMode previous_document_display_name_mode = document_display_name_mode;
	document_display_name_mode = (DocumentNameDisplayMode)(int)GET_EDITOR_SETTING("text_editor/script_list/list_script_names_as");
	if (previous_document_display_name_mode != document_display_name_mode) {
		_update_filenames();
	}

	DocumentSortMode previous_document_sort_by_mode = document_sort_by_mode;
	bool previous_document_sort_group_help_pages = document_sort_group_help_pages;
	document_sort_by_mode = (DocumentSortMode)(int)GET_EDITOR_SETTING("text_editor/script_list/sort_scripts_by");
	document_sort_group_help_pages = GET_EDITOR_SETTING("text_editor/script_list/group_help_pages");
	if (document_sort_by_mode != previous_document_sort_by_mode || document_sort_group_help_pages != previous_document_sort_group_help_pages) {
		sort_document_editors();
	}

	bool previous_highlight_scene_scripts = highlight_scene_scripts;
	highlight_scene_scripts = GET_EDITOR_SETTING("text_editor/script_list/highlight_scene_scripts");
	if (highlight_scene_scripts && !previous_highlight_scene_scripts) {
		_connect_to_scene();
	}

	document_list->update_editor_settings();

	ScriptSystem::set_reload_scripts_on_save(GET_EDITOR_SETTING("text_editor/behavior/files/auto_reload_and_parse_scripts_on_save"));

	for (int i = 0; i < tab_container->get_tab_count(); i++) {
		if (TextEditorBase *teb = Object::cast_to<TextEditorBase>(tab_container->get_tab_control(i))) {
			teb->update_settings();
		}
	}
}

void DocumentEditorContainer::_update_filenames() {
	if (restoring_layout) {
		return;
	}

	// Disambiguate filenames.
	const int num_open_editors = tab_container->get_tab_count();

	PackedStringArray disambiguated_names;
	disambiguated_names.reserve(num_open_editors);
	PackedStringArray full_paths;
	full_paths.reserve(num_open_editors);

	LocalVector<bool> unsaved;
	unsaved.reserve(num_open_editors);

	for (int i = 0; i < num_open_editors; i++) {
		Control *editor = tab_container->get_tab_control(i);
		ScriptEditorBase *seb = Object::cast_to<ScriptEditorBase>(editor);
		EditorHelp *eh = Object::cast_to<EditorHelp>(editor);
		if (seb) {
			unsaved.push_back(seb->is_unsaved());

			const String &path = seb->get_edited_resource()->get_path();
			const String &name = seb->get_document_name();
			String display_name;

			switch (document_display_name_mode) {
				case DISPLAY_NAME: {
					display_name = name;
				} break;
				case DISPLAY_DIR_AND_NAME: {
					if (!path.get_base_dir().get_file().is_empty()) {
						display_name = path.get_base_dir().get_file().path_join(name);
					} else {
						display_name = name;
					}
				} break;
				case DISPLAY_FULL_PATH: {
					display_name = path;
				} break;
			}
			full_paths.push_back(path);
			disambiguated_names.push_back(display_name);
		}
		if (eh) {
			const String name = eh->get_class().is_empty() ? TTR("Unknown Help Class") : eh->get_class().unquote();
			unsaved.push_back(false);

			full_paths.push_back(name);
			disambiguated_names.push_back(name);
		}
	}

	EditorNode::disambiguate_filenames(full_paths, disambiguated_names);

	for (int i = 0; i < disambiguated_names.size(); i++) {
		String name = disambiguated_names[i];
		if (unsaved[i]) {
			name += "(*)";
		}
		tab_container->set_tab_title(i, name);
		tab_container->get_tab_control(i)->set_name(name);
	}

	document_list->update_list();
	_update_document_name_button();
}

void DocumentEditorContainer::_files_moved(const String &in_old_file, const String &in_new_file) {
	if (!script_editor_cache->has_section(in_old_file)) {
		return;
	}

	for (int i = 0; i < tab_container->get_tab_count(); i++) {
		ScriptEditorBase *seb = Object::cast_to<ScriptEditorBase>(tab_container->get_tab_control(i));
		if (seb && seb->edited_file_data.path == in_old_file) {
			seb->edited_file_data.path = in_new_file;
			break;
		}
	}

	Variant state = script_editor_cache->get_value(in_old_file, "state");
	script_editor_cache->erase_section(in_old_file);
	script_editor_cache->set_value(in_new_file, "state", state);

	// If Script, update breakpoints with debugger.
	Array breakpoints = _get_cached_breakpoints_for_script(in_new_file);
	for (int breakpoint : breakpoints) {
		int line = (int)breakpoint + 1;
		EditorDebuggerNode::get_singleton()->set_breakpoint(in_old_file, line, false);
		if (!in_new_file.begins_with("local://") && ResourceLoader::exists(in_new_file, "Script")) {
			EditorDebuggerNode::get_singleton()->set_breakpoint(in_new_file, line, true);
		}
	}
	// This is saved later when we save the editor layout.
}

void DocumentEditorContainer::_file_removed(const String &in_removed_file) {
	for (int i = 0; i < tab_container->get_tab_count(); i++) {
		ScriptEditorBase *seb = Object::cast_to<ScriptEditorBase>(tab_container->get_tab_control(i));
		if (seb && seb->edited_file_data.path == in_removed_file) {
			// The script is deleted with no undo, so just close the tab.
			_close_tab(i, false);
		}
	}

	// Check closed.
	if (script_editor_cache->has_section(in_removed_file)) {
		Array breakpoints = _get_cached_breakpoints_for_script(in_removed_file);
		for (int breakpoint : breakpoints) {
			EditorDebuggerNode::get_singleton()->set_breakpoint(in_removed_file, (int)breakpoint + 1, false);
		}
		script_editor_cache->erase_section(in_removed_file);
	}
}

void DocumentEditorContainer::_update_find_replace_bar() {
	if (TextEditorBase *teb = Object::cast_to<TextEditorBase>(_get_current_editor())) {
		teb->set_find_replace_bar(find_replace_bar);
	} else {
		find_replace_bar->set_text_edit(nullptr);
		find_replace_bar->hide();
	}
}

void DocumentEditorContainer::_autosave_scripts() {
	save_all_scripts();
}

void DocumentEditorContainer::_update_autosave_timer() {
	if (!autosave_timer->is_inside_stage()) {
		return;
	}

	float autosave_time = GET_EDITOR_SETTING("text_editor/behavior/files/autosave_interval_secs");
	if (autosave_time > 0) {
		autosave_timer->set_wait_time(autosave_time);
		autosave_timer->start();
	} else {
		autosave_timer->stop();
	}
}

void DocumentEditorContainer::_split_dragged(float) {
	_save_layout();
}

void DocumentEditorContainer::input(const Ref<InputEvent> &in_event) {
	// This feature can be disabled to avoid interfering with other uses of the additional
	// mouse buttons, such as push-to-talk in a VoIP program.
	if (GET_EDITOR_SETTING("interface/editor/input/mouse_extra_buttons_navigate_history")) {
		const Ref<InputEventMouseButton> mb = in_event;

		// Navigate the script history using additional mouse buttons present on some mice.
		// This must be hardcoded as the editor shortcuts dialog doesn't allow assigning
		// more than one shortcut per action.
		Control *focus_owner = get_viewport()->gui_get_focus_owner();
		if (focus_owner && (this == focus_owner || is_ancestor_of(focus_owner))) {
			if (mb.is_valid() && mb->is_pressed() && is_visible_in_stage()) {
				if (mb->get_button_index() == MouseButton::MB_XBUTTON1) {
					_history_back();
				}

				if (mb->get_button_index() == MouseButton::MB_XBUTTON2) {
					_history_forward();
				}
			}
		}
	}
}

void DocumentEditorContainer::shortcut_input(const Ref<InputEvent> &in_event) {
	RETURN_IF(in_event.is_null());

	if (!is_visible_in_stage() || !in_event->is_pressed()) {
		return;
	}

	Control *focus_owner = get_viewport()->gui_get_focus_owner();
	if (!(focus_owner && (this == focus_owner || is_ancestor_of(focus_owner)))) {
		return;
	}

	if (is_main_editor && ED_IS_SHORTCUT("script_editor/zen_mode", in_event)) {
		_toggle_zen_mode();
		accept_event();
		return;
	}

	if (whole_window && in_event->is_action_pressed(CACHED_NAME("ui_cancel"), false, true)) {
		_toggle_whole_window();
		accept_event();
		return;
	}

	if (ED_IS_SHORTCUT("script_editor/next_script", in_event)) {
		document_list->goto_next_document();
		accept_event();
	}
	if (ED_IS_SHORTCUT("script_editor/prev_script", in_event)) {
		document_list->goto_next_document(true);
		accept_event();
	}

	static const HashMap<String, int> shortcut_mappings = {
		{ "script_editor/close_other_tabs", FILE_MENU_CLOSE_OTHER_TABS },
		{ "script_editor/close_tabs_below", FILE_MENU_CLOSE_TABS_BELOW },
		{ "script_editor/close_docs", FILE_MENU_CLOSE_DOCS },
		{ "script_editor/copy_path", FILE_MENU_COPY_PATH },
		{ "script_editor/copy_uid", FILE_MENU_COPY_UID },
		{ "script_editor/show_in_file_system", FILE_MENU_SHOW_IN_FILE_SYSTEM },
		{ "script_editor/move_document_up", FILE_MENU_MOVE_UP },
		{ "script_editor/move_document_down", FILE_MENU_MOVE_DOWN },
		{ "script_editor/sort_documents", FILE_MENU_SORT },
	};

	for (const KeyValue<String, int> &E : shortcut_mappings) {
		if (ED_IS_SHORTCUT(E.key, in_event)) {
			_menu_option(E.value);
			accept_event();
			break;
		}
	}

	if (in_event->is_echo()) {
		return;
	}

	const Callable custom_callback = EditorContextMenuPluginManager::get_singleton()->match_custom_shortcut(EditorContextMenuPlugin::CONTEXT_SLOT_SCRIPT_EDITOR, in_event);
	if (custom_callback.is_valid()) {
		EditorContextMenuPlugin::OptionsData context_data = DocumentEditorContainer::get_context_data(tab_container->get_current_tab_control());
		EditorContextMenuPluginManager::get_singleton()->invoke_callback(custom_callback, context_data);
		accept_event();
	}
}

void DocumentEditorContainer::_prepare_file_menu() {
	PopupMenu *in_menu = file_menu->get_popup();
	in_menu->set_item_disabled(in_menu->get_item_index(FILE_MENU_REOPEN_CLOSED), previous_scripts.is_empty());

	ScriptEditorBase *seb = _get_current_editor();
	const Ref<Resource> res = seb ? seb->get_edited_resource() : Ref<Resource>();
	if (res.is_valid()) {
		in_menu->set_item_disabled(in_menu->get_item_index(FILE_MENU_SAVE), res.is_null());
		in_menu->set_item_disabled(in_menu->get_item_index(FILE_MENU_SAVE_AS), res.is_null());
	}
	in_menu->set_item_disabled(in_menu->get_item_index(FILE_MENU_SAVE_ALL), !_has_script_tab());
	in_menu->set_item_disabled(in_menu->get_item_index(FILE_MENU_CLOSE), tab_container->get_tab_count() < 1);
	in_menu->set_item_disabled(in_menu->get_item_index(FILE_MENU_CLOSE_ALL), tab_container->get_tab_count() < 1);
	const Ref<Script> script = res;
	in_menu->set_item_disabled(in_menu->get_item_index(FILE_MENU_SOFT_RELOAD_TOOL), script.is_null() || !script->is_tool());
	in_menu->set_item_disabled(in_menu->get_item_index(FILE_MENU_RUN), script.is_null());
}

void DocumentEditorContainer::_file_menu_closed() {
	PopupMenu *menu = file_menu->get_popup();
	for (int i = 0; i < menu->get_item_count(); i++) {
		menu->set_item_disabled(i, false);
	}
}

struct SortItemData {
	String sort_key;
	int category = 0;
	int index = 0;
	Entity *editor = nullptr;

	bool operator<(const SortItemData &id) const {
		if (category == id.category) {
			if (sort_key == id.sort_key) {
				return index < id.index;
			} else {
				return sort_key.filenocasecmp_to(id.sort_key) < 0;
			}
		} else {
			return category < id.category;
		}
	}
};

void DocumentEditorContainer::sort_document_editors() {
	if (restoring_layout) {
		return;
	}
	if (document_sort_by_mode == SORT_BY_NONE && !document_sort_group_help_pages) {
		return;
	}
	const int num_open_editors = tab_container->get_tab_count();

	LocalVector<SortItemData> sort_items;
	sort_items.reserve(num_open_editors);

	for (int i = 0; i < num_open_editors; i++) {
		Control *editor = tab_container->get_tab_control(i);
		SortItemData item;
		item.index = i;
		item.editor = editor;

		ScriptEditorBase *seb = Object::cast_to<ScriptEditorBase>(editor);
		EditorHelp *eh = Object::cast_to<EditorHelp>(editor);
		if (seb) {
			item.category = 0;

			switch (document_sort_by_mode) {
				case SORT_BY_NAME: {
					const String &name = seb->get_document_name();
					item.sort_key = name.to_lower();
				} break;
				case SORT_BY_PATH: {
					const String &path = seb->get_edited_resource()->get_path();
					item.sort_key = path;
				} break;
				default:
					break;
			}
		}
		if (eh) {
			const String name = eh->get_class().is_empty() ? TTR("Unknown Help Class") : eh->get_class().unquote();

			item.category = document_sort_group_help_pages ? 1 : 0;
			item.sort_key = name.to_lower();
		}
		sort_items.push_back(item);
	}

	sort_items.sort();

	for (int i = 0; i < (int)sort_items.size(); i++) {
		tab_container->move_child(sort_items[i].editor, i);
	}

	document_list->update_list();
}

void DocumentEditorContainer::set_window_layout(Ref<ConfigFile> in_layout) {
	if (!in_layout->has_section_key(config_section, "open_scripts") && !in_layout->has_section_key(config_section, "open_help")) {
		return;
	}

	Array scripts = in_layout->get_value(config_section, "open_scripts");
	Array helps;
	if (in_layout->has_section_key(config_section, "open_help")) {
		helps = in_layout->get_value(config_section, "open_help");
	}

	restoring_layout = true;

	HashSet<String> loaded_scripts;
	List<String> extensions = _get_recognized_extensions();

	ScriptEditorNavigationMarker::get_singleton()->init_begin();

	_set_script_zoom_factor(in_layout->get_value(config_section, "zoom_factor", 1.0f));

	for (const Variant &v : scripts) {
		String path = v;

		Dictionary script_info = v;
		if (!script_info.is_empty()) {
			path = script_info["path"];
		}

		if (!_script_exists(path)) {
			if (script_editor_cache->has_section(path)) {
				script_editor_cache->erase_section(path);
			}
			continue;
		} else if (!path.is_resource_file() && !EditorNode::get_singleton()->is_scene_open(path.get_slice("::", 0))) {
			continue;
		}
		loaded_scripts.insert(path);

		bool is_script = false;
		if (path.is_resource_file()) {
			is_script = extensions.find(path.get_extension());
		} else {
			Ref<Script> scr = ResourceCache::get_ref(path);
			if (scr.is_valid()) {
				is_script = true;
			} else {
				continue;
			}
		}

		if (is_script) {
			Ref<Resource> scr = ResourceLoader::load(path);
			if (scr.is_null()) {
				continue;
			}
			if (!edit(scr, false)) {
				continue;
			}
		} else {
			Error error;
			Ref<TextFile> text_file = _load_text_file(path, &error);
			if (error != OK || text_file.is_null()) {
				continue;
			}
			if (!edit(text_file, false)) {
				continue;
			}
		}

		if (!script_info.is_empty()) {
			if (TextEditorBase *teb = Object::cast_to<TextEditorBase>(tab_container->get_tab_control(tab_container->get_tab_count() - 1))) {
				teb->set_edit_state(script_info["state"]);
			}
		}
	}

	for (int i = 0; i < helps.size(); i++) {
		String path = helps[i];
		if (path.is_empty()) { // invalid, skip
			continue;
		}
		_help_class_open(path);
	}

	for (int i = 0; i < tab_container->get_tab_count(); i++) {
		tab_container->get_tab_control(i)->set_meta("__editor_pass", Variant());
	}

	if (in_layout->has_section_key(config_section, "script_split_offset")) {
		script_split->set_split_offset(in_layout->get_value(config_section, "script_split_offset"));
	}

	if (in_layout->has_section_key(config_section, "list_split_offset")) {
		list_split->set_split_offset(in_layout->get_value(config_section, "list_split_offset"));
	}

	// Remove any deleted editors that have been removed between launches.
	// and if a Script, register breakpoints with the debugger.
	Vector<String> cached_editors = script_editor_cache->get_sections();
	for (const String &E : cached_editors) {
		if (loaded_scripts.has(E)) {
			continue;
		}

		if (!_script_exists(E)) {
			script_editor_cache->erase_section(E);
			continue;
		}

		Array breakpoints = _get_cached_breakpoints_for_script(E);
		for (int breakpoint : breakpoints) {
			EditorDebuggerNode::get_singleton()->set_breakpoint(E, (int)breakpoint + 1, true);
		}
	}

	restoring_layout = false;

	_update_filenames();
	sort_document_editors();
	ScriptEditorNavigationMarker::get_singleton()->init_end();

	bool selected_saved_history = false;
	if (in_layout->has_section_key(config_section, "selected_script")) {
		String selected_script = in_layout->get_value(config_section, "selected_script");
		// If the selected script is not in the list of open scripts, select nothing.
		for (int i = 0; i < tab_container->get_tab_count() && !selected_script.is_empty(); i++) {
			ScriptEditorBase *seb = Object::cast_to<ScriptEditorBase>(tab_container->get_tab_control(i));
			if (seb && seb->get_edited_resource()->get_path() == selected_script) {
				_go_to_tab(i, true);
				selected_saved_history = true;
				break;
			}
		}
	}
	ensure_select_current();

	if (!selected_saved_history && tab_container->get_child_count() > 0) {
		ScriptEditorNavigationMarker::get_singleton()->locate_begin();
		Control *tselected = tab_container->get_current_tab_control();
		TextEditorBase *teb = Object::cast_to<TextEditorBase>(tselected);
		if (teb && teb->get_code_editor()) {
			teb->get_code_editor()->trigger_history_save_on_navigate();
		}

		EditorHelp *eh = Object::cast_to<EditorHelp>(tselected);
		if (eh) {
			eh->trigger_history_save_on_navigate();
		}
		ScriptEditorNavigationMarker::get_singleton()->locate_end();
	}
}

void DocumentEditorContainer::get_window_layout(Ref<ConfigFile> in_layout) {
	Array scripts;
	Array helps;
	String selected_script;
	for (int i = 0; i < tab_container->get_tab_count(); i++) {
		if (ScriptEditorBase *seb = Object::cast_to<ScriptEditorBase>(tab_container->get_tab_control(i))) {
			const String path = seb->get_edited_resource()->get_path();
			if (path.is_empty()) {
				continue;
			}

			if (tab_container->get_current_tab_control() == tab_container->get_tab_control(i)) {
				selected_script = path;
			}

			_save_editor_state(seb);
			scripts.push_back(path);
		}

		if (EditorHelp *eh = Object::cast_to<EditorHelp>(tab_container->get_tab_control(i))) {
			helps.push_back(eh->get_class());
		}
	}

	in_layout->set_value(config_section, "open_scripts", scripts);
	in_layout->set_value(config_section, "selected_script", selected_script);
	in_layout->set_value(config_section, "open_help", helps);
	in_layout->set_value(config_section, "script_split_offset", script_split->get_split_offset());
	in_layout->set_value(config_section, "list_split_offset", list_split->get_split_offset());
	in_layout->set_value(config_section, "zoom_factor", zoom_factor);

	// Save the cache.
	script_editor_cache->save(EditorPaths::get_singleton()->get_project_settings_dir().path_join(cache_path));
}

void DocumentEditorContainer::_help_class_open(const String &in_class) {
	if (in_class.is_empty()) {
		return;
	}

	for (int i = 0; i < tab_container->get_tab_count(); i++) {
		EditorHelp *eh = Object::cast_to<EditorHelp>(tab_container->get_tab_control(i));

		if (eh && eh->get_class() == in_class) {
			_go_to_tab(i, true);
			return;
		}
	}

	EditorHelp *eh = heap_new(EditorHelp);

	eh->connect("go_to_help", member_callable(this, &DocumentEditorContainer::_help_class_goto));
	eh->connect("_request_save_new_history", member_callable(this, &DocumentEditorContainer::_save_new_history).bind(eh));

	// Go to the class first, so it has a class name when switching to it.
	ScriptEditorNavigationMarker::get_singleton()->locate_begin();
	eh->go_to_class(in_class);
	ScriptEditorNavigationMarker::get_singleton()->locate_end();

	tab_container->add_child(eh);
	_update_filenames();
	_go_to_tab(tab_container->get_tab_count() - 1);
	sort_document_editors();
	_add_recent_script(in_class);
	_save_layout();
}

void DocumentEditorContainer::_help_class_goto(const String &in_desc_arg) {
	const String cname = in_desc_arg.get_slicec(':', 1);

	for (int i = 0; i < tab_container->get_tab_count(); i++) {
		EditorHelp *eh = Object::cast_to<EditorHelp>(tab_container->get_tab_control(i));

		if (eh && eh->get_class() == cname) {
			ScriptEditorNavigationMarker::get_singleton()->locate_begin();
			eh->go_to_help(in_desc_arg);
			ScriptEditorNavigationMarker::get_singleton()->locate_end();
			_go_to_tab(i);
			return;
		}
	}

	EditorHelp *eh = heap_new(EditorHelp);

	eh->connect("go_to_help", member_callable(this, &DocumentEditorContainer::_help_class_goto));
	eh->connect("_request_save_new_history", member_callable(this, &DocumentEditorContainer::_save_new_history).bind(eh));

	ScriptEditorNavigationMarker::get_singleton()->locate_begin();
	eh->go_to_help(in_desc_arg);
	ScriptEditorNavigationMarker::get_singleton()->locate_end();

	tab_container->add_child(eh);
	_update_filenames();
	_go_to_tab(tab_container->get_tab_count() - 1);
	sort_document_editors();
	_add_recent_script(eh->get_class());
	_save_layout();
}

void DocumentEditorContainer::update_doc(const String &in_name_arg) {
	for (int i = 0; i < tab_container->get_tab_count(); i++) {
		EditorHelp *eh = Object::cast_to<EditorHelp>(tab_container->get_tab_control(i));
		if (eh && eh->get_class() == in_name_arg) {
			eh->update_doc();
			return;
		}
	}
}

void DocumentEditorContainer::clear_docs_from_script(const Ref<Script> &in_script) {
	RETURN_IF(in_script.is_null());

	for (const DocData::ClassDoc &cd : in_script->get_documentation()) {
		if (EditorHelp::get_doc_data()->has_doc(cd.name)) {
			EditorHelp::get_doc_data()->remove_doc(cd.name);
		}
	}
}

void DocumentEditorContainer::update_docs_from_script(const Ref<Script> &in_script) {
	RETURN_IF(in_script.is_null());

	for (const DocData::ClassDoc &cd : in_script->get_documentation()) {
		EditorHelp::get_doc_data()->add_doc(cd);
		update_doc(cd.name);
	}
}

void ScriptEditor::rename_symbol(const String &in_symbol, const EditorLanguage::LookupResult &in_lookup) {
	FindInFiles::get_singleton()->get_container()->create_rename_control(in_symbol, in_lookup);
	EditorDockManager::get_singleton()->focus_dock(FindInFiles::get_singleton()->get_container());

	LineEdit *name_edit = FindInFiles::get_singleton()->get_container()->get_search_control()->get_rename_line_edit();
	member_callable((Control *)name_edit, &Control::grab_focus).call_deferred(false);
	member_callable(name_edit, &LineEdit::select_all).call_deferred();
}

void DocumentEditorContainer::_update_selected_editor_menu() {
	for (ScriptEditorBase::EditMenusBase *editor_menu : editor_menus) {
		editor_menu->set_visible(editor_menu->handles(_get_current_editor()));
	}

	PopupMenu *search_popup = script_search_menu->get_popup();
	search_popup->clear();
	if (Object::cast_to<EditorHelp>(tab_container->get_current_tab_control())) {
		search_popup->add_shortcut(ED_SHORTCUT("script_editor/find", TTRC("Find..."), KeyModifierMask::CMD_OR_CTRL | Key::F), HELP_SEARCH_FIND);
		search_popup->add_shortcut(ED_SHORTCUT("script_editor/find_next", TTRC("Find Next"), Key::F3), HELP_SEARCH_FIND_NEXT);
		search_popup->add_shortcut(ED_SHORTCUT("script_editor/find_previous", TTRC("Find Previous"), KeyModifierMask::SHIFT | Key::F3), HELP_SEARCH_FIND_PREVIOUS);
		search_popup->add_separator();
		search_popup->add_shortcut(ED_GET_SHORTCUT("editor/find_in_files"), SEARCH_IN_FILES);
		search_popup->add_shortcut(ED_GET_SHORTCUT("editor/replace_in_files"), REPLACE_IN_FILES);
		script_search_menu->show();
	} else {
		if (tab_container->get_tab_count() == 0) {
			search_popup->add_shortcut(ED_GET_SHORTCUT("editor/find_in_files"), SEARCH_IN_FILES);
			search_popup->add_shortcut(ED_GET_SHORTCUT("editor/replace_in_files"), REPLACE_IN_FILES);
			script_search_menu->show();
		} else {
			script_search_menu->hide();
		}
	}
}

void DocumentEditorContainer::_update_history_pos(int in_new_pos) {
	Entity *n = tab_container->get_current_tab_control();
	history_pos = in_new_pos;
	tab_container->set_current_tab(tab_container->get_tab_idx_from_control(history[history_pos].control));

	n = history[history_pos].control;

	if (ScriptEditorBase *seb = Object::cast_to<ScriptEditorBase>(n)) {
		if (TextEditorBase *teb = Object::cast_to<TextEditorBase>(n)) {
			teb->set_edit_state(history[history_pos].state);
		}
		seb->ensure_focus();

		Ref<Script> scr = seb->get_edited_resource();
		if (scr.is_valid()) {
			ScriptEditor::get_singleton()->notify_script_changed(scr);
		}

		seb->validate_script();
	}

	if (EditorHelp *eh = Object::cast_to<EditorHelp>(n)) {
		eh->set_scroll(history[history_pos].state["row"]);
		eh->set_focused();
	}

	n->set_meta("__editor_pass", ++edit_pass);
	_update_history_arrows();
}

void DocumentEditorContainer::_history_forward() {
	if (history_pos < history.size() - 1) {
		ScriptEditorNavigationMarker::get_singleton()->traverse_begin();
		_update_history_pos(history_pos + 1);
		ScriptEditorNavigationMarker::get_singleton()->traverse_end();
	}
}

void DocumentEditorContainer::_history_back() {
	if (history_pos > 0) {
		ScriptEditorNavigationMarker::get_singleton()->traverse_begin();
		_update_history_pos(history_pos - 1);
		ScriptEditorNavigationMarker::get_singleton()->traverse_end();
	}
}

void DocumentEditorContainer::_roll_back_to_pre_tab() {
	Control *tselected = tab_container->get_current_tab_control();
	if (history_pos == -1 || history[history_pos].control != tselected) {
		return;
	}

	int pos = -1;
	for (int i = history_pos - 1; i >= 0; i--) {
		if (history[i].control != tselected) {
			pos = i;
			break;
		}
	}

	if (pos == -1) {
		history_pos = -1;
		history.clear();
	} else {
		_update_history_pos(pos);
		history.resize(history_pos + 1);
	}
}

Vector<Ref<Script>> DocumentEditorContainer::get_open_scripts() const {
	Vector<Ref<Script>> out_scripts = Vector<Ref<Script>>();

	for (int i = 0; i < tab_container->get_tab_count(); i++) {
		ScriptEditorBase *seb = Object::cast_to<ScriptEditorBase>(tab_container->get_tab_control(i));
		if (!seb) {
			continue;
		}

		Ref<Script> scr = seb->get_edited_resource();
		if (scr.is_valid()) {
			out_scripts.push_back(scr);
		}
	}

	return out_scripts;
}

ScriptEditorBase *DocumentEditorContainer::get_resource_editor(const Ref<Resource> &in_res) const {
	for (int i = 0; i < tab_container->get_tab_count(); i++) {
		ScriptEditorBase *seb = Object::cast_to<ScriptEditorBase>(tab_container->get_tab_control(i));
		if (seb && seb->get_edited_resource() == in_res) {
			return seb;
		}
	}
	return nullptr;
}

bool DocumentEditorContainer::script_goto_method(Ref<Script> in_script, const String &in_method) {
	int line = in_script->get_member_line(in_method);

	if (line == -1) {
		return false;
	}

	return edit(in_script, line, 0);
}

void DocumentEditorContainer::set_live_auto_reload_running_scripts(bool in_enabled) {
	auto_reload_running_scripts = in_enabled;
}

void DocumentEditorContainer::_calculate_script_name_button_size() {
	Ref<Font> font = script_name_button->get_theme_font(SCENE_NAME(font), CACHED_NAME("Button"));
	HorizontalAlignment alignment = script_name_button->get_text_alignment();
	int font_size = script_name_button->get_theme_font_size(SCENE_NAME(font_size), CACHED_NAME("Button"));
	String text = script_name_button->get_text();
	int jst_flags = TextSystem::JUSTIFICATION_WORD_BOUND | TextSystem::JUSTIFICATION_KASHIDA | TextSystem::JUSTIFICATION_SKIP_LAST_LINE | TextSystem::JUSTIFICATION_DO_NOT_SKIP_SINGLE_LINE;
	TextSystem::Direction direction = TextSystem::Direction(script_name_button->get_text_direction());
	Vector2 text_size = font->get_string_size(text, alignment, -1, font_size, jst_flags, direction, TextSystem::ORIENTATION_HORIZONTAL);

	script_name_width = text_size.x + script_name_button->get_theme_stylebox(CoreStringName(normal))->get_content_margin(SIDE_LEFT) + script_name_button->get_theme_stylebox(CoreStringName(normal))->get_content_margin(SIDE_RIGHT);
	_calculate_script_name_button_ratio();
}

void DocumentEditorContainer::_calculate_script_name_button_ratio() {
	const float total_width = script_name_button_hbox->get_size().width;
	if (total_width <= 0) {
		return;
	}

	// Make the ratios a fraction bigger, to avoid unnecessary trimming.
	const float extra_ratio = 4 / total_width;

	const float script_name_ratio = MIN(1, script_name_width / total_width + extra_ratio);
	script_name_button->set_stretch_ratio(script_name_ratio);

	float ratio_left = 1 - script_name_ratio;
	script_name_button_left_spacer->set_stretch_ratio(ratio_left / 2);
	script_name_button_right_spacer->set_stretch_ratio(ratio_left / 2);
}

void DocumentEditorContainer::_update_document_name_button() {
	if (tab_container->get_current_tab() >= 0) {
		const String &name = tab_container->get_tab_title(tab_container->get_current_tab());
		script_name_button->set_text(name);
		script_name_button->show();
		_calculate_script_name_button_size();
	} else {
		script_name_button->hide();
		script_name_button->set_text(String());
	}
}

void DocumentEditorContainer::_help_search(const String &in_text) {
	ScriptEditor::get_singleton()->open_help_search_dialog(in_text);
}

void DocumentEditorContainer::register_syntax_highlighter(const Ref<EditorSyntaxHighlighter> &in_syntax_highlighter) {
	RETURN_IF(in_syntax_highlighter.is_null());

	if (!syntax_highlighters.has(in_syntax_highlighter)) {
		syntax_highlighters.push_back(in_syntax_highlighter);
	}
}

void DocumentEditorContainer::unregister_syntax_highlighter(const Ref<EditorSyntaxHighlighter> &in_syntax_highlighter) {
	RETURN_IF(in_syntax_highlighter.is_null());

	syntax_highlighters.erase(in_syntax_highlighter);
}

int DocumentEditorContainer::script_editor_func_count = 0;
CreateScriptEditorFunc DocumentEditorContainer::script_editor_funcs[DocumentEditorContainer::SCRIPT_EDITOR_FUNC_MAX];

void DocumentEditorContainer::register_create_script_editor_function(CreateScriptEditorFunc in_func_arg) {
	RETURN_IF(script_editor_func_count == SCRIPT_EDITOR_FUNC_MAX);
	script_editor_funcs[script_editor_func_count++] = in_func_arg;
}

void DocumentEditorContainer::_validation_updated() {
	document_list->update_list();

	document_outline->update_outline();
	document_outline->update_visibility();
}

void DocumentEditorContainer::_set_script_zoom_factor(float in_zoom_factor) {
	if (zoom_factor == in_zoom_factor) {
		return;
	}

	zoom_factor = in_zoom_factor;
}

void DocumentEditorContainer::_update_code_editor_zoom_factor(CodeTextEditor *in_code_text_editor) {
	if (in_code_text_editor && in_code_text_editor->is_visible_in_stage() && zoom_factor != in_code_text_editor->get_zoom_factor()) {
		in_code_text_editor->set_zoom_factor(zoom_factor);
	}
}

DocumentEditorContainer::DocumentEditorContainer(bool in_is_main_editor, const String &in_config_section, const String &in_cache_path) {
	is_main_editor = in_is_main_editor;
	config_section = in_config_section;
	cache_path = in_cache_path;

	script_editor_cache.instantiate();
	script_editor_cache->load(EditorPaths::get_singleton()->get_project_settings_dir().path_join(cache_path));

	VBoxContainer *main_container = heap_new(VBoxContainer);
	add_child(main_container);

	menu_hb = heap_new(HBoxContainer);
	main_container->add_child(menu_hb);

	script_split = heap_new(HSplitContainer);
	main_container->add_child(script_split);
	script_split->set_v_size_flags(SIZE_EXPAND_FILL);
	script_split->set_drag_nested_intersections(true);

#ifdef ANDROID_ENABLED
	virtual_keyboard_spacer = heap_new(Control);
	virtual_keyboard_spacer->set_h_size_flags(SIZE_EXPAND_FILL);
	main_container->add_child(virtual_keyboard_spacer);
#endif

	list_split = heap_new(VSplitContainer);
	script_split->add_child(list_split);
	list_split->set_v_size_flags(SIZE_EXPAND_FILL);
	list_split->set_drag_nested_intersections(true);

	document_list = heap_new(DocumentList(this));

	list_split->add_child(document_list);
	script_split->set_split_offset(200 * EDSCALE);

	document_outline = heap_new(DocumentOutline(this));
	document_outline->set_custom_minimum_size(Size2(0, 90));
	document_outline->set_v_size_flags(SIZE_EXPAND_FILL);
	list_split->add_child(document_outline);

	VBoxContainer *code_editor_container = heap_new(VBoxContainer);
	script_split->add_child(code_editor_container);

	tab_container = heap_new(TabContainer);
	tab_container->set_tabs_visible(false);
	tab_container->set_custom_minimum_size(Size2(200, 0) * EDSCALE);
	code_editor_container->add_child(tab_container);
	tab_container->set_h_size_flags(SIZE_EXPAND_FILL);
	tab_container->set_v_size_flags(SIZE_EXPAND_FILL);

	// Only the Logic screen has modes. The shader panel keeps its tabs as they are.
	if (is_main_editor) {
		mode_area = _make_mode_area();
		code_editor_container->add_child(mode_area);
	}

	find_replace_bar = heap_new(FindReplaceBar);
	code_editor_container->add_child(find_replace_bar);
	find_replace_bar->hide();

	ED_SHORTCUT("script_editor/sort_documents", TTRC("Sort Documents"));
	ED_SHORTCUT("script_editor/move_document_up", TTRC("Move Document Up"));
	ED_SHORTCUT("script_editor/move_document_down", TTRC("Move Document Down"));
	// FIXME: These should be `Key::GREATER` and `Key::LESS` but those don't work.
	ED_SHORTCUT("script_editor/next_script", TTRC("Next Script"), KeyModifierMask::CMD_OR_CTRL | KeyModifierMask::SHIFT | Key::PERIOD);
	ED_SHORTCUT("script_editor/prev_script", TTRC("Previous Script"), KeyModifierMask::CMD_OR_CTRL | KeyModifierMask::SHIFT | Key::COMMA);

	ED_SHORTCUT("script_editor/save", TTRC("Save"), KeyModifierMask::ALT | KeyModifierMask::CMD_OR_CTRL | Key::S);
	ED_SHORTCUT("script_editor/save_as", TTRC("Save As..."));
	ED_SHORTCUT("script_editor/save_all", TTRC("Save All"), KeyModifierMask::SHIFT | KeyModifierMask::ALT | Key::S);
	ED_SHORTCUT_OVERRIDE("script_editor/save_all", "macos", KeyModifierMask::META | KeyModifierMask::CTRL | Key::S);

	ED_SHORTCUT("script_editor/reload_script_soft", TTRC("Soft Reload Tool Script"), KeyModifierMask::CMD_OR_CTRL | KeyModifierMask::ALT | Key::R);
	ED_SHORTCUT("script_editor/run_file", TTRC("Run"), KeyModifierMask::CMD_OR_CTRL | KeyModifierMask::SHIFT | Key::X);

	ED_SHORTCUT("script_editor/copy_path", TTRC("Copy File Path"));
	ED_SHORTCUT("script_editor/copy_uid", TTRC("Copy File UID"));
	ED_SHORTCUT("script_editor/show_in_file_system", TTRC("Show in FileSystem"));

	ED_SHORTCUT_ARRAY("script_editor/history_previous", TTRC("History Previous"), { int32_t(KeyModifierMask::ALT | Key::LEFT), int32_t(Key::BACK) });
	ED_SHORTCUT_ARRAY("script_editor/history_next", TTRC("History Next"), { int32_t(KeyModifierMask::ALT | Key::RIGHT), int32_t(Key::FORWARD) });
	ED_SHORTCUT_OVERRIDE("script_editor/history_previous", "macos", KeyModifierMask::ALT | KeyModifierMask::META | Key::LEFT);
	ED_SHORTCUT_OVERRIDE("script_editor/history_next", "macos", KeyModifierMask::ALT | KeyModifierMask::META | Key::RIGHT);

	ED_SHORTCUT("script_editor/close_file", TTRC("Close"), KeyModifierMask::CMD_OR_CTRL | Key::W);
	ED_SHORTCUT("script_editor/close_all", TTRC("Close All"));
	ED_SHORTCUT("script_editor/close_other_tabs", TTRC("Close Other Tabs"));
	ED_SHORTCUT("script_editor/close_tabs_below", TTRC("Close Tabs Below"));
	ED_SHORTCUT("script_editor/close_docs", TTRC("Close Docs"));

	ED_SHORTCUT("script_editor/toggle_files_panel", TTRC("Toggle Files Panel"), KeyModifierMask::CMD_OR_CTRL | Key::BACKSLASH);
	ED_SHORTCUT("script_editor/zen_mode", TTRC("Zen Mode"), KeyModifierMask::ALT | KeyModifierMask::SHIFT | Key::Z);

	set_input_enabled(true);
	set_shortcut_input_enabled(true);

	toggle_files_button = heap_new(Button);
	toggle_files_button->set_theme_type_variation(SCENE_NAME(FlatButton));
	toggle_files_button->set_v_size_flags(SIZE_EXPAND | SIZE_SHRINK_CENTER);
	toggle_files_button->set_tooltip_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	toggle_files_button->connect(SCENE_NAME(toggled), member_callable(this, &DocumentEditorContainer::_toggle_files_pressed));
	toggle_files_button->set_accessibility_name(TTRC("Toggle Document List"));
	toggle_files_button->set_toggle_mode(true);
	toggle_files_button->set_flat(true);
	toggle_files_button->set_shortcut_context(this);
	toggle_files_button->set_shortcut(ED_GET_SHORTCUT("script_editor/toggle_files_panel"));
	menu_hb->add_child(toggle_files_button);
	bool initial_state = EditorSettings::get_singleton()->get_project_metadata("show_files_panel", config_section, true);
	toggle_files_button->set_pressed_no_signal(initial_state);
	_toggle_files_pressed(initial_state);

	VSeparator *sep = heap_new(VSeparator);
	menu_hb->add_child(sep);

	file_menu = heap_new(MenuButton);
	file_menu->set_flat(false);
	file_menu->set_theme_type_variation("FlatMenuButton");
	file_menu->set_text(TTRC("File"));
	file_menu->set_switch_on_hover(true);
	file_menu->set_shortcut_context(this);
	file_menu->get_popup()->connect(SCENE_NAME(id_pressed), member_callable(this, &DocumentEditorContainer::_menu_option));
	file_menu->get_popup()->connect("about_to_popup", member_callable(this, &DocumentEditorContainer::_prepare_file_menu));
	file_menu->get_popup()->connect("popup_hide", member_callable(this, &DocumentEditorContainer::_file_menu_closed));
	menu_hb->add_child(file_menu);
	recent_scripts = heap_new(PopupMenu);
	recent_scripts->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	recent_scripts->connect(SCENE_NAME(id_pressed), member_callable(this, &DocumentEditorContainer::_open_recent_script));
	_update_recent_scripts();

	theme_submenu = heap_new(PopupMenu);
	theme_submenu->connect(SCENE_NAME(id_pressed), member_callable(this, &DocumentEditorContainer::_theme_option));
	theme_submenu->add_shortcut(ED_SHORTCUT("script_editor/import_theme", TTRC("Import Theme...")), THEME_IMPORT);
	theme_submenu->add_shortcut(ED_SHORTCUT("script_editor/reload_theme", TTRC("Reload Theme")), THEME_RELOAD);
	theme_submenu->add_separator();
	theme_submenu->add_shortcut(ED_SHORTCUT("script_editor/save_theme_as", TTRC("Save Theme As...")), THEME_SAVE_AS);

	if (is_main_editor) {
		file_menu->get_popup()->add_shortcut(ED_SHORTCUT("script_editor/new_script", TTRC("New Script..."), KeyModifierMask::CMD_OR_CTRL | Key::N), FILE_MENU_NEW);
		file_menu->get_popup()->add_shortcut(ED_SHORTCUT("script_editor/open", TTRC("Open...")), FILE_MENU_OPEN);
	} else {
		file_menu->get_popup()->add_shortcut(ED_SHORTCUT("script_editor/new_shader", TTRC("New Shader..."), KeyModifierMask::CMD_OR_CTRL | Key::N), FILE_MENU_NEW_SHADER);
		file_menu->get_popup()->add_shortcut(ED_SHORTCUT("script_editor/new_include", TTRC("New Shader Include..."), KeyModifierMask::CMD_OR_CTRL | KeyModifierMask::SHIFT | Key::N), FILE_MENU_NEW_INCLUDE);
		file_menu->get_popup()->add_shortcut(ED_SHORTCUT("script_editor/open_shader", TTRC("Load Shader File..."), KeyModifierMask::CMD_OR_CTRL | Key::O), FILE_MENU_OPEN_SHADER);
		file_menu->get_popup()->add_shortcut(ED_SHORTCUT("script_editor/open_include", TTRC("Load Shader Include File..."), KeyModifierMask::CMD_OR_CTRL | KeyModifierMask::SHIFT | Key::O), FILE_MENU_OPEN_INCLUDE);
	}
	file_menu->get_popup()->add_shortcut(ED_GET_SHORTCUT("script_editor/reopen_closed_script"), FILE_MENU_REOPEN_CLOSED);
	file_menu->get_popup()->add_submenu_entity_item(TTRC("Open Recent"), recent_scripts, FILE_MENU_OPEN_RECENT);
	file_menu->get_popup()->add_separator();
	file_menu->get_popup()->add_shortcut(ED_GET_SHORTCUT("script_editor/save"), FILE_MENU_SAVE);
	file_menu->get_popup()->add_shortcut(ED_GET_SHORTCUT("script_editor/save_as"), FILE_MENU_SAVE_AS);
	file_menu->get_popup()->add_shortcut(ED_GET_SHORTCUT("script_editor/save_all"), FILE_MENU_SAVE_ALL);
	file_menu->get_popup()->add_separator();
	file_menu->get_popup()->add_shortcut(ED_GET_SHORTCUT("script_editor/close_file"), FILE_MENU_CLOSE);
	file_menu->get_popup()->add_shortcut(ED_GET_SHORTCUT("script_editor/close_all"), FILE_MENU_CLOSE_ALL);
	file_menu->get_popup()->add_separator();
	if (is_main_editor) {
		file_menu->get_popup()->add_shortcut(ED_GET_SHORTCUT("script_editor/reload_script_soft"), FILE_MENU_SOFT_RELOAD_TOOL);
		file_menu->get_popup()->add_shortcut(ED_GET_SHORTCUT("script_editor/run_file"), FILE_MENU_RUN);
		file_menu->get_popup()->add_separator();
	}
	file_menu->get_popup()->add_submenu_entity_item(TTRC("Theme"), theme_submenu, FILE_MENU_THEME_SUBMENU);

	script_search_menu = heap_new(MenuButton);
	script_search_menu->set_flat(false);
	script_search_menu->set_theme_type_variation("FlatMenuButton");
	script_search_menu->set_text(TTRC("Search"));
	script_search_menu->set_switch_on_hover(true);
	script_search_menu->set_shortcut_context(this);
	script_search_menu->get_popup()->connect(SCENE_NAME(id_pressed), member_callable(this, &DocumentEditorContainer::_menu_option));
	menu_hb->add_child(script_search_menu);

	if (is_main_editor) {
		MenuButton *debug_menu_btn = heap_new(MenuButton);
		debug_menu_btn->set_flat(false);
		debug_menu_btn->set_theme_type_variation("FlatMenuButton");
		menu_hb->add_child(debug_menu_btn);
		debug_menu_btn->hide(); // Handled by EditorDebuggerNode below.

		EditorDebuggerNode *debugger = EditorDebuggerNode::get_singleton();
		debugger->set_script_debug_button(debug_menu_btn);
		debugger->connect("goto_script_line", member_callable(this, &DocumentEditorContainer::_goto_script_line));
		debugger->connect("set_execution", member_callable(this, &DocumentEditorContainer::_set_execution));
		debugger->connect("clear_execution", member_callable(this, &DocumentEditorContainer::_clear_execution));
		debugger->connect("breakpoint_set_in_tree", member_callable(this, &DocumentEditorContainer::_set_breakpoint));
		debugger->connect("breakpoints_cleared_in_tree", member_callable(this, &DocumentEditorContainer::_clear_breakpoints));
	}

	script_name_button_hbox = heap_new(HBoxContainer);
	script_name_button_hbox->set_h_size_flags(SIZE_EXPAND_FILL);
	script_name_button_hbox->add_theme_constant_override("separation", 0);
	script_name_button_hbox->connect(SCENE_NAME(item_rect_changed), member_callable(this, &DocumentEditorContainer::_calculate_script_name_button_ratio));
	menu_hb->add_child(script_name_button_hbox);

	script_name_button_left_spacer = heap_new(Control);
	script_name_button_left_spacer->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	script_name_button_hbox->add_child(script_name_button_left_spacer);

	script_name_button = heap_new(Button);
	script_name_button->set_flat(true);
	script_name_button->set_theme_type_variation(SCENE_NAME(FlatButton));
	script_name_button->set_text_overrun_behavior(TextSystem::OVERRUN_TRIM_ELLIPSIS);
	script_name_button->set_h_size_flags(SIZE_EXPAND_FILL);
	script_name_button->set_tooltip_text(TTRC("Navigate to document list."));
	script_name_button->connect(SCENE_NAME(pressed), member_callable(this, &DocumentEditorContainer::_on_script_name_pressed));
	script_name_button_hbox->add_child(script_name_button);

	script_name_button_right_spacer = heap_new(Control);
	script_name_button_right_spacer->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	script_name_button_hbox->add_child(script_name_button_right_spacer);

	site_search = heap_new(Button);
	site_search->set_theme_type_variation(SCENE_NAME(FlatButton));
	site_search->set_accessibility_name(TTRC("Site Search"));
	site_search->connect(SCENE_NAME(pressed), member_callable(this, &DocumentEditorContainer::_menu_option).bind(SEARCH_WEBSITE));
	menu_hb->add_child(site_search);

	if (is_main_editor) {
		help_search = heap_new(Button);
		help_search->set_theme_type_variation(SCENE_NAME(FlatButton));
		help_search->set_accessibility_name(TTRC("Search Help"));
		help_search->connect(SCENE_NAME(pressed), member_callable(this, &DocumentEditorContainer::_menu_option).bind(SEARCH_HELP));
		menu_hb->add_child(help_search);
		help_search->set_tooltip_text(TTRC("Search the reference documentation."));
	}

	menu_hb->add_child(heap_new(VSeparator));

	script_back = heap_new(Button);
	script_back->set_theme_type_variation(SCENE_NAME(FlatButton));
	script_back->set_tooltip_text(TTRC("Go to previous edited document."));
	script_back->set_shortcut(ED_GET_SHORTCUT("script_editor/history_previous"));
	script_back->set_shortcut_context(this);
	script_back->set_disabled(true);
	menu_hb->add_child(script_back);
	script_back->connect(SCENE_NAME(pressed), member_callable(this, &DocumentEditorContainer::_history_back));

	script_forward = heap_new(Button);
	script_forward->set_theme_type_variation(SCENE_NAME(FlatButton));
	script_forward->set_tooltip_text(TTRC("Go to next edited document."));
	script_forward->set_shortcut(ED_GET_SHORTCUT("script_editor/history_next"));
	script_forward->set_shortcut_context(this);
	script_forward->set_disabled(true);
	menu_hb->add_child(script_forward);
	script_forward->connect(SCENE_NAME(pressed), member_callable(this, &DocumentEditorContainer::_history_forward));

	whole_window_button = heap_new(Button);
	whole_window_button->set_theme_type_variation(SCENE_NAME(FlatButton));
	whole_window_button->set_text(TTRC("Exit full screen"));
	whole_window_button->set_tooltip_text(TTRC("Dock this graph and bring the panels back. Esc does the same."));
	whole_window_button->hide();
	menu_hb->add_child(whole_window_button);
	whole_window_button->connect(SCENE_NAME(pressed), member_callable(this, &DocumentEditorContainer::_toggle_whole_window));

	tab_container->connect("tab_changed", member_callable(this, &DocumentEditorContainer::ensure_select_current).unbind(1));
	tab_container->connect("tab_changed", member_callable(this, &DocumentEditorContainer::_follow_current_tab).unbind(1));
	tab_container->connect("tab_changed", member_callable(this, &DocumentEditorContainer::_update_whole_window).unbind(1));
	_update_mode_area();

	erase_tab_confirm = heap_new(ConfirmationDialog);
	erase_tab_confirm->set_flag(Window::FLAG_RESIZE_DISABLED, true);
	erase_tab_confirm->set_ok_button_text(TTRC("Save"));
	erase_tab_confirm->add_button(TTRC("Discard"), DisplaySystem::get_singleton()->get_swap_cancel_ok(), "discard");
	erase_tab_confirm->connect(SCENE_NAME(confirmed), member_callable(this, &DocumentEditorContainer::_close_current_tab).bind(true));
	erase_tab_confirm->connect("custom_action", member_callable(this, &DocumentEditorContainer::_close_discard_current_tab));
	add_child(erase_tab_confirm);

	script_create_dialog = heap_new(ScriptCreateDialog);
	script_create_dialog->set_title(TTRC("Create Script"));
	add_child(script_create_dialog);
	script_create_dialog->connect("script_created", member_callable(this, &DocumentEditorContainer::_resource_created));

	file_dialog_option = -1;
	file_dialog = heap_new(EditorFileDialog);
	add_child(file_dialog);
	file_dialog->connect("file_selected", member_callable(this, &DocumentEditorContainer::_file_dialog_action));

	// Only the main Script screen has a Code mode.
	if (is_main_editor) {
		code_file_dialog = heap_new(CodeFileDialog);
		code_file_dialog->connect("files_created", member_callable(this, &DocumentEditorContainer::_code_files_created));
		add_child(code_file_dialog);
	}

	shader_create_dialog = heap_new(ShaderCreateDialog);
	shader_create_dialog->connect("shader_created", member_callable(this, &DocumentEditorContainer::_resource_created));
	shader_create_dialog->connect("shader_include_created", member_callable(this, &DocumentEditorContainer::_resource_created));
	add_child(shader_create_dialog);

	error_dialog = heap_new(AcceptDialog);
	add_child(error_dialog);

	disk_changed = heap_new(ConfirmationDialog);
	{
		disk_changed->set_title(TTRC("Files have been modified outside Orblit"));

		VBoxContainer *vbc = heap_new(VBoxContainer);
		disk_changed->add_child(vbc);

		Label *files_are_newer_label = heap_new(Label);
		files_are_newer_label->set_text(TTRC("The following files are newer on disk:"));
		vbc->add_child(files_are_newer_label);

		disk_changed_list = heap_new(Tree);
		disk_changed_list->set_hide_root(true);
		disk_changed_list->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
		disk_changed_list->set_accessibility_name(TTRC("The following files are newer on disk:"));
		disk_changed_list->set_v_size_flags(SIZE_EXPAND_FILL);
		vbc->add_child(disk_changed_list);

		Label *what_action_label = heap_new(Label);
		what_action_label->set_text(TTRC("What action should be taken?"));
		vbc->add_child(what_action_label);

		disk_changed->connect(SCENE_NAME(confirmed), member_callable(this, &DocumentEditorContainer::reload_scripts).bind(false));
		disk_changed->set_ok_button_text(TTRC("Reload from disk"));

		disk_changed->add_button(TTRC("Ignore external changes"), !DisplaySystem::get_singleton()->get_swap_cancel_ok(), "resave");
		disk_changed->connect("custom_action", member_callable(this, &DocumentEditorContainer::_resave_scripts));
	}

	add_child(disk_changed);

	autosave_timer = heap_new(Timer);
	autosave_timer->set_one_shot(false);
	autosave_timer->connect(SCENE_NAME(stage_entered), member_callable(this, &DocumentEditorContainer::_update_autosave_timer));
	autosave_timer->connect("timeout", member_callable(this, &DocumentEditorContainer::_autosave_scripts));
	add_child(autosave_timer);

	history_pos = -1;

	trim_trailing_whitespace_on_save = GET_EDITOR_SETTING("text_editor/behavior/files/trim_trailing_whitespace_on_save");
	trim_final_newlines_on_save = GET_EDITOR_SETTING("text_editor/behavior/files/trim_final_newlines_on_save");
	convert_indent_on_save = GET_EDITOR_SETTING("text_editor/behavior/files/convert_indent_on_save");

	//// Highlighters ////

	Ref<EditorJSONSyntaxHighlighter> json_syntax_highlighter;
	json_syntax_highlighter.instantiate();
	register_syntax_highlighter(json_syntax_highlighter);

	Ref<EditorMarkdownSyntaxHighlighter> markdown_syntax_highlighter;
	markdown_syntax_highlighter.instantiate();
	register_syntax_highlighter(markdown_syntax_highlighter);

	Ref<EditorConfigFileSyntaxHighlighter> config_file_syntax_highlighter;
	config_file_syntax_highlighter.instantiate();
	register_syntax_highlighter(config_file_syntax_highlighter);

	Ref<EditorCppSyntaxHighlighter> cpp_syntax_highlighter;
	cpp_syntax_highlighter.instantiate();
	register_syntax_highlighter(cpp_syntax_highlighter);

	Ref<GDShaderSyntaxHighlighter> gdshader_syntax_highlighter;
	gdshader_syntax_highlighter.instantiate();
	register_syntax_highlighter(gdshader_syntax_highlighter);
}

void ScriptEditor::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_START: {
			_apply_editor_settings();
		} break;

		case EditorSettings::NOTIFICATION_EDITOR_SETTINGS_CHANGED: {
			if (EditorSettings::get_singleton()->check_changed_settings_in_group("text_editor")) {
				_apply_editor_settings();
			}
		} break;
	}
}

bool ScriptEditor::should_use_external_editor(const Ref<Script> &in_for_script) {
	bool use_external_editor = external_editor_active ||
			(in_for_script.is_valid() && in_for_script->get_language()->overrides_external_editor());
	return use_external_editor && !(in_for_script.is_valid() && in_for_script->is_built_in()); // Ignore external editor for built-in scripts.
}

void ScriptEditor::focus_editor() {
	EditorDockManager::get_singleton()->force_focus_dock(this);
}

void ScriptEditor::focus_script_editor(const Ref<Resource> &in_for_resource) {
	if (!should_use_external_editor(in_for_resource)) {
		focus_editor();
	}
}

void ScriptEditor::update_layout(EditorDock::DockLayout in_layout, int in_slot) {
	begin_bulk_theme_override();
	if (in_layout == DOCK_LAYOUT_FLOATING) {
		remove_theme_constant_override("margin_left");
		remove_theme_constant_override("margin_right");
		remove_theme_constant_override("margin_bottom");
	} else {
		int margin = EDSCALE_RND(EditorNode::get_singleton()->get_editor_theme()->get_constant("base_margin", EditorStringName(Editor)));
		add_theme_constant_override("margin_left", margin);
		add_theme_constant_override("margin_right", margin);
		add_theme_constant_override("margin_bottom", margin);
	}
	end_bulk_theme_override();
}

void ScriptEditor::_update_margins() {
	update_layout(get_current_layout(), get_current_slot());
}

void ScriptEditor::_apply_editor_settings() {
	external_editor_active = GET_EDITOR_SETTING("text_editor/external/use_external_editor");
	set_allow_switch_screen(!bool(GET_EDITOR_SETTING("text_editor/behavior/navigation/stay_in_script_editor_on_node_selected")));
}

void ScriptEditor::_on_find_in_files_result_selected(const String &fpath, int line_number, int begin, int end) {
	ScriptEditorNavigationMarker::get_singleton()->locate_begin();
	if (ResourceLoader::exists(fpath)) {
		Ref<Resource> res = ResourceLoader::load(fpath);

		if (fpath.has_extension("oshader") || fpath.has_extension("oshaderinc")) {
			ShaderEditorPlugin *shader_editor = Object::cast_to<ShaderEditorPlugin>(EditorNode::get_editor_data().get_editor_by_name("Shader"));
			shader_editor->edit(res.ptr());
			shader_editor->set_current();
			if (ShaderTextEditor *shader_te = Object::cast_to<ShaderTextEditor>(shader_editor->get_shader_container()->get_resource_editor(res))) {
				shader_te->goto_line_selection(line_number - 1, begin, end);
			}
			ScriptEditorNavigationMarker::get_singleton()->locate_end();
			return;
		} else {
			Ref<Script> scr = res;
			Ref<JSON> json = res;
			if (scr.is_valid() || json.is_valid()) {
				edit(scr);

				ScriptTextEditor *ste = Object::cast_to<ScriptTextEditor>(get_current_editor());
				if (ste) {
					focus_script_editor(res);
					ste->goto_line_selection(line_number - 1, begin, end);
				}
				ScriptEditorNavigationMarker::get_singleton()->locate_end();
				return;
			}
		}
	}

	// If the file is not a valid resource/script, load it as a text file.
	Ref<Resource> text_file = script_container->open_file(fpath);
	if (text_file.is_valid()) {
		TextEditor *te = Object::cast_to<TextEditor>(get_current_editor());
		if (te) {
			te->goto_line_selection(line_number - 1, begin, end);
		}
	}
	ScriptEditorNavigationMarker::get_singleton()->locate_end();
}

void ScriptEditor::_goto_line(int in_line) {
	TextEditorBase *teb = Object::cast_to<TextEditorBase>(get_current_editor());
	if (teb) {
		ScriptEditorNavigationMarker::get_singleton()->locate_begin();
		teb->goto_line(in_line);
		ScriptEditorNavigationMarker::get_singleton()->locate_end();
	}
}

TypedArray<ScriptEditorBase> ScriptEditor::_get_open_script_editors() const {
	TypedArray<ScriptEditorBase> script_editors;
	for (Control *editor : script_container->get_all_editors()) {
		ScriptEditorBase *seb = Object::cast_to<ScriptEditorBase>(editor);
		if (seb) {
			script_editors.push_back(seb);
		}
	}
	return script_editors;
}

Ref<Script> ScriptEditor::_get_current_script() {
	ScriptEditorBase *seb = get_current_editor();
	if (seb) {
		Ref<Script> scr = seb->get_edited_resource();
		return scr.is_valid() ? scr : nullptr;
	} else {
		return nullptr;
	}
}

TypedArray<Script> ScriptEditor::_get_open_scripts() const {
	TypedArray<Script> ret;
	Vector<Ref<Script>> scripts = get_open_scripts();
	for (const Ref<Script> &script : scripts) {
		ret.push_back(script);
	}
	return ret;
}

void ScriptEditor::set_scene_root_script(const Ref<Script> &in_script) {
	if (in_script.is_null() || should_use_external_editor(in_script)) {
		return;
	}

	bool open_dominant = GET_EDITOR_SETTING("text_editor/behavior/files/open_dominant_script_on_scene_change");
	if (open_dominant) {
		edit(in_script);
	}
}

void ScriptEditor::notify_script_close(const Ref<Script> &in_script) {
	emit_signal(CACHED_NAME("script_close"), in_script);
}

void ScriptEditor::notify_script_changed(const Ref<Script> &in_script) {
	emit_signal(CACHED_NAME("editor_script_changed"), in_script);
}

void ScriptEditor::open_help_search_dialog(const String &in_search_text) {
	help_search_dialog->popup_dialog(in_search_text);
}

void ScriptEditor::register_members() {
	ClassRegistry::bind_method("get_current_editor", &ScriptEditor::get_current_editor);
	ClassRegistry::bind_method("get_open_script_editors", &ScriptEditor::_get_open_script_editors);
	ClassRegistry::bind_method("get_breakpoints", &ScriptEditor::_get_breakpoints);

	ClassRegistry::bind_method(D_METHOD("register_syntax_highlighter", "syntax_highlighter"), &ScriptEditor::register_syntax_highlighter);
	ClassRegistry::bind_method(D_METHOD("unregister_syntax_highlighter", "syntax_highlighter"), &ScriptEditor::unregister_syntax_highlighter);

	ClassRegistry::bind_method(D_METHOD("goto_line", "line_number"), &ScriptEditor::_goto_line);
	ClassRegistry::bind_method(D_METHOD("get_current_script"), &ScriptEditor::_get_current_script);
	ClassRegistry::bind_method(D_METHOD("get_open_scripts"), &ScriptEditor::_get_open_scripts);
	ClassRegistry::bind_method(D_METHOD("open_script_create_dialog", "base_name", "base_path"), &ScriptEditor::open_script_create_dialog);
	ClassRegistry::bind_method(D_METHOD("reload_open_files"), &ScriptEditor::reload_open_files);

	ClassRegistry::bind_method(D_METHOD("goto_help", "topic"), &ScriptEditor::goto_help);
	ClassRegistry::bind_method(D_METHOD("update_docs_from_script", "script"), &ScriptEditor::update_docs_from_script);
	ClassRegistry::bind_method(D_METHOD("clear_docs_from_script", "script"), &ScriptEditor::clear_docs_from_script);

	ClassRegistry::bind_method(D_METHOD("get_unsaved_files"), &ScriptEditor::get_unsaved_files);

	ClassRegistry::bind_method(D_METHOD("save_all_scripts"), &ScriptEditor::save_all_scripts);
	ClassRegistry::bind_method(D_METHOD("close_file", "path"), &ScriptEditor::close_file);

	ADD_SIGNAL(MethodInfo("editor_script_changed", PropertyInfo(Variant::OBJECT, "script", PROPERTY_HINT_RESOURCE_TYPE, Script::get_static_class_name())));
	ADD_SIGNAL(MethodInfo("script_close", PropertyInfo(Variant::OBJECT, "script", PROPERTY_HINT_RESOURCE_TYPE, Script::get_static_class_name())));
}

ScriptEditor::ScriptEditor() {
	script_editor = this;

	script_container = heap_new(DocumentEditorContainer(true, "ScriptEditor", "script_editor_cache.cfg"));
	script_container->set_handled_resource_types({ "Script", "JSON" });
	add_child(script_container);
	connect("_focused", member_callable(script_container, &DocumentEditorContainer::focus_active_editor));

	help_search_dialog = heap_new(EditorHelpSearch);
	add_child(help_search_dialog);
	help_search_dialog->connect("go_to_help", member_callable(script_container, &DocumentEditorContainer::goto_help));

	FindInFilesContainer *find_in_files = FindInFiles::get_singleton()->get_container();
	find_in_files->connect("result_selected", member_callable(this, &ScriptEditor::_on_find_in_files_result_selected));
	find_in_files->connect("files_modified", member_callable(script_container, &DocumentEditorContainer::reload_open_files));

	EditorNode::get_singleton()->get_gui_base()->connect(SCENE_NAME(theme_changed), member_callable(this, &ScriptEditor::_update_margins));
}

ScriptEditor::~ScriptEditor() {
	ScriptEditorNavigationMarker::release_singleton();
}

void ScriptEditorPlugin::shortcut_input(const Ref<InputEvent> &in_event) {
	if (in_event.is_null() || !in_event->is_pressed() || in_event->is_echo()) {
		return;
	}

	if (make_floating_shortcut.is_valid() && make_floating_shortcut->matches_event(in_event)) {
		script_editor->make_floating();
	}
}

bool ScriptEditorPlugin::open_in_external_editor(const String &in_path, int in_line, int in_col, bool in_ignore_project) {
	const String path = GET_EDITOR_SETTING("text_editor/external/exec_path");
	if (path.is_empty()) {
		return false;
	}

	String flags = GET_EDITOR_SETTING("text_editor/external/exec_flags");

	List<String> args;
	bool has_file_flag = false;

	if (!flags.is_empty()) {
		flags = flags.replacen("{line}", itos(MAX(in_line + 1, 1)));
		flags = flags.replacen("{col}", itos(in_col + 1));
		flags = flags.strip_edges().replace("\\\\", "\\");

		int from = 0;
		int num_chars = 0;
		bool inside_quotes = false;

		for (int i = 0; i < flags.size(); i++) {
			if (flags[i] == '"' && (!i || flags[i - 1] != '\\')) {
				if (!inside_quotes) {
					from++;
				}
				inside_quotes = !inside_quotes;

			} else if (flags[i] == '\0' || (!inside_quotes && flags[i] == ' ')) {
				String arg = flags.substr(from, num_chars);
				if (arg.contains("{file}")) {
					has_file_flag = true;
				}

				// Do path replacement here, else there will be issues with spaces and quotes
				if (in_ignore_project) {
					arg = arg.replacen("{project}", String());
				} else {
					arg = arg.replacen("{project}", ProjectSettings::get_singleton()->get_resource_path());
				}
				arg = arg.replacen("{file}", in_path);
				args.push_back(arg);

				from = i + 1;
				num_chars = 0;
			} else {
				num_chars++;
			}
		}
	}

	// Default to passing script path if no {file} flag is specified.
	if (!has_file_flag) {
		args.push_back(in_path);
	}
	return OS::get_singleton()->create_process(path, args) == OK;
}

void ScriptEditorPlugin::edit(Object *in_object) {
	if (!in_object) {
		return;
	}

	if (Object::cast_to<Script>(in_object)) {
		Script *in_script = Object::cast_to<Script>(in_object);
		String res_path = in_script->get_path().get_slice("::", 0);

		// Only update main editor screen if using in-engine editor.
		if (!in_script->is_built_in() && (bool(GET_EDITOR_SETTING("text_editor/external/use_external_editor")) || in_script->get_language()->overrides_external_editor())) {
			skip_visible = true;
		} else if (in_script->is_built_in() && !res_path.is_empty()) {
			EditorNode::get_singleton()->load_scene_or_resource(res_path, false, false);
		}
		script_editor->edit(in_script);
	} else if (Object::cast_to<JSON>(in_object) || Object::cast_to<TextFile>(in_object)) {
		script_editor->edit(Object::cast_to<Resource>(in_object));
	}
}

bool ScriptEditorPlugin::handles(Object *in_object) const {
	if (Object::cast_to<Script>(in_object)) {
		return true;
	} else if (Object::cast_to<JSON>(in_object)) {
		// This is here to stop resource files of class JSON from getting confused
		// with json files and being opened in the text editor.
		if (Object::cast_to<JSON>(in_object)->get_path().get_extension().to_lower() == "json") {
			return true;
		}
	} else if (Object::cast_to<TextFile>(in_object)) {
		return true;
	}

	return in_object->is_class("Script");
}

void ScriptEditorPlugin::make_visible(bool in_visible) {
	if (in_visible) {
		if (skip_visible) {
			skip_visible = false;
			return;
		}
		script_editor->focus_editor();
		script_editor->get_script_container()->ensure_select_current();
	}
}

String ScriptEditorPlugin::get_unsaved_status(const String &in_for_scene) const {
	const PackedStringArray unsaved_scripts = script_editor->get_script_container()->get_unsaved_scripts();
	if (unsaved_scripts.is_empty()) {
		return String();
	}

	PackedStringArray message;
	if (!in_for_scene.is_empty()) {
		PackedStringArray unsaved_built_in_scripts;

		const String scene_file = in_for_scene.get_file();
		for (const String &E : unsaved_scripts) {
			if (!E.is_resource_file() && E.contains(scene_file)) {
				unsaved_built_in_scripts.append(E);
			}
		}

		if (unsaved_built_in_scripts.is_empty()) {
			return String();
		} else {
			message.push_back(TTR("There are unsaved changes in the following built-in resource(s)"));
			message.append_array(unsaved_built_in_scripts);
			return String("\n").join(message);
		}
	}

	message.push_back(TTR("Save changes to the following file(s) before quitting?"));
	message.append_array(unsaved_scripts);
	return String("\n").join(message);
}

void ScriptEditorPlugin::save_external_data() {
	if (!EditorNode::get_singleton()->is_exiting()) {
		script_editor->save_all_scripts();
	}
}

void ScriptEditorPlugin::set_window_layout(Ref<ConfigFile> in_layout) {
	if (bool(GET_EDITOR_SETTING("text_editor/behavior/files/restore_scripts_on_load"))) {
		script_editor->get_script_container()->set_window_layout(in_layout);
	}
}

void ScriptEditorPlugin::get_window_layout(Ref<ConfigFile> in_layout) {
	script_editor->get_script_container()->get_window_layout(in_layout);
}

ScriptEditorPlugin::ScriptEditorPlugin() {
	script_editor_plugin = this;

	ED_SHORTCUT("script_editor/reopen_closed_script", TTRC("Reopen Closed Script"), KeyModifierMask::CMD_OR_CTRL | KeyModifierMask::SHIFT | Key::T);
	ED_SHORTCUT("script_editor/clear_recent", TTRC("Clear Recent Scripts"));

	ED_SHORTCUT("script_text_editor/convert_to_uppercase", TTRC("Uppercase"), KeyModifierMask::SHIFT | Key::F4);
	ED_SHORTCUT("script_text_editor/convert_to_lowercase", TTRC("Lowercase"), KeyModifierMask::SHIFT | Key::F5);
	ED_SHORTCUT("script_text_editor/capitalize", TTRC("Capitalize"), KeyModifierMask::SHIFT | Key::F6);

	make_floating_shortcut = ED_SHORTCUT_AND_COMMAND("script_editor/make_floating", TTRC("Make Floating"));
	set_shortcut_input_enabled(true);

	heap_new(FindInFiles);

	script_editor = heap_new(ScriptEditor);
	script_editor->set_name(TTRC("Script"));
	script_editor->set_icon_name("Script");
	script_editor->set_available_layouts(EditorDock::DOCK_LAYOUT_MAIN_SCREEN | EditorDock::DOCK_LAYOUT_FLOATING);
	script_editor->set_default_slot(EditorDock::DOCK_SLOT_MAIN_SCREEN);
	script_editor->set_dock_shortcut(ED_GET_SHORTCUT("editor/editor_script"));

	EditorDockManager::get_singleton()->add_dock(script_editor);

	ScriptSystem::set_reload_scripts_on_save(GET_EDITOR_SETTING("text_editor/behavior/files/auto_reload_and_parse_scripts_on_save"));
}

ScriptEditorPlugin::~ScriptEditorPlugin() {
	heap_delete(FindInFiles::get_singleton());
}
