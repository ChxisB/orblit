/**************************************************************************/
/*  editor_inspector.cpp                                                  */

#include "editor_inspector.h"

#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "editor/docks/inspector_dock.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/inspector/editor_properties.h"
#include "editor/inspector/multi_entity_edit.h"
#include "editor/settings/editor_feature_profile.h"
#include "editor/settings/editor_settings.h"
#include "scene/stage/stage.h"
#include "scene/ui/panel_container.h"
#include "scene/ui/separator.h"

namespace {

template <typename Visitor>
void visit_editors(const HashMap<StringName, List<EditorProperty *>> &in_map, Visitor in_visitor) {
	for (const KeyValue<StringName, List<EditorProperty *>> &entry : in_map) {
		for (EditorProperty *editor : entry.value) {
			in_visitor(editor);
		}
	}
}

void refresh_property(EditorProperty *in_editor) {
	in_editor->update_property();
	in_editor->update_editor_property_status();
	in_editor->update_cache();
}

void free_children(Entity *in_parent) {
	while (in_parent->get_child_count()) {
		heap_delete(in_parent->get_child(0));
	}
}

void hide_and_free_children(Control *in_box) {
	in_box->hide();
	free_children(in_box);
}

VBoxContainer *make_vbox(const StringName &in_variation) {
	VBoxContainer *box = heap_new(VBoxContainer);
	box->set_theme_type_variation(in_variation);
	return box;
}

float get_auto_refresh_interval() {
	return float(GET_EDITOR_SETTING("docks/property_editor/auto_refresh_interval"));
}

int find_plugin_index(const Ref<EditorInspectorPlugin> *in_plugins, int in_count, const Ref<EditorInspectorPlugin> &in_plugin) {
	for (int i = 0; i < in_count; i++) {
		if (in_plugins[i] == in_plugin) {
			return i;
		}
	}
	return -1;
}

} // namespace

EditorInspector::EditorInspector() {
	base_vbox = make_vbox(CACHED_NAME("EditorInspectorContainer"));
	base_vbox->set_h_size_flags(SIZE_EXPAND_FILL);
	add_child(base_vbox);

	begin_vbox = make_vbox(CACHED_NAME("EditorInspectorContainer"));
	base_vbox->add_child(begin_vbox);
	begin_vbox->hide();

	favorites_section = make_vbox(CACHED_NAME("EditorInspectorContainer"));
	base_vbox->add_child(favorites_section);
	favorites_section->hide();

	favorites_category = heap_new(EditorInspectorCategory);
	favorites_category->set_as_favorite();
	favorites_category->connect("unfavorite_all", member_callable(this, &EditorInspector::_clear_current_favorites));
	VBoxContainer *favorites_rows = _add_card(favorites_section, favorites_category);

	favorites_vbox = make_vbox(CACHED_NAME("EditorPropertyContainer"));
	favorites_rows->add_child(favorites_vbox);
	favorites_vbox->hide();

	favorites_groups_vbox = make_vbox(CACHED_NAME("EditorInspectorContainer"));
	favorites_rows->add_child(favorites_groups_vbox);
	favorites_groups_vbox->hide();

	favorites_separator = heap_new(HSeparator);
	favorites_section->add_child(favorites_separator);
	favorites_separator->hide();

	main_vbox = make_vbox(CACHED_NAME("EditorInspectorContainer"));
	base_vbox->add_child(main_vbox);

	changing = 0;
	search_box = nullptr;
	property_focusable = -1;
	update_scroll_request = -1;
	_prop_edited = "property_edited";

	set_horizontal_scroll_mode(SCROLL_MODE_DISABLED);
	set_follow_focus(true);
	set_draw_focus_border(true);
	set_scroll_on_drag_hover(true);
	set_frame_enabled(false);
	set_focus_mode(FocusMode::FOCUS_ALL);
	get_v_scroll_bar()->connect(SCENE_NAME(value_changed), member_callable(this, &EditorInspector::_vscroll_changed));

	// The class is also created by the doc generator, before the editor settings exist.
	refresh_countdown = EditorSettings::get_singleton() ? get_auto_refresh_interval() : 0.33;

	ED_SHORTCUT("property_editor/copy_value", TTRC("Copy Value"), KeyModifierMask::CMD_OR_CTRL | Key::C);
	ED_SHORTCUT("property_editor/paste_value", TTRC("Paste Value"), KeyModifierMask::CMD_OR_CTRL | Key::V);
	ED_SHORTCUT("property_editor/copy_property_path", TTRC("Copy Property Path"), KeyModifierMask::CMD_OR_CTRL | KeyModifierMask::SHIFT | Key::C);

	// `use_settings_name_style` is true by default, so the name style follows the settings.
	set_property_name_style(EditorPropertyNameProcessor::get_singleton()->get_settings_style());
}

