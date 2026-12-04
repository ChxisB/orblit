/**************************************************************************/
/*  create_dialog.cpp                                                     */

#include "create_dialog.h"

#include "core/io/resource_loader.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "editor/doc/editor_help.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/file_system/editor_paths.h"
#include "editor/settings/editor_feature_profile.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "editor/widgets/filter_line_edit.h"
#include "scene/ui/box_container.h"
#include "scene/ui/button.h"
#include "scene/ui/item_list.h"
#include "scene/ui/menu_button.h"
#include "scene/ui/tree.h"

void CreateDialog::popup_create(bool in_dont_clear, bool in_replace_mode, const String &in_current_type, const String &in_current_name) {
	_fill_type_list();

	types_enabled[TYPE_BUILT_IN] = EditorSettings::get_singleton()->get_project_metadata("create_dialog", "built_in_enabled", true);
	types_enabled[TYPE_CUSTOM] = EditorSettings::get_singleton()->get_project_metadata("create_dialog", "custom_enabled", true);
	types_enabled[TYPE_EDITOR] = EditorSettings::get_singleton()->get_project_metadata("create_dialog", "editor_enabled", false);
	_update_filter_button_state();

	icon_fallback = search_options->has_theme_icon(base_type, EditorStringName(EditorIcons)) ? base_type : "Object";

	if (in_dont_clear) {
		search_box->select_all();
	} else {
		search_box->clear();
	}

	if (in_replace_mode) {
		search_box->set_text(in_current_type);
	}

	search_box->grab_focus();
	_update_search();

	if (in_replace_mode) {
		set_title(vformat(TTR("Change Type of \"%s\""), in_current_name));
		set_ok_button_text(TTR("Change"));
	} else {
		set_title(vformat(TTR("Create New %s"), base_type));
		set_ok_button_text(TTR("Create"));
	}

	_load_favorites_and_history();
	_save_and_update_favorite_list();

	// Restore valid window bounds or pop up at default size.
	Rect2 saved_size = EditorSettings::get_singleton()->get_project_metadata("dialog_bounds", "create_new_node", Rect2());
	if (saved_size != Rect2()) {
		popup(saved_size);
	} else {
		popup_centered_clamped(Size2(900, 700) * EDSCALE, 0.8);
	}
}

void CreateDialog::for_inherit() {
	allow_abstract_scripts = true;
}

void CreateDialog::_fill_type_list() {
	LocalVector<StringName> complete_type_list;
	ClassRegistry::get_class_list(complete_type_list);
	ScriptSystem::get_global_class_list(complete_type_list);

	EditorData &ed = EditorNode::get_editor_data();
	HashMap<String, DocData::ClassDoc> &class_docs_list = EditorHelp::get_doc_data()->class_list;

	for (const StringName &type : complete_type_list) {
		if (!_should_hide_type(type)) {
			TypeInfo type_info;
			type_info.type_name = type;

			const DocData::ClassDoc *class_docs = class_docs_list.getptr(type);
			if (class_docs) {
				type_info.search_keywords = class_docs->keywords.split(",");

				for (int i = 0; i < type_info.search_keywords.size(); i++) {
					type_info.search_keywords.set(i, type_info.search_keywords[i].strip_edges());
				}
			}

			type_info_list.push_back(type_info);

			if (!ed.get_custom_types().has(type)) {
				continue;
			}

			const Vector<EditorData::CustomType> &ct = ed.get_custom_types()[type];
			for (int i = 0; i < ct.size(); i++) {
				custom_type_parents[ct[i].name] = type;
				custom_type_indices[ct[i].name] = i;

				TypeInfo custom_type_info;
				custom_type_info.type_name = ct[i].name;
				type_info_list.push_back(custom_type_info);
			}
		}
	}

	struct TypeInfoCompare {
		StringName::AlphCompare compare;

		_FORCE_INLINE_ bool operator()(const TypeInfo &l, const TypeInfo &r) const {
			return compare(l.type_name, r.type_name);
		}
	};

	type_info_list.sort_custom<TypeInfoCompare>();
}

bool CreateDialog::_is_type_preferred(const String &in_type_arg) const {
	if (ClassRegistry::class_exists(in_type_arg)) {
		return ClassRegistry::is_parent_class(in_type_arg, preferred_search_result_type);
	}

	return EditorNode::get_editor_data().script_class_is_parent(in_type_arg, preferred_search_result_type);
}

void CreateDialog::_script_button_clicked(TreeItem *in_item, int in_column, int in_button_id, MouseButton in_mouse_button_index) {
	if (in_mouse_button_index != MouseButton::LEFT) {
		return;
	}
	// The id of opening-script button is 1.
	if (in_button_id != 1) {
		return;
	}

	String scr_path = ScriptSystem::get_global_class_path(in_item->get_text(0));
	Ref<Script> scr = ResourceLoader::load(scr_path, "Script");
	RETURN_IF_MSG(scr.is_null(), vformat("Could not load the script from resource path: %s", scr_path));
	EditorNode::get_singleton()->push_item_no_inspector(scr.ptr());

	hide();
	_cleanup();
}

bool CreateDialog::_is_class_disabled_by_feature_profile(const StringName &in_class) const {
	Ref<EditorFeatureProfile> profile = EditorFeatureProfileManager::get_singleton()->get_current_profile();

	return profile.is_valid() && profile->is_class_disabled(in_class);
}

bool CreateDialog::_should_hide_type(const StringName &in_type_arg) const {
	if (_is_class_disabled_by_feature_profile(in_type_arg)) {
		return true;
	}

	if (ClassRegistry::class_exists(in_type_arg)) {
		if (!ClassRegistry::can_instantiate(in_type_arg) || ClassRegistry::is_virtual(in_type_arg)) {
			return true; // Can't create abstract or virtual class.
		}

		if (!ClassRegistry::is_parent_class(in_type_arg, base_type)) {
			return true; // Wrong inheritance.
		}

		if (!ClassRegistry::is_class_exposed(in_type_arg)) {
			return true; // Unexposed types.
		}

		for (const StringName &E : type_blacklist) {
			if (ClassRegistry::is_parent_class(in_type_arg, E)) {
				return true; // Parent type is blacklisted.
			}
		}
		for (const StringName &F : custom_type_blocklist) {
			if (ClassRegistry::is_parent_class(in_type_arg, F)) {
				return true; // Parent type is excluded in custom type blocklist.
			}
		}
	} else {
		if (!ScriptSystem::is_global_class(in_type_arg)) {
			return true;
		}
		if (!EditorNode::get_editor_data().script_class_is_parent(in_type_arg, base_type)) {
			return true; // Wrong inheritance.
		}

		StringName native_type = ScriptSystem::get_global_class_native_base(in_type_arg);
		if (ClassRegistry::class_exists(native_type)) {
			if (!ClassRegistry::can_instantiate(native_type)) {
				return true;
			} else if (custom_type_blocklist.has(in_type_arg) || custom_type_blocklist.has(native_type)) {
				return true;
			}
		}

		String script_path = ScriptSystem::get_global_class_path(in_type_arg);
		if (script_path.begins_with("res://addons/")) {
			int i = script_path.find_char('/', 13); // 13 is length of "res://addons/".
			while (i > -1) {
				const String plugin_path = script_path.substr(0, i).path_join("plugin.cfg");
				if (FileAccess::exists(plugin_path)) {
					return !EditorNode::get_singleton()->is_addon_plugin_enabled(plugin_path);
				}
				i = script_path.find_char('/', i + 1);
			}
		}
		// Abstract scripts cannot be instantiated.
		String path = ScriptSystem::get_global_class_path(in_type_arg);
		Ref<Script> scr = ResourceLoader::load(path, "Script");
		return scr.is_null() || (!allow_abstract_scripts && scr->is_abstract());
	}

	return false;
}

void CreateDialog::_update_search() {
	search_options->clear();
	search_options_types.clear();

	TreeItem *root = search_options->create_item();
	root->set_text(0, base_type);
	root->set_icon(0, search_options->get_editor_theme_icon(icon_fallback));
	search_options_types[base_type] = root;
	_configure_search_option_item(root, base_type, ClassRegistry::class_exists(base_type) ? TypeCategory::CPP_TYPE : TypeCategory::OTHER_TYPE, "");

	const String search_text = search_box->get_text();
	bool type_filter_enabled = search_text.is_empty();

	selectable_types.clear();
	if (type_filter_enabled) {
		for (const TypeInfo &candidate : type_info_list) {
			bool is_script_type = !ClassRegistry::class_exists(candidate.type_name);
			bool is_extension = !is_script_type && ClassRegistry::is_native_extension(candidate.type_name);
			bool is_editor = false;
			if (!is_script_type) {
				const ClassRegistry::APIType api_type = ClassRegistry::get_api_type(candidate.type_name);
				is_editor = (api_type == ClassRegistry::API_EDITOR || api_type == ClassRegistry::API_EDITOR_EXTENSION);
			}

			bool valid = false;
			if (is_script_type) {
				valid = types_enabled[TYPE_CUSTOM];
			} else if (is_extension) {
				if (is_editor) {
					valid = types_enabled[TYPE_EDITOR];
				} else {
					valid = types_enabled[TYPE_CUSTOM];
				}
			} else {
				// Native type.
				if (is_editor) {
					valid = types_enabled[TYPE_EDITOR];
				} else {
					valid = types_enabled[TYPE_BUILT_IN];
				}
			}

			if (valid) {
				selectable_types.insert(candidate.type_name);
			}
		}
	}

	float highest_score = 0.0f;
	StringName best_match;

	for (const TypeInfo &candidate : type_info_list) {
		if (type_filter_enabled && !selectable_types.has(candidate.type_name)) {
			continue;
		}
		String match_keyword;

		// First check if the name matches. If it does not, try the search keywords.
		float score = _score_type(candidate.type_name, search_text);
		if (score < 0.0f) {
			for (const String &keyword : candidate.search_keywords) {
				score = _score_type(keyword, search_text);

				// Reduce the score of keywords, since they are an indirect match.
				score *= 0.1f;

				if (score >= 0.0f) {
					match_keyword = keyword;
					break;
				}
			}
		}

		// Search did not match.
		if (score < 0.0f) {
			continue;
		}

		_add_type(candidate.type_name, ClassRegistry::class_exists(candidate.type_name) ? TypeCategory::CPP_TYPE : TypeCategory::OTHER_TYPE, match_keyword);

		if (score > highest_score) {
			highest_score = score;
			best_match = candidate.type_name;
		}
	}

	// Select the best result.
	if (search_text.is_empty()) {
		select_type(base_type);
	} else if (best_match != StringName()) {
		select_type(best_match);
	} else {
		favorite->set_disabled(true);
		help_bit->set_custom_text(String(), String(), vformat(TTR("No results for \"%s\"."), search_text.replace("[", "[lb]")));
		get_ok_button()->set_disabled(true);
		search_options->deselect_all();
	}
}