void EditorInspector::register_members() {
	ClassRegistry::bind_method(D_METHOD("edit", "object"), &EditorInspector::edit);
	ClassRegistry::bind_method("_edit_request_change", &EditorInspector::_edit_request_change);
	ClassRegistry::bind_method("get_selected_path", &EditorInspector::get_selected_path);
	ClassRegistry::bind_method("get_edited_object", &EditorInspector::get_edited_object);
	ClassRegistry::bind_method("collapse_all_folding", &EditorInspector::collapse_all_folding);
	ClassRegistry::bind_method("expand_all_folding", &EditorInspector::expand_all_folding);
	ClassRegistry::bind_method("expand_revertable", &EditorInspector::expand_revertable);

	ClassRegistry::bind_static_method("EditorInspector", D_METHOD("instantiate_property_editor", "object", "type", "path", "hint", "hint_text", "usage", "wide"), &EditorInspector::instantiate_property_editor, DEFVAL(false));
	ClassRegistry::bind_static_method("EditorInspector", D_METHOD("create_default_inspector", "filter_line_edit"), &EditorInspector::create_default_inspector, DEFVAL(Variant()));

	ClassRegistry::bind_static_method("EditorInspector", D_METHOD("set_property_clipboard", "value"), &EditorInspector::set_property_clipboard_property_value);
	ClassRegistry::bind_static_method("EditorInspector", "get_property_clipboard", &EditorInspector::get_property_clipboard_property_value);

	const PropertyInfo property_arg(Variant::STRING, "property");
	ADD_SIGNAL(MethodInfo("property_selected", property_arg));
	ADD_SIGNAL(MethodInfo("property_keyed", property_arg, PropertyInfo(Variant::NIL, "value", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NIL_IS_VARIANT), PropertyInfo(Variant::BOOL, "advance")));
	ADD_SIGNAL(MethodInfo("property_deleted", property_arg));
	ADD_SIGNAL(MethodInfo("resource_selected", PropertyInfo(Variant::OBJECT, "resource", PROPERTY_HINT_RESOURCE_TYPE, Resource::get_static_class_name()), PropertyInfo(Variant::STRING, "path")));
	ADD_SIGNAL(MethodInfo("object_id_selected", PropertyInfo(Variant::INT, "id")));
	ADD_SIGNAL(MethodInfo("property_edited", property_arg));
	// Only a change the user made here. Undo and redo emit property_edited alone.
	ADD_SIGNAL(MethodInfo("property_user_edited", property_arg));
	ADD_SIGNAL(MethodInfo("property_toggled", property_arg, PropertyInfo(Variant::BOOL, "checked")));
	ADD_SIGNAL(MethodInfo("edited_object_changed"));
	ADD_SIGNAL(MethodInfo("restart_requested"));
}

void EditorInspectorActionButton::_notification(int in_what) {
	if (in_what == NOTIFICATION_THEME_CHANGED) {
		set_button_icon(get_editor_theme_icon(icon_name));
	}
}

EditorInspectorActionButton::EditorInspectorActionButton(const String &in_text, const StringName &in_icon_name) {
	icon_name = in_icon_name;
	set_text(in_text);
	set_theme_type_variation(CACHED_NAME("InspectorActionButton"));
	set_h_size_flags(SIZE_SHRINK_CENTER);
}

// A card holds one head and the rows under it. Returns where the rows go.
VBoxContainer *EditorInspector::_add_card(VBoxContainer *in_parent, EditorInspectorCategory *in_head) {
	PanelContainer *card = heap_new(PanelContainer);
	card->set_theme_type_variation(in_head->color_level == -1 ? CACHED_NAME("EditorInspectorCard") : CACHED_NAME("EditorInspectorSubCard"));
	in_parent->add_child(card);

	VBoxContainer *column = make_vbox(CACHED_NAME("EditorPropertyContainer"));
	card->add_child(column);
	column->add_child(in_head);

	VBoxContainer *rows = make_vbox(CACHED_NAME("EditorPropertyContainer"));
	column->add_child(rows);
	return rows;
}

void EditorInspector::_refresh_theme_caches() {
	theme_cache.prop_subsection = get_theme_color(CACHED_NAME("prop_subsection"), EditorStringName(Editor));

	initialize_section_theme(section_theme_cache, this);
	initialize_category_theme(category_theme_cache, this);
	initialize_property_theme(property_theme_cache, this);
}

void EditorInspector::_on_start() {
	if (EditorFeatureProfileManager::get_singleton()) {
		EditorFeatureProfileManager::get_singleton()->connect("current_feature_profile_changed", member_callable(this, &EditorInspector::_feature_profile_changed));
	}
	set_frame_enabled(is_visible_in_stage());
	if (!is_sub_inspector()) {
		get_stage()->connect("entity_removed", member_callable(this, &EditorInspector::_node_removed));
	}
}

void EditorInspector::_advance_refresh_countdown() {
	if (update_tree_pending) {
		refresh_countdown = get_auto_refresh_interval();
		return;
	}
	if (refresh_countdown <= 0) {
		return;
	}

	refresh_countdown -= get_frame_delta();
	if (refresh_countdown > 0) {
		return;
	}
	visit_editors(editor_property_map, [](EditorProperty *in_editor) {
		if (in_editor && !in_editor->is_cache_valid()) {
			refresh_property(in_editor);
		}
	});
	for (EditorInspectorSection *section : sections) {
		section->update_property();
	}
	refresh_countdown = get_auto_refresh_interval();
}

void EditorInspector::_refresh_pending_editors() {
	for (const StringName &name : pending) {
		HashMap<StringName, List<EditorProperty *>>::Iterator found = editor_property_map.find(name);
		if (!found) {
			continue;
		}
		for (EditorProperty *editor : found->value) {
			refresh_property(editor);
		}
	}
	for (EditorInspectorSection *section : sections) {
		section->update_property();
	}
}

void EditorInspector::_on_frame() {
	if (update_scroll_request >= 0) {
		member_callable((Range *)get_v_scroll_bar(), &Range::set_value).call_deferred(update_scroll_request);
		update_scroll_request = -1;
	}
	_advance_refresh_countdown();

	changing++;
	if (update_tree_pending) {
		update_tree();
		update_tree_pending = false;
	} else {
		_refresh_pending_editors();
	}
	pending.clear();
	changing--;
}

void EditorInspector::_on_settings_changed() {
	EditorSettings *settings = EditorSettings::get_singleton();
	if (use_settings_name_style && settings->check_changed_settings_in_group("interface/editor/localization/localize_settings")) {
		const EditorPropertyNameProcessor::Style style = EditorPropertyNameProcessor::get_settings_style();
		if (property_name_style != style) {
			property_name_style = style;
			update_tree_pending = true;
		}
	}
	if (settings->check_changed_settings_in_group("interface/inspector")) {
		update_tree_pending = true;
	}
}

void EditorInspector::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_TRANSLATION_CHANGED:
			update_tree_pending = true;
			break;
		case NOTIFICATION_THEME_CHANGED:
			if (!updating_theme) {
				_refresh_theme_caches();
			}
			break;
		case NOTIFICATION_START:
			_on_start();
			break;
		case NOTIFICATION_PREDELETE:
			if (!is_sub_inspector() && is_inside_stage()) {
				get_stage()->disconnect("entity_removed", member_callable(this, &EditorInspector::_node_removed));
			}
			edit(nullptr);
			break;
		case NOTIFICATION_VISIBILITY_CHANGED:
			set_frame_enabled(is_visible_in_stage());
			break;
		case NOTIFICATION_FRAME:
			_on_frame();
			break;
		case EditorSettings::NOTIFICATION_EDITOR_SETTINGS_CHANGED:
			_on_settings_changed();
			break;
	}
}

Ref<EditorInspectorPlugin> EditorInspector::inspector_plugins[MAX_PLUGINS];
int EditorInspector::inspector_plugin_count = 0;

void EditorInspector::add_inspector_plugin(const Ref<EditorInspectorPlugin> &in_plugin) {
	RETURN_IF(inspector_plugin_count == MAX_PLUGINS);

	if (find_plugin_index(inspector_plugins, inspector_plugin_count, in_plugin) < 0) {
		inspector_plugins[inspector_plugin_count++] = in_plugin;
	}
}

void EditorInspector::remove_inspector_plugin(const Ref<EditorInspectorPlugin> &in_plugin) {
	const int index = find_plugin_index(inspector_plugins, inspector_plugin_count, in_plugin);
	RETURN_IF_MSG(index < 0, "Trying to remove nonexistent inspector plugin.");

	for (int i = index + 1; i < inspector_plugin_count; i++) {
		inspector_plugins[i - 1] = inspector_plugins[i];
	}
	inspector_plugins[--inspector_plugin_count].unref();
}