void CreateDialog::_add_type(const StringName &in_type_arg, TypeCategory in_type_category, const String &in_match_keyword) {
	if (search_options_types.has(in_type_arg)) {
		return;
	}

	TypeCategory inherited_type = TypeCategory::OTHER_TYPE;

	StringName inherits;
	if (in_type_category == TypeCategory::CPP_TYPE) {
		inherits = ClassRegistry::get_parent_class(in_type_arg);
		inherited_type = TypeCategory::CPP_TYPE;
	} else {
		if (in_type_category == TypeCategory::PATH_TYPE) {
			RETURN_IF(!ResourceLoader::exists(in_type_arg, "Script"));
			Ref<Script> scr = ResourceLoader::load(in_type_arg, "Script");
			RETURN_IF(scr.is_null());

			Ref<Script> base = scr->get_base_script();
			if (base.is_null()) {
				// Must be a native base type.
				StringName extends = scr->get_instance_base_type();
				if (extends == StringName()) {
					// Not a valid script (has compile errors), we therefore ignore it as it can not be instantiated anyway (when selected).
					return;
				}

				inherits = extends;
				inherited_type = TypeCategory::CPP_TYPE;
			} else {
				inherits = base->get_global_name();

				if (inherits == StringName()) {
					inherits = base->get_path();
					inherited_type = TypeCategory::PATH_TYPE;
				}
			}
		} else if (ScriptSystem::is_global_class(in_type_arg)) {
			inherits = ScriptSystem::get_global_class_base(in_type_arg);
			bool is_native_class = ClassRegistry::class_exists(inherits);
			inherited_type = is_native_class ? TypeCategory::CPP_TYPE : TypeCategory::OTHER_TYPE;
		} else {
			inherits = custom_type_parents[in_type_arg];
			if (ClassRegistry::class_exists(inherits)) {
				inherited_type = TypeCategory::CPP_TYPE;
			}
		}
	}

	// Should never happen, but just in case...
	RETURN_IF(inherits == StringName());

	_add_type(inherits, inherited_type, "");

	TreeItem *item = search_options->create_item(search_options_types[inherits]);
	search_options_types[in_type_arg] = item;
	_configure_search_option_item(item, in_type_arg, in_type_category, in_match_keyword);
}