void EditorInspector::cleanup_plugins() {
	int i = 0;
	while (i < inspector_plugin_count) {
		inspector_plugins[i++].unref();
	}
	inspector_plugin_count = 0;
}

EditorProperty *EditorInspector::instantiate_property_editor(Object *in_object, const Variant::Type in_type_arg, const String &in_path, PropertyHint in_hint, const String &in_hint_text, const uint32_t in_usage, const bool in_wide) {
	for (int i = inspector_plugin_count - 1; i >= 0; i--) {
		Ref<EditorInspectorPlugin> plugin = inspector_plugins[i];
		if (!plugin->can_handle(in_object)) {
			continue;
		}

		plugin->parse_property(in_object, in_type_arg, in_path, in_hint, in_hint_text, in_usage, in_wide);
		if (plugin->added_editors.is_empty()) {
			continue;
		}

		// Only the first added editor is kept.
		List<EditorInspectorPlugin::AddedEditor>::Element *first = plugin->added_editors.front();
		for (List<EditorInspectorPlugin::AddedEditor>::Element *extra = first->next(); extra; extra = extra->next()) {
			heap_delete(extra->get().property_editor);
		}

		EditorProperty *editor = Object::cast_to<EditorProperty>(first->get().property_editor);
		if (!editor) {
			heap_delete(first->get().property_editor);
		}
		plugin->added_editors.clear();
		if (editor) {
			return editor;
		}
	}
	return nullptr;
}

EditorInspector *EditorInspector::create_default_inspector(LineEdit *in_filter_line_edit) {
	EditorInspector *inspector = heap_new(EditorInspector);
	inspector->set_use_folding(!bool(GET_EDITOR_SETTING("interface/inspector/disable_folding")));
	inspector->set_scroll_hint_mode(ScrollContainer::SCROLL_HINT_MODE_TOP_AND_LEFT);
	inspector->set_autoclear(true);
	inspector->set_hide_script(false);
	inspector->set_hide_metadata(false);
	inspector->set_use_doc_hints(true);
	inspector->set_show_categories(true, true);
	inspector->set_use_settings_name_style(false);
	inspector->set_property_name_style(EditorPropertyNameProcessor::get_default_inspector_style());

	if (in_filter_line_edit) {
		inspector->register_text_enter(in_filter_line_edit);
		inspector->set_use_filter(true);
	}
	return inspector;
}

bool EditorInspector::is_main_editor_inspector() const {
	InspectorDock *dock = InspectorDock::get_singleton();
	return dock && InspectorDock::get_inspector_singleton() == this;
}

EditorInspector *EditorInspector::_get_control_parent_inspector(Control *in_control) {
	for (Control *current = in_control; current; current = current->get_parent_control()) {
		EditorInspector *inspector = Object::cast_to<EditorInspector>(current);
		if (inspector) {
			return inspector;
		}
	}
	return nullptr;
}

void EditorInspector::_populate_property_map(EditorProperty *in_ep, const PropertyInfo &in_property_info, const EditorInspectorPlugin::AddedEditor &in_editor_arg, const Vector<String> &in_properties, const String &in_property_label_string) {
	if (in_properties.is_empty()) {
		return;
	}

	if (in_properties.size() == 1) {
		// Since it's one, associate:
		in_ep->property = in_properties[0];
		in_ep->property_path = property_prefix + in_properties[0];
		in_ep->property_usage = in_property_info.usage;
	}
	// Without an explicit label the existing one is used.
	in_ep->set_label(in_editor_arg.label.is_empty() ? in_property_label_string : in_editor_arg.label);

	for (const String &prop : in_properties) {
		editor_property_map[prop].push_back(in_ep);
	}
}

void EditorInspector::_apply_property_editor_flags(EditorProperty *in_ep, bool in_sub_inspector_use_filter, bool in_disable_favorite, bool in_property_read_only, bool in_all_read_only, bool in_checkable, bool in_checked, bool in_draw_warning, bool in_deletable) {
	EditorPropertyResource *resource_editor = Object::cast_to<EditorPropertyResource>(in_ep);
	if (resource_editor && in_sub_inspector_use_filter) {
		resource_editor->set_use_filter(true);
	}

	in_ep->set_deletable(in_deletable);
	in_ep->set_draw_warning(in_draw_warning);
	in_ep->set_use_folding(use_folding);
	in_ep->set_favoritable(can_favorite && !in_disable_favorite && !in_ep->is_deletable());
	in_ep->set_checkable(in_checkable);
	in_ep->set_checked(in_checked);
	in_ep->set_keying(keying);
	in_ep->set_read_only(in_property_read_only || in_all_read_only);
}