void CreateDialog::_configure_search_option_item(TreeItem *out_item, const StringName &in_type_arg, TypeCategory in_type_category, const String &in_match_keyword) {
	bool script_type = ScriptSystem::is_global_class(in_type_arg);
	bool is_abstract = false;
	bool is_custom_type = false;
	String type_name;
	String text;
	if (in_type_category == TypeCategory::CPP_TYPE) {
		type_name = in_type_arg;
		text = in_type_arg;
	} else if (in_type_category == TypeCategory::PATH_TYPE) {
		type_name = "\"" + in_type_arg + "\"";
		text = "\"" + in_type_arg + "\"";
	} else if (script_type) {
		is_custom_type = true;
		type_name = in_type_arg;
		text = in_type_arg;

		if (!allow_abstract_scripts) {
			is_abstract = ScriptSystem::is_global_class_abstract(in_type_arg);
		}

		String tooltip = TTR("Script path: %s");
		bool is_tool = ScriptSystem::is_global_class_tool(in_type_arg);
		if (is_tool) {
			tooltip = TTR("The script will run in the editor.") + "\n" + tooltip;
		}
		const String script_path = ScriptSystem::get_global_class_path(in_type_arg);
		out_item->add_button(0, get_editor_theme_icon(CACHED_NAME("Script")), 1, false, vformat(tooltip, script_path));
		out_item->set_meta(CACHED_NAME("_script_path"), script_path);
		if (is_tool) {
			int button_index = out_item->get_button_count(0) - 1;
			out_item->set_button_color(0, button_index, get_theme_color(CACHED_NAME("accent_color"), EditorStringName(Editor)));
		}
	} else {
		is_custom_type = true;
		type_name = custom_type_parents[in_type_arg];
		text = in_type_arg;
	}

	if (!in_match_keyword.is_empty()) {
		text += "      - " + vformat(TTR("Matches the \"%s\" keyword."), in_match_keyword);
	}
	out_item->set_text(0, text);

	Array meta;
	meta.append(is_custom_type);
	meta.append(type_name);
	out_item->set_metadata(0, meta);

	bool can_instantiate = (in_type_category == TypeCategory::CPP_TYPE && ClassRegistry::can_instantiate(in_type_arg)) ||
			(in_type_category == TypeCategory::OTHER_TYPE && !(!allow_abstract_scripts && is_abstract));
	bool instantiable = can_instantiate && !(ClassRegistry::class_exists(in_type_arg) && ClassRegistry::is_virtual(in_type_arg));

	out_item->set_meta(CACHED_NAME("__instantiable"), instantiable);

	out_item->set_icon(0, EditorNode::get_singleton()->get_class_icon(in_type_arg));
	if (!instantiable) {
		out_item->set_custom_color(0, search_options->get_theme_color(CACHED_NAME("font_disabled_color"), EditorStringName(Editor)));
	}

	HashMap<String, DocData::ClassDoc>::Iterator class_doc = EditorHelp::get_doc_data()->class_list.find(in_type_arg);

	bool is_experimental = (class_doc && class_doc->value.is_experimental);

	if (is_experimental) {
		out_item->add_button(0, get_editor_theme_icon("NodeWarning"), 0, false, TTR("This class is marked as experimental."));
	}

	if (!search_box->get_text().is_empty()) {
		out_item->set_collapsed(false);
	} else {
		// Don't collapse the root node or an abstract node on the first tree level.
		bool should_collapse = in_type_arg != base_type && (out_item->get_parent()->get_text(0) != base_type || can_instantiate);

		if (should_collapse && bool(GET_EDITOR_SETTING("docks/scene_tree/start_create_dialog_fully_expanded"))) {
			should_collapse = false; // Collapse all nodes anyway.
		}
		out_item->set_collapsed(should_collapse);
	}

	const String &description = DTR(class_doc ? class_doc->value.brief_description : "");
	out_item->set_tooltip_text(0, description);

	if (in_type_category == TypeCategory::OTHER_TYPE && !script_type) {
		Ref<Texture2D> icon = EditorNode::get_editor_data().get_custom_types()[custom_type_parents[in_type_arg]][custom_type_indices[in_type_arg]].icon;
		if (icon.is_valid()) {
			out_item->set_icon(0, icon);
		}
	}
}

float CreateDialog::_score_type(const String &in_type_arg, const String &in_search) const {
	if (in_search.is_empty()) {
		return 0.0f;
	}

	// Determine the best match for a non-empty search.
	if (!in_search.is_subsequence_ofn(in_type_arg)) {
		return -1.0f;
	}

	if (in_type_arg == in_search) {
		// Always favor an exact match (case-sensitive), since clicking a favorite will set the search text to the type.
		return 1.0f;
	}

	float inverse_length = 1.f / float(in_type_arg.length());

	// Favor types where search term is a substring close to the start of the type.
	float w = 0.5f;
	int pos = in_type_arg.findn(in_search);
	float score = (pos > -1) ? 1.0f - w * MIN(1, 3 * pos * inverse_length) : MAX(0.f, .9f - w);

	// Favor shorter items: they resemble the search term more.
	w = 0.9f;
	score *= (1 - w) + w * MIN(1.0f, in_search.length() * inverse_length);

	score *= _is_type_preferred(in_type_arg) ? 1.0f : 0.9f;

	// Add score for being a favorite type.
	score *= favorite_list.has(in_type_arg) ? 1.0f : 0.8f;

	// Look through at most 5 recent items
	bool in_recent = false;
	constexpr int RECENT_COMPLETION_SIZE = 5;
	for (int i = 0; i < MIN(RECENT_COMPLETION_SIZE - 1, recent->get_item_count()); i++) {
		if (recent->get_item_text(i) == in_type_arg) {
			in_recent = true;
			break;
		}
	}
	score *= in_recent ? 1.0f : 0.9f;

	return score;
}

void CreateDialog::_cleanup() {
	type_info_list.clear();
	favorite_list.clear();
	favorites->clear();
	recent->clear();
	custom_type_parents.clear();
	custom_type_indices.clear();
}

void CreateDialog::_confirmed() {
	String selected_item = get_selected_type_name();
	if (selected_item.is_empty()) {
		return;
	}

	TreeItem *selected = search_options->get_selected();
	if (!selected->get_meta("__instantiable", true)) {
		return;
	}

	{
		Ref<FileAccess> f = FileAccess::open(EditorPaths::get_singleton()->get_project_settings_dir().path_join("create_recent." + base_type), FileAccess::WRITE);
		if (f.is_valid()) {
			f->store_line(selected_item);

			constexpr int RECENT_HISTORY_SIZE = 15;
			for (int i = 0; i < MIN(RECENT_HISTORY_SIZE - 1, recent->get_item_count()); i++) {
				if (recent->get_item_text(i) != selected_item) {
					f->store_line(recent->get_item_text(i));
				}
			}
		}
	}

	// To prevent, emitting an error from the transient window (shader dialog for example) hide this dialog before emitting the "create" signal.
	hide();

	emit_signal(CACHED_NAME("create"));
	_cleanup();
}