void EditorInspector::_connect_property_editor_signals(EditorProperty *in_ep, bool in_update_all) {
	in_ep->connect("property_changed", member_callable(this, &EditorInspector::_property_changed).bind(in_update_all));
	in_ep->connect("property_keyed", member_callable(this, &EditorInspector::_property_keyed));
	in_ep->connect("property_deleted", member_callable(this, &EditorInspector::_property_deleted), CONNECT_DEFERRED);
	in_ep->connect("property_keyed_with_value", member_callable(this, &EditorInspector::_property_keyed_with_value));
	in_ep->connect("property_favorited", member_callable(this, &EditorInspector::_set_property_favorited), CONNECT_DEFERRED);
	in_ep->connect("property_checked", member_callable(this, &EditorInspector::_property_checked));
	in_ep->connect("property_pinned", member_callable(this, &EditorInspector::_property_pinned));
	in_ep->connect("selected", member_callable(this, &EditorInspector::_property_selected));
	in_ep->connect("multiple_properties_changed", member_callable(this, &EditorInspector::_multiple_properties_changed));
	in_ep->connect("resource_selected", member_callable(get_root_inspector(), &EditorInspector::_resource_selected), CONNECT_DEFERRED);
	in_ep->connect("object_id_selected", member_callable(this, &EditorInspector::_object_id_selected), CONNECT_DEFERRED);
}

void EditorInspector::_apply_property_editor_doc(EditorProperty *in_ep, const PropertyInfo &in_property_info, const String &in_doc_tooltip_text, const String &in_doc_path) {
	in_ep->set_tooltip_text(in_doc_tooltip_text);
	in_ep->has_doc_tooltip = use_doc_hints;
	in_ep->set_doc_path(in_doc_path);
	in_ep->set_internal(in_property_info.usage & PROPERTY_USAGE_INTERNAL);
}

void EditorInspector::_search_and_connect_sections(EditorProperty *in_ep, Entity *in_section_search) {
	Entity *current = in_section_search;
	while (current) {
		EditorInspectorSection *section = Object::cast_to<EditorInspectorSection>(current);
		if (section) {
			in_ep->connect("property_can_revert_changed", member_callable(section, &EditorInspectorSection::property_can_revert_changed));
		}
		current = current->get_parent();
		// Sub-resource inspectors are skipped.
		if (Object::cast_to<EditorInspector>(current)) {
			break;
		}
	}
}

void EditorInspector::_update_property_editor(EditorProperty *in_ep) {
	in_ep->update_property();
	in_ep->_update_flags();
	in_ep->update_editor_property_status();
	in_ep->update_cache();
}

void EditorInspector::_attach_added_editor(EditorProperty *in_ep, const EditorInspectorPlugin::AddedEditor &in_added, Object *in_object, EditorInspectorSection *in_section) {
	in_ep->object = in_object;
	_connect_property_editor_signals(in_ep, true);

	if (in_added.properties.size() == 1) {
		in_ep->property = in_added.properties[0];
		in_ep->property_path = property_prefix + in_added.properties[0];
		in_ep->property_usage = 0;
	}
	if (!in_added.properties.is_empty() && !in_added.label.is_empty()) {
		in_ep->set_label(in_added.label);
	}
	for (const String &prop : in_added.properties) {
		editor_property_map[prop].push_back(in_ep);
	}

	_search_and_connect_sections(in_ep, in_section);

	in_ep->set_read_only(read_only);
	in_ep->update_property();
	in_ep->_update_flags();
	in_ep->update_editor_property_status();
	in_ep->set_deletable(deletable_properties);
	in_ep->update_cache();
}

void EditorInspector::_parse_added_editors(VBoxContainer *in_current_vbox, EditorInspectorSection *in_section, Ref<EditorInspectorPlugin> in_plugin) {
	Object *object = ObjectRegistry::get_instance(edited_object_id);
	for (const EditorInspectorPlugin::AddedEditor &added : in_plugin->added_editors) {
		EditorProperty *editor = Object::cast_to<EditorProperty>(added.property_editor);
		const bool favorite = editor && !added.properties.is_empty() && current_favorites.has(added.properties[0]);
		if (favorite) {
			editor->favorited = true;
		}
		(favorite ? favorites_vbox : in_current_vbox)->add_child(added.property_editor);

		if (editor) {
			_attach_added_editor(editor, added, object, in_section);
		}
	}
	in_plugin->added_editors.clear();
}

bool EditorInspector::_is_property_disabled_by_feature_profile(const StringName &in_property) {
	EditorFeatureProfileManager *manager = EditorFeatureProfileManager::get_singleton();
	Ref<EditorFeatureProfile> profile = manager ? manager->get_current_profile() : Ref<EditorFeatureProfile>();
	if (profile.is_null()) {
		return false;
	}

	Object *object = ObjectRegistry::get_instance(edited_object_id);
	for (StringName current = object->get_class(); current != StringName(); current = ClassRegistry::get_parent_class(current)) {
		// The properties of a disabled class are hidden as well.
		if (profile->is_class_property_disabled(current, in_property) || profile->is_class_disabled(current)) {
			return true;
		}
	}
	return false;
}

void EditorInspector::_add_section_in_tree(EditorInspectorSection *in_section, VBoxContainer *in_current_vbox) {
	// Place adjacent sections in their own vbox with a theme-specific separation.
	VBoxContainer *container = nullptr;
	if (in_current_vbox->get_child_count() > 0) {
		Entity *last_child = in_current_vbox->get_child(-1);
		container = Object::cast_to<VBoxContainer>(last_child);
	}
	if (!container) {
		container = make_vbox(CACHED_NAME("EditorSectionContainer"));
		in_current_vbox->add_child(container);
	}
	container->add_child(in_section);
}

void EditorInspector::update_property(const String &in_prop) {
	HashMap<StringName, List<EditorProperty *>>::Iterator found = editor_property_map.find(in_prop);
	if (!found) {
		return;
	}

	for (EditorProperty *editor : found->value) {
		refresh_property(editor);
	}
	for (EditorInspectorSection *section : sections) {
		if (section->is_checkable()) {
			section->_property_edited(in_prop);
		}
	}
}

void EditorInspector::update_properties_recursive() {
	visit_editors(editor_property_map, [](EditorProperty *in_editor) { in_editor->update_properties_recursive(); });
}

void EditorInspector::cleanup_object() {
	const bool freed = edited_object_id.is_valid() && !ObjectRegistry::get_instance(edited_object_id);
	if (freed) {
		_clear();
	}
}

void EditorInspector::_clear(bool in_hide_plugins) {
	hide_and_free_children(begin_vbox);

	favorites_section->hide();
	hide_and_free_children(favorites_vbox);
	hide_and_free_children(favorites_groups_vbox);
	free_children(main_vbox);

	editor_property_map.clear();
	sections.clear();
	cards.clear();
	pending.clear();
	restart_request_props.clear();
	property_selected = StringName();
	property_focusable = -1;

	if (in_hide_plugins && is_main_editor_inspector()) {
		EditorNode::get_singleton()->hide_unused_editors(this);
	}
}

void EditorInspector::_begin_editing(Object *in_object) {
	// A saved scroll position is restored after the full size is known.
	update_scroll_request = scroll_cache.has(edited_object_id) ? scroll_cache[edited_object_id] : 0;
	in_object->connect(CoreStringName(property_list_changed), member_callable(this, &EditorInspector::_changed_callback));

	can_favorite = Object::cast_to<Entity>(in_object) || Object::cast_to<Resource>(in_object) || Object::cast_to<MultiEntityEdit>(in_object);
	_update_current_favorites();

	update_tree();
}

void EditorInspector::edit(Object *in_object) {
	Object *previous = ObjectRegistry::get_instance(edited_object_id);
	if (previous == in_object) {
		return;
	}

	// Some plugins need to know the next edited object while the inspector is cleared.
	next_object = in_object;
	if (previous) {
		previous->disconnect(CoreStringName(property_list_changed), member_callable(this, &EditorInspector::_changed_callback));
		_clear();
	}
	per_array_page.clear();

	edited_object_id = in_object ? in_object->get_instance_id() : ObjectID();
	if (in_object) {
		_begin_editing(in_object);
	}

	// Kept until the end so it works with both main and sub inspectors.
	next_object = nullptr;
	emit_signal(CACHED_NAME("edited_object_changed"));
}

void EditorInspector::_changed_callback() {
	// Called when a property change is announced through notify_property_list_changed().
	Object *object = ObjectRegistry::get_instance(edited_object_id);
	if (object) {
		_update_current_favorites();
		_edit_request_change(object, String());
	}
}

void EditorInspector::_edit_request_change(Object *in_object, const String &in_property) {
	// Undo and redo can touch an object that is not being edited, which is ignored.
	if (ObjectRegistry::get_instance(edited_object_id) != in_object || changing) {
		return;
	}

	if (in_property.is_empty()) {
		update_tree_pending = true;
	} else {
		pending.insert(in_property);
	}
}