void CreateDialog::_reset_filters() {
	if (!types_enabled[TYPE_BUILT_IN]) {
		_type_filter_toggled(TYPE_BUILT_IN, false);
	}
	if (!types_enabled[TYPE_CUSTOM]) {
		_type_filter_toggled(TYPE_CUSTOM, false);
	}
	if (types_enabled[TYPE_EDITOR]) {
		_type_filter_toggled(TYPE_EDITOR, false);
	}
	reset_filters_button->hide();
	_update_search();
}

void CreateDialog::_update_filter_button_state() {
	const bool is_searching = !search_box->get_text().is_empty();
	filters_button->set_disabled(is_searching);
	if (!is_searching) {
		filters_button->get_popup()->set_item_checked(TYPE_BUILT_IN, types_enabled[TYPE_BUILT_IN]);
		filters_button->get_popup()->set_item_checked(TYPE_CUSTOM, types_enabled[TYPE_CUSTOM]);
		filters_button->get_popup()->set_item_checked(TYPE_EDITOR, types_enabled[TYPE_EDITOR]);
	}
	reset_filters_button->set_visible(!is_searching && (!types_enabled[TYPE_BUILT_IN] || !types_enabled[TYPE_CUSTOM] || types_enabled[TYPE_EDITOR]));
}

void CreateDialog::_text_changed(const String &in_newtext) {
	_update_filter_button_state();
	_update_search();
}

void CreateDialog::_sbox_input(const Ref<InputEvent> &in_event) {
	// Redirect navigational key events to the tree.
	Ref<InputEventKey> key = in_event;
	if (key.is_valid()) {
		if (key->is_action_pressed("ui_select", true)) {
			TreeItem *ti = search_options->get_selected();
			if (ti) {
				ti->set_collapsed(!ti->is_collapsed());
			}
			search_box->accept_event();
		}
	}
}

void CreateDialog::_notification(int in_what) {
	switch (in_what) {
		case EditorSettings::NOTIFICATION_EDITOR_SETTINGS_CHANGED: {
			if (!EditorSettings::get_singleton()->check_changed_settings_in_group("docks/scene_tree")) {
				break;
			}

			[[fallthrough]];
		}

		case NOTIFICATION_START: {
			if (is_visible()) {
				_update_search();
			}
		} break;

		case NOTIFICATION_ENTER_STAGE: {
			connect(SCENE_NAME(confirmed), member_callable(this, &CreateDialog::_confirmed));
		} break;

		case NOTIFICATION_EXIT_STAGE: {
			disconnect(SCENE_NAME(confirmed), member_callable(this, &CreateDialog::_confirmed));
		} break;

		case NOTIFICATION_VISIBILITY_CHANGED: {
			if (is_visible()) {
				member_callable((Control *)search_box, &Control::grab_focus).call_deferred(false); // Still not visible.
				search_box->select_all();
			} else {
				EditorSettings::get_singleton()->set_project_metadata("dialog_bounds", "create_new_node", Rect2(get_position(), get_size()));
			}
		} break;

		case NOTIFICATION_TRANSLATION_CHANGED: {
			// Update `EditorHelpBit` in case it contains custom text.
			_update_search();
		} break;

		case NOTIFICATION_THEME_CHANGED: {
			const int icon_width = get_theme_constant(CACHED_NAME("class_icon_size"), EditorStringName(Editor));
			search_options->add_theme_constant_override("icon_max_width", icon_width);
			favorites->add_theme_constant_override("icon_max_width", icon_width);
			recent->set_fixed_icon_size(Size2(icon_width, icon_width));

			favorite->set_button_icon(get_editor_theme_icon(CACHED_NAME("Favorites")));
			reset_filters_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("Reload")));
			filters_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("GuiDropdown")));
		} break;
	}
}

void CreateDialog::select_type(const String &in_type_arg, bool in_center_on_item) {
	if (!search_options_types.has(in_type_arg)) {
		return;
	}

	TreeItem *to_select = search_options_types[in_type_arg];
	to_select->select(0);
	search_options->scroll_to_item(to_select, in_center_on_item);

	help_bit->parse_symbol("class|" + in_type_arg + "|");

	favorite->set_disabled(false);
	favorite->set_pressed(favorite_list.has(in_type_arg));

	if (to_select->get_meta("__instantiable", true)) {
		get_ok_button()->set_disabled(false);
		get_ok_button()->set_tooltip_text(String());
	} else {
		get_ok_button()->set_disabled(true);
		get_ok_button()->set_tooltip_text(TTR("The selected class can't be instantiated."));
	}
}

void CreateDialog::select_base() {
	if (search_options_types.is_empty()) {
		_update_search();
	}
	select_type(base_type, false);
}

String CreateDialog::get_selected_type() {
	TreeItem *selected = search_options->get_selected();

	if (!selected) {
		return String();
	}

	String type = selected->get_text(0).get_slicec(' ', 0);
	if (ClassRegistry::class_exists(type)) {
		return type; // CPP type - from the core or NativeExtensions
	}

	const EditorData::CustomType *custom_type = EditorNode::get_editor_data().get_custom_type_by_name(type);
	if (custom_type != nullptr) {
		return custom_type->script->get_path(); // Types via EditorPlugin::add_custom_type()
	}

	return String(selected->get_meta("_script_path", "")); // Script types
}

String CreateDialog::get_selected_type_name() {
	TreeItem *selected = search_options->get_selected();
	if (!selected) {
		return String();
	}
	return selected->get_text(0).get_slicec(' ', 0);
}

void CreateDialog::set_base_type(const String &in_base) {
	base_type = in_base;
	is_base_type_node = ClassRegistry::is_parent_class(in_base, "Entity");
}

Variant CreateDialog::instantiate_selected() {
	TreeItem *selected = search_options->get_selected();

	if (!selected) {
		return Variant();
	}

	Array meta = selected->get_metadata(0).operator Array();
	RETURN_VALUE_IF(meta.size() != 2, Variant());

	bool is_custom_type = meta[0].operator bool();
	String type_name = meta[1].operator String();
	Variant obj;
	if (is_custom_type) {
		if (ScriptSystem::is_global_class(type_name)) {
			obj = EditorNode::get_editor_data().script_class_instance(type_name);
			Entity *n = Object::cast_to<Entity>(obj);
			if (n) {
				n->set_name(type_name);
			}
		} else {
			obj = EditorNode::get_editor_data().instantiate_custom_type(selected->get_text(0), type_name);
		}
	} else {
		obj = ClassRegistry::instantiate(type_name);
	}
	EditorNode::get_editor_data().instantiate_object_properties(obj);

	return obj;
}

void CreateDialog::_item_selected() {
	select_type(get_selected_type_name(), false);
}

void CreateDialog::_hide_requested() {
	_cancel_pressed(); // From AcceptDialog.
}

void CreateDialog::cancel_pressed() {
	_cleanup();
}

void CreateDialog::_type_filter_toggled(int in_type_arg, bool in_search) {
	filters_button->get_popup()->toggle_item_checked(in_type_arg);
	bool is_checked = filters_button->get_popup()->is_item_checked(in_type_arg);

	switch (in_type_arg) {
		case TYPE_BUILT_IN:
			EditorSettings::get_singleton()->set_project_metadata("create_dialog", "built_in_enabled", is_checked);
			break;
		case TYPE_CUSTOM:
			EditorSettings::get_singleton()->set_project_metadata("create_dialog", "custom_enabled", is_checked);
			break;
		case TYPE_EDITOR:
			EditorSettings::get_singleton()->set_project_metadata("create_dialog", "editor_enabled", is_checked);
			break;
	}
	types_enabled[in_type_arg] = is_checked;

	if (in_search) {
		reset_filters_button->set_visible(!types_enabled[TYPE_BUILT_IN] || !types_enabled[TYPE_CUSTOM] || types_enabled[TYPE_EDITOR]);
		_update_search();
	}
}

void CreateDialog::_favorite_toggled() {
	TreeItem *item = search_options->get_selected();
	if (!item) {
		return;
	}

	String name = get_selected_type_name();

	if (favorite_list.has(name)) {
		favorite_list.erase(name);
		favorite->set_pressed(false);
	} else {
		favorite_list.push_back(name);
		favorite->set_pressed(true);
	}

	_save_and_update_favorite_list();
}

void CreateDialog::_history_selected(int in_idx_arg) {
	search_box->set_text(recent->get_item_text(in_idx_arg));
	favorites->deselect_all();
	_update_search();
}

void CreateDialog::_favorite_selected() {
	TreeItem *item = favorites->get_selected();
	if (!item) {
		return;
	}

	search_box->set_text(item->get_text(0));
	recent->deselect_all();
	_update_search();
}

void CreateDialog::_history_activated(int in_idx_arg) {
	_history_selected(in_idx_arg);
	_confirmed();
}

void CreateDialog::_favorite_activated() {
	_favorite_selected();
	_confirmed();
}

Variant CreateDialog::get_drag_data_fw(const Point2 &in_point, Control *in_from) {
	TreeItem *ti = (in_point == Vector2(Math::INF, Math::INF)) ? favorites->get_selected() : favorites->get_item_at_position(in_point);
	if (ti) {
		Dictionary d;
		d["type"] = "create_favorite_drag";
		d["class"] = ti->get_text(0);

		Button *tb = heap_new(Button);
		tb->set_flat(true);
		tb->set_button_icon(ti->get_icon(0));
		tb->set_text(ti->get_text(0));
		tb->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
		favorites->set_drag_preview(tb);

		return d;
	}

	return Variant();
}