void EditorInspector::_keying_changed() {
	visit_editors(editor_property_map, [this](EditorProperty *in_editor) {
		if (in_editor) {
			in_editor->set_keying(keying);
		}
	});
	for (EditorInspectorSection *section : sections) {
		section->set_keying(keying);
	}
}

void EditorInspector::set_keying(bool in_active) {
	if (keying != in_active) {
		keying = in_active;
		_keying_changed();
	}
}

void EditorInspector::set_read_only(bool in_read_only) {
	if (read_only != in_read_only) {
		read_only = in_read_only;
		update_tree();
	}
}

void EditorInspector::set_use_folding(bool in_use_folding, bool in_update_tree) {
	use_folding = in_use_folding;
	if (in_update_tree) {
		update_tree();
	}
}

void EditorInspector::collapse_all_folding() {
	for (EditorInspectorSection *section : sections) {
		section->fold();
	}
	visit_editors(editor_property_map, [](EditorProperty *in_editor) { in_editor->collapse_all_folding(); });
}

void EditorInspector::expand_all_folding() {
	for (EditorInspectorCategory *card : cards) {
		card->set_folded(false);
	}
	for (EditorInspectorSection *section : sections) {
		section->unfold();
	}
	visit_editors(editor_property_map, [](EditorProperty *in_editor) { in_editor->expand_all_folding(); });
}

void EditorInspector::expand_revertable() {
	for (EditorInspectorCategory *card : cards) {
		if (card->get_changed_count() > 0) {
			card->set_folded(false);
		}
	}

	HashSet<EditorInspectorSection *> current;
	for (EditorInspectorSection *section : sections) {
		if (section->has_revertable_properties()) {
			current.insert(section);
		}
	}

	// Climb up the hierarchy one level at a time.
	while (!current.is_empty()) {
		HashSet<EditorInspectorSection *> parents;
		for (EditorInspectorSection *section : current) {
			section->unfold();
			for (Entity *node = section->get_parent(); node && !Object::cast_to<EditorInspector>(node); node = node->get_parent()) {
				EditorInspectorSection *ancestor = Object::cast_to<EditorInspectorSection>(node);
				if (ancestor && !current.has(ancestor)) {
					parents.insert(ancestor);
				}
			}
		}
		current = parents;
	}

	visit_editors(editor_property_map, [](EditorProperty *in_editor) { in_editor->expand_revertable(); });
}

void EditorInspector::_property_selected(const String &in_path, int in_focusable) {
	property_selected = in_path;
	property_focusable = in_focusable;

	// Deselect the others.
	for (const KeyValue<StringName, List<EditorProperty *>> &entry : editor_property_map) {
		if (entry.key == property_selected) {
			continue;
		}
		for (EditorProperty *editor : entry.value) {
			if (editor->is_selected()) {
				editor->deselect();
			}
		}
	}

	emit_signal(CACHED_NAME("property_selected"), in_path);
}

void EditorInspector::_object_id_selected(const String &in_path, ObjectID in_id_arg) {
	emit_signal(CACHED_NAME("object_id_selected"), in_id_arg);
}

void EditorInspector::_resource_selected(const String &in_path, Ref<Resource> in_resource) {
	emit_signal(CACHED_NAME("resource_selected"), in_resource, in_path);
}

void EditorInspector::_node_removed(Entity *in_node_arg) {
	if (in_node_arg == ObjectRegistry::get_instance(edited_object_id)) {
		edit(nullptr);
	}
}

void EditorInspector::_page_change_request(int in_new_page, const StringName &in_array_prefix) {
	const int previous_page = per_array_page.has(in_array_prefix) ? per_array_page[in_array_prefix] : 0;
	const int page = MAX(0, in_new_page);
	if (page == previous_page) {
		return;
	}
	per_array_page[in_array_prefix] = page;
	update_tree_pending = true;
}

void EditorInspector::_section_toggled_by_user(const String &in_path, bool in_value) {
	_property_changed(in_path, in_value);
}

void EditorInspector::_vscroll_changed(double in_offset_arg) {
	// While a scroll request is waiting, the offset is not cached.
	if (update_scroll_request < 0 && edited_object_id.is_valid()) {
		scroll_cache[edited_object_id] = in_offset_arg;
	}
}

void EditorInspector::_feature_profile_changed() {
	update_tree();
}

Object *EditorInspector::get_edited_object() {
	return ObjectRegistry::get_instance(edited_object_id);
}