bool CreateDialog::can_drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from) const {
	Dictionary d = in_data_arg;
	if (d.has("type") && String(d["type"]) == "create_favorite_drag") {
		favorites->set_drop_mode_flags(Tree::DROP_MODE_INBETWEEN);
		return true;
	}

	return false;
}

void CreateDialog::drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from) {
	Dictionary d = in_data_arg;

	TreeItem *ti = (in_point == Vector2(Math::INF, Math::INF)) ? favorites->get_selected() : favorites->get_item_at_position(in_point);
	if (!ti) {
		return;
	}

	String drop_at = ti->get_text(0);
	int ds = (in_point == Vector2(Math::INF, Math::INF)) ? favorites->get_drop_section_at_position(favorites->get_item_rect(ti).position) : favorites->get_drop_section_at_position(in_point);

	int drop_idx = favorite_list.find(drop_at);
	if (drop_idx < 0) {
		return;
	}

	String type = d["class"];

	int from_idx = favorite_list.find(type);
	if (from_idx < 0) {
		return;
	}

	if (drop_idx == from_idx) {
		ds = -1; //cause it will be gone
	} else if (drop_idx > from_idx) {
		drop_idx--;
	}

	favorite_list.remove_at(from_idx);

	if (ds < 0) {
		favorite_list.insert(drop_idx, type);
	} else {
		if (drop_idx >= favorite_list.size() - 1) {
			favorite_list.push_back(type);
		} else {
			favorite_list.insert(drop_idx + 1, type);
		}
	}

	_save_and_update_favorite_list();
}

void CreateDialog::_save_and_update_favorite_list() {
	favorites->clear();
	TreeItem *root = favorites->create_item();

	{
		Ref<FileAccess> f = FileAccess::open(EditorPaths::get_singleton()->get_project_settings_dir().path_join("favorites." + base_type), FileAccess::WRITE);
		if (f.is_valid()) {
			for (const String &name : favorite_list) {
				if (!EditorNode::get_editor_data().is_type_recognized(name)) {
					continue;
				}
				f->store_line(name);

				if (_is_class_disabled_by_feature_profile(name)) {
					continue;
				}

				TreeItem *ti = favorites->create_item(root);
				ti->set_text(0, name);
				ti->set_icon(0, EditorNode::get_singleton()->get_class_icon(name));
			}
		}
	}

	emit_signal(CACHED_NAME("favorites_updated"));
}

void CreateDialog::_load_favorites_and_history() {
	String dir = EditorPaths::get_singleton()->get_project_settings_dir();
	Ref<FileAccess> f = FileAccess::open(dir.path_join("create_recent." + base_type), FileAccess::READ);
	if (f.is_valid()) {
		while (!f->eof_reached()) {
			String name = f->get_line().strip_edges();

			if (EditorNode::get_editor_data().is_type_recognized(name) && !_is_class_disabled_by_feature_profile(name)) {
				recent->add_item(name, EditorNode::get_singleton()->get_class_icon(name));
			}
		}
	}

	f = FileAccess::open(dir.path_join("favorites." + base_type), FileAccess::READ);
	if (f.is_valid()) {
		while (!f->eof_reached()) {
			String name = f->get_line().strip_edges();

			if (!name.is_empty()) {
				favorite_list.push_back(name);
			}
		}
	}
}

void CreateDialog::register_members() {
	ADD_SIGNAL(MethodInfo("create"));
	ADD_SIGNAL(MethodInfo("favorites_updated"));
}

CreateDialog::CreateDialog() {
	base_type = "Object";
	preferred_search_result_type = "";

	type_blacklist.insert("MissingNode");
	type_blacklist.insert("MissingResource");

	HSplitContainer *hsc = heap_new(HSplitContainer);
	add_child(hsc);

	VSplitContainer *vsc = heap_new(VSplitContainer);
	hsc->add_child(vsc);

	VSplitContainer *vsc_right = heap_new(VSplitContainer);
	hsc->add_child(vsc_right);

	VBoxContainer *fav_vb = heap_new(VBoxContainer);
	fav_vb->set_custom_minimum_size(Size2(150, 100) * EDSCALE);
	fav_vb->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	vsc->add_child(fav_vb);

	favorites = heap_new(Tree);
	favorites->set_accessibility_name(TTRC("Favorites:"));
	favorites->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	favorites->set_hide_root(true);
	favorites->set_hide_folding(true);
	favorites->set_allow_reselect(true);
	favorites->connect("cell_selected", member_callable(this, &CreateDialog::_favorite_selected));
	favorites->connect("item_activated", member_callable(this, &CreateDialog::_favorite_activated));
	favorites->add_theme_constant_override("draw_guides", 1);
	favorites->add_theme_constant_override("h_separation", 0);
	favorites->set_theme_type_variation("TreeSecondary");
	SET_DRAG_FORWARDING_GCD(favorites, CreateDialog);
	fav_vb->add_margin_child(TTR("Favorites:"), favorites, true);

	VBoxContainer *rec_vb = heap_new(VBoxContainer);
	vsc->add_child(rec_vb);
	rec_vb->set_custom_minimum_size(Size2(150, 100) * EDSCALE);
	rec_vb->set_v_size_flags(Control::SIZE_EXPAND_FILL);

	recent = heap_new(ItemList);
	recent->set_accessibility_name(TTRC("Recent:"));
	recent->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	rec_vb->add_margin_child(TTR("Recent:"), recent, true);
	recent->set_allow_reselect(true);
	recent->connect(SCENE_NAME(item_selected), member_callable(this, &CreateDialog::_history_selected));
	recent->connect("item_activated", member_callable(this, &CreateDialog::_history_activated));
	recent->add_theme_constant_override("draw_guides", 1);
	recent->set_theme_type_variation("ItemListSecondary");

	VBoxContainer *vbc = heap_new(VBoxContainer);
	vbc->set_custom_minimum_size(Size2(300, 0) * EDSCALE);
	vbc->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	vbc->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	vsc_right->add_child(vbc);

	search_box = heap_new(FilterLineEdit);
	search_box->set_accessibility_name(TTRC("Search"));
	search_box->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	search_box->connect(SCENE_NAME(text_changed), member_callable(this, &CreateDialog::_text_changed));

	HBoxContainer *search_hb = heap_new(HBoxContainer);
	search_hb->add_child(search_box);

	favorite = heap_new(Button);
	favorite->set_toggle_mode(true);
	favorite->set_tooltip_text(TTR("(Un)favorite selected item."));
	favorite->connect(SCENE_NAME(pressed), member_callable(this, &CreateDialog::_favorite_toggled));
	search_hb->add_child(favorite);
	vbc->add_margin_child(TTR("Search:"), search_hb);

	HBoxContainer *matches_hb = heap_new(HBoxContainer);
	vbc->add_child(matches_hb);

	Label *matches_label = heap_new(Label(TTRC("Matches:")));
	matches_label->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	matches_label->set_theme_type_variation("HeaderSmall");
	matches_hb->add_child(matches_label);

	reset_filters_button = heap_new(Button);
	reset_filters_button->set_tooltip_text(TTRC("Reset filters."));
	reset_filters_button->set_theme_type_variation(SCENE_NAME(FlatButton));
	reset_filters_button->set_h_size_flags(Control::SIZE_SHRINK_END);
	matches_hb->add_child(reset_filters_button);
	reset_filters_button->connect(SCENE_NAME(pressed), member_callable(this, &CreateDialog::_reset_filters));

	filters_button = heap_new(MenuButton);
	filters_button->set_flat(false);
	filters_button->set_icon_alignment(HORIZONTAL_ALIGNMENT_RIGHT);
	filters_button->set_theme_type_variation("FlatMenuButton");
	filters_button->set_text(TTRC("Filters"));
	filters_button->set_h_size_flags(Control::SIZE_SHRINK_END);
	matches_hb->add_child(filters_button);

	PopupMenu *filter_popup = filters_button->get_popup();
	filter_popup->add_check_item(TTRC("Show Built-in"), TYPE_BUILT_IN);
	filter_popup->add_check_item(TTRC("Show Custom"), TYPE_CUSTOM);
	filter_popup->add_check_item(TTRC("Show Editor"), TYPE_EDITOR);
	filter_popup->set_hide_on_checkable_item_selection(false);
	filter_popup->connect(SCENE_NAME(id_pressed), member_callable(this, &CreateDialog::_type_filter_toggled).bind(true));

	search_options = heap_new(Tree);
	search_box->set_forward_control(search_options);
	search_options->set_scroll_hint_mode(Tree::SCROLL_HINT_MODE_TOP);
	search_options->set_accessibility_name(TTRC("Matches:"));
	search_options->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	search_options->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	search_options->set_theme_type_variation("TreeSecondary");
	vbc->add_child(search_options);
	search_options->connect("item_activated", member_callable(this, &CreateDialog::_confirmed));
	search_options->connect("cell_selected", member_callable(this, &CreateDialog::_item_selected));
	search_options->connect("button_clicked", member_callable(this, &CreateDialog::_script_button_clicked));

	help_bit = heap_new(EditorHelpBit);
	help_bit->set_accessibility_name(TTRC("Description:"));
	help_bit->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	help_bit->set_content_height_limits(80 * EDSCALE, 80 * EDSCALE);
	help_bit->connect("request_hide", member_callable(this, &CreateDialog::_hide_requested));

	VBoxContainer *vbc_desc = heap_new(VBoxContainer);
	vbc_desc->set_custom_minimum_size(Size2(300, 0) * EDSCALE);
	vbc_desc->add_margin_child(TTR("Description:"), help_bit, true);

	vsc_right->add_child(vbc_desc);

	register_text_enter(search_box);
	set_hide_on_ok(false);
	set_clamp_to_embedder(true);
}