Object *EditorInspector::get_next_edited_object() {
	return next_object;
}

String EditorInspector::get_selected_path() const {
	return property_selected;
}

EditorPropertyNameProcessor::Style EditorInspector::get_property_name_style() const {
	return property_name_style;
}

void EditorInspector::set_property_name_style(EditorPropertyNameProcessor::Style in_style) {
	if (property_name_style != in_style) {
		property_name_style = in_style;
		update_tree();
	}
}

void EditorInspector::set_use_settings_name_style(bool in_enable) {
	if (use_settings_name_style == in_enable) {
		return;
	}
	use_settings_name_style = in_enable;
	if (in_enable) {
		set_property_name_style(EditorPropertyNameProcessor::get_singleton()->get_settings_style());
	}
}

void EditorInspector::set_category_color_level(int in_color_level) {
	if (category_color_level != in_color_level) {
		category_color_level = in_color_level;
		update_tree();
	}
}

void EditorInspector::set_show_categories(bool in_show_standard, bool in_show_custom) {
	show_standard_categories = in_show_standard;
	show_custom_categories = in_show_custom;
	update_tree();
}

void EditorInspector::set_use_doc_hints(bool in_enable) {
	use_doc_hints = in_enable;
	update_tree();
}

void EditorInspector::set_hide_script(bool in_hide) {
	hide_script = in_hide;
	update_tree();
}

void EditorInspector::set_hide_metadata(bool in_hide) {
	hide_metadata = in_hide;
	update_tree();
}

void EditorInspector::set_use_filter(bool in_use_arg) {
	use_filter = in_use_arg;
	update_tree();
}

void EditorInspector::set_restrict_to_basic_settings(bool in_restrict) {
	restrict_to_basic = in_restrict;
	update_tree();
}

void EditorInspector::set_autoclear(bool in_enable) {
	autoclear = in_enable;
}

void EditorInspector::set_use_wide_editors(bool in_enable) {
	wide_editors = in_enable;
}

void EditorInspector::set_use_deletable_properties(bool in_enabled) {
	deletable_properties = in_enabled;
}

bool EditorInspector::is_using_folding() {
	return use_folding;
}

void EditorInspector::register_text_enter(Entity *in_line_edit) {
	search_box = Object::cast_to<LineEdit>(in_line_edit);
	if (search_box) {
		search_box->connect(SCENE_NAME(text_changed), member_callable(this, &EditorInspector::update_tree).unbind(1));
	}
}

void EditorInspector::set_scroll_offset(int in_offset_arg) {
	// This can be called before the container finishes sorting its children, so it is deferred.
	member_callable((ScrollContainer *)this, &ScrollContainer::set_v_scroll).call_deferred(in_offset_arg);
}

int EditorInspector::get_scroll_offset() const {
	return get_v_scroll();
}

void EditorInspector::set_root_inspector(EditorInspector *in_root_inspector) {
	root_inspector = in_root_inspector;
	// Only the root inspector follows focus.
	set_follow_focus(false);
}

void EditorInspector::set_property_prefix(const String &in_prefix) {
	property_prefix = in_prefix;
}

String EditorInspector::get_property_prefix() const {
	return property_prefix;
}

void EditorInspector::set_object_class(const String &in_class) {
	object_class = in_class;
}

String EditorInspector::get_object_class() const {
	return object_class;
}

void EditorInspector::add_custom_property_description(const String &in_class, const String &in_property, const String &in_description) {
	custom_property_descriptions[vformat("property|%s|%s", in_class, in_property)] = in_description;
}

String EditorInspector::get_custom_property_description(const String &in_property) const {
	HashMap<String, String>::ConstIterator found = custom_property_descriptions.find(in_property);
	return found ? TTR(found->value) : "";
}

void EditorInspector::remap_doc_property_class(const String &in_property_prefix, const String &in_class) {
	doc_property_class_remaps[in_property_prefix] = in_class;
}

void EditorInspector::set_property_clipboard(EditorInspector::PropertyClipboard::Type in_type_arg, const Variant &in_value) {
	property_clipboard.type = in_type_arg;
	property_clipboard.value = in_value;
}

void EditorInspector::set_property_clipboard_property_value(const Variant &in_value) {
	set_property_clipboard(PropertyClipboard::Type::PROPERTY, in_value);
}

Variant EditorInspector::get_property_clipboard_property_value() {
	return get_property_clipboard_type() == PropertyClipboard::Type::PROPERTY ? get_property_clipboard_value() : Variant();
}
