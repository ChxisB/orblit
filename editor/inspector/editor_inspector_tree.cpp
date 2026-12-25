/**************************************************************************/
/*  editor_inspector_tree.cpp                                             */

#include "core/io/resource_loader.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "editor/doc/doc_tools.h"
#include "editor/doc/editor_help.h"
#include "editor/editor_node.h"
#include "editor/inspector/editor_inspector.h"
#include "editor/inspector/editor_plain_names.h"
#include "editor/inspector/editor_properties.h"
#include "editor/inspector/multi_entity_edit.h"
#include "editor/inspector/property_array_logic.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "scene/property_utils.h"
#include "scene/resources/prefab.h"
#include "scene/ui/line_edit.h"
#include "scene/ui/panel_container.h"
#include "scene/ui/separator.h"
#include "systems/rendering/rendering_system.h"

namespace {

int group_depth(const PropertyInfo &in_info) {
	if (in_info.hint_string.get_slice_count(",") > 1) {
		return in_info.hint_string.get_slicec(',', 1).to_int();
	}
	return 0;
}

// Script variables keep their own spelling, so they are never localized.
EditorPropertyNameProcessor::Style script_safe_style(const PropertyInfo &in_info, EditorPropertyNameProcessor::Style in_style) {
	const bool is_script_variable = in_info.usage & PROPERTY_USAGE_SCRIPT_VARIABLE;
	if (is_script_variable && in_style == EditorPropertyNameProcessor::STYLE_LOCALIZED) {
		return EditorPropertyNameProcessor::STYLE_CAPITALIZED;
	}
	return in_style;
}

} // namespace

// Follows the group and subgroup entries of a property list, so each property can be put under its folders.
struct GroupScope {
	String group;
	String group_base;
	EditorInspectorSection *group_toggle = nullptr;
	String subgroup;
	String subgroup_base;
	EditorInspectorSection *subgroup_toggle = nullptr;
	int depth = 0;

	void leave_subgroup() {
		subgroup = "";
		subgroup_base = "";
		subgroup_toggle = nullptr;
	}

	void leave_all() {
		group = "";
		group_base = "";
		group_toggle = nullptr;
		leave_subgroup();
		depth = 0;
	}

	void enter_subgroup(const PropertyInfo &in_info) {
		subgroup = in_info.name;
		subgroup_toggle = nullptr;
		subgroup_base = in_info.hint_string.get_slicec(',', 0);
		depth = group_depth(in_info);
	}

	void enter_group(const PropertyInfo &in_info) {
		group = in_info.name;
		group_toggle = nullptr;
		group_base = in_info.hint_string.get_slicec(',', 0);
		depth = group_depth(in_info);
		leave_subgroup();
	}

	// Drops the prefix of the group that holds the property, and ends a group the property is outside of.
	// The result starts with the group and subgroup names.
	String scoped_path(String in_path) {
		if (!subgroup.is_empty() && !subgroup_base.is_empty()) {
			if (in_path.begins_with(subgroup_base)) {
				in_path = in_path.trim_prefix(subgroup_base);
			} else if (!subgroup_base.begins_with(in_path)) {
				// A path that is a prefix of the base is kept, as it is common.
				subgroup = "";
				subgroup_toggle = nullptr;
			}
		}

		if (!group.is_empty() && !group_base.is_empty() && subgroup.is_empty()) {
			if (in_path.begins_with(group_base)) {
				in_path = in_path.trim_prefix(group_base);
			} else if (!group_base.begins_with(in_path)) {
				group = "";
				group_toggle = nullptr;
				leave_subgroup();
			}
		}

		if (!subgroup.is_empty()) {
			in_path = subgroup + "/" + in_path;
		}
		if (!group.is_empty()) {
			in_path = group + "/" + in_path;
		}
		return in_path;
	}
};

namespace {

// The longest registered array prefix that starts the name, with the element index after it.
String find_array_prefix(const HashMap<String, EditorInspectorArray *> &in_arrays, const String &in_name, int &out_index) {
	String best;
	for (const KeyValue<String, EditorInspectorArray *> &entry : in_arrays) {
		if (in_name.begins_with(entry.key) && entry.key.length() > best.length()) {
			best = entry.key;
		}
	}
	if (best.is_empty()) {
		return best;
	}

	const String tail = in_name.trim_prefix(best);
	const int digits = property_array::leading_digit_count(tail);
	if (digits == 0) {
		return String();
	}
	out_index = tail.left(digits).to_int();
	return best;
}

// The name of a group is shown as is. The translated name goes to the tooltip, or the other way round.
void translate_group_title(const String &in_name, EditorPropertyNameProcessor::Style in_style, String &out_label, String &out_tooltip) {
	const String translated = EditorPropertyNameProcessor::get_singleton()->translate_group_name(in_name);
	const bool localized = in_style == EditorPropertyNameProcessor::STYLE_LOCALIZED;
	out_label = localized ? translated : in_name;
	out_tooltip = localized ? in_name : translated;
}

// The plain words for a setting where there are some, or the engine's name.
String get_property_label(const StringName &in_class, const String &in_property, const String &in_name, EditorPropertyNameProcessor::Style in_style) {
	if (in_style != EditorPropertyNameProcessor::STYLE_RAW) {
		const String plain = EditorPlainNames::get_property_name(in_class, in_property);
		if (!plain.is_empty()) {
			return plain;
		}
	}
	return EditorPropertyNameProcessor::get_singleton()->process_name(in_name, in_style, in_property, in_class);
}

// A heading with plain words keeps the engine's name as its tooltip.
void set_plain_heading(String &r_label, String &r_tooltip, const StringName &in_class, const String &in_group) {
	const String plain = EditorPlainNames::get_group_name(in_class, in_group);
	if (!plain.is_empty()) {
		r_label = plain;
		r_tooltip = in_group;
	}
}

// The search also finds a setting by the plain words on screen.
bool matches_shown_words(const String &in_filter, const StringName &in_class, const Vector<String> &in_groups, const String &in_label) {
	for (const String &group_name : in_groups) {
		if (in_filter.is_subsequence_ofn(EditorPlainNames::get_group_name(in_class, group_name))) {
			return true;
		}
	}
	return in_filter.is_subsequence_ofn(in_label);
}

// A layer setting says under its chips what picking a layer does.
void set_layer_note(EditorProperty *in_editor, const StringName &in_class, const String &in_property) {
	if (EditorPropertyLayers *layers = Object::cast_to<EditorPropertyLayers>(in_editor)) {
		layers->set_note(EditorPlainNames::get_property_note(in_class, in_property));
	}
}

} // namespace

struct EditorInspector::TreeState {
	Object *object = nullptr;
	List<Ref<EditorInspectorPlugin>> plugins;
	String filter;
	StringName selected;
	int focusable = -1;
	bool draw_warning = false;
	bool all_read_only = false;
	bool disable_favorite = false;
	bool sub_inspectors_enabled = false;
	Color section_color;
	StringName doc_name;
	GroupScope scope;

	// Rows go into the card of the class they belong to.
	VBoxContainer *card_rows = nullptr;
	EditorInspectorCategory *card = nullptr;
	VBoxContainer *category_vbox = nullptr;
	HashMap<VBoxContainer *, HashMap<String, VBoxContainer *>> vbox_per_path;
	HashMap<String, EditorInspectorArray *> arrays_per_prefix;
	HashMap<String, HashMap<String, LocalVector<EditorProperty *>>> favorites_to_add;
	// The class behind each favorite heading, for its plain words.
	HashMap<String, StringName> favorite_heading_classes;
	HashMap<String, EditorInspectorSection *> toggle_sections;
};

// What is known about the property that is being added, filled in step by step.
struct EditorInspector::TreeProperty {
	const PropertyInfo *info = nullptr;
	String path;
	String name_override;
	String label;
	String array_prefix;
	int array_index = -1;
	int level = 1;
	bool sub_inspector_filter = false;
	bool read_only = false;
	bool checkable = false;
	bool checked = false;
	VBoxContainer *vbox = nullptr;

	// The folder that is being created, while walking down the path.
	String step_component;
	String step_key;
	int step_index = 0;

	StringName doc_class;
	StringName doc_property;
	String doc_path;
	String theme_item;
	String doc_tooltip;
};

bool EditorInspector::_property_path_matches(const String &in_property_path, const String &in_filter, EditorPropertyNameProcessor::Style in_style) {
	if (in_property_path.containsn(in_filter)) {
		return true;
	}

	const Vector<String> parts = in_property_path.split("/");
	for (const String &part : parts) {
		if (in_filter.is_subsequence_ofn(EditorPropertyNameProcessor::get_singleton()->process_name(part, in_style, in_property_path))) {
			return true;
		}
	}
	return false;
}

bool EditorInspector::_is_property_skipped(const PropertyInfo &in_info, const String &in_filter) {
	if (in_info.name.begins_with("metadata/_") || !(in_info.usage & PROPERTY_USAGE_EDITOR)) {
		return true;
	}
	if (_is_property_disabled_by_feature_profile(in_info.name)) {
		return true;
	}
	return in_filter.is_empty() && restrict_to_basic && !(in_info.usage & PROPERTY_USAGE_EDITOR_BASIC_SETTING);
}

bool EditorInspector::_resource_properties_matches(const Ref<Resource> &in_resource, const String &in_filter) {
	Object *object = ObjectRegistry::get_instance(edited_object_id);

	List<PropertyInfo> properties;
	in_resource->get_property_list(&properties, true);

	// This is a lighter version of the update_tree() property listing.
	GroupScope scope;
	StringName declaring_class;
	for (const PropertyInfo &p : properties) {
		if (p.usage & PROPERTY_USAGE_SUBGROUP) {
			scope.enter_subgroup(p);
			continue;
		}
		if (p.usage & PROPERTY_USAGE_GROUP) {
			scope.enter_group(p);
			continue;
		}
		if (p.usage & PROPERTY_USAGE_CATEGORY) {
			// A custom category has no hint and does not change the class.
			if (!p.hint_string.is_empty()) {
				declaring_class = p.name;
			}
			scope.leave_all();
			continue;
		}
		if (_is_property_skipped(p, in_filter)) {
			continue;
		}
		const bool low_end_hidden = (p.usage & PROPERTY_USAGE_HIGH_END_GFX) && RS::get_singleton()->is_low_end();
		const bool metadata_hidden = p.name.begins_with("metadata/") && bool(object->call(CACHED_NAME("_hide_metadata_from_inspector")));
		// The script is always hidden in sub inspectors.
		if (low_end_hidden || p.name == "script" || metadata_hidden) {
			continue;
		}

		String path = scope.scoped_path(p.name);
		String name_override = path.contains_char('/') ? path.substr(path.rfind_char('/') + 1) : path;
		const int dot = name_override.find_char('.');
		if (dot != -1) {
			name_override = name_override.substr(0, dot);
		}
		const int last_slash = path.rfind_char('/');
		path = last_slash > -1 ? path.left(last_slash) : "";

		const String property_path = (path.is_empty() ? "" : path + "/") + name_override;
		const String label = get_property_label(declaring_class, p.name, name_override, property_name_style);
		if (_property_path_matches(property_path, in_filter, property_name_style) || matches_shown_words(in_filter, declaring_class, { scope.group, scope.subgroup }, label)) {
			return true;
		}

		if (!p.hint || p.hint != PROPERTY_HINT_RESOURCE_TYPE) {
			continue;
		}
		const Ref<Resource> nested = in_resource->get(p.name);
		if (nested.is_valid() && _resource_properties_matches(nested, in_filter)) {
			return true;
		}
	}
	return false;
}

void EditorInspector::update_tree() {
	Object *object = ObjectRegistry::get_instance(edited_object_id);
	if (!object) {
		return;
	}
	if (!is_visible_in_stage()) {
		update_tree_pending = true;
		return;
	}

	EditorInspector *root = get_root_inspector();
	const bool was_following_focus = root->is_following_focus();
	if (was_following_focus) {
		// Following the focus would make the view jump while the tree is rebuilt.
		root->set_follow_focus(false);
	}

	TreeState state;
	state.object = object;
	state.card_rows = main_vbox;
	state.selected = property_selected;
	state.focusable = _get_focusable_to_restore();

	// The edited object is the same, only its properties changed, so the plugin hooks stay visible.
	_clear(false);

	_tree_collect_plugins(state);
	_tree_read_object_flags(state);

	state.filter = search_box ? search_box->get_text() : "";
	// A filter unfolds everything.
	const bool old_use_folding = use_folding;
	if (!state.filter.is_empty() || show_only_changed) {
		use_folding = false;
	}

	List<PropertyInfo> properties;
	object->get_property_list(&properties, true);

	state.section_color = theme_cache.prop_subsection;
	state.sub_inspectors_enabled = GET_EDITOR_SETTING("interface/inspector/open_resources_in_current_inspector");

	_tree_parse_begin(state);
	for (List<PropertyInfo>::Element *element = properties.front(); element; element = element->next()) {
		_tree_visit(state, element);
	}
	if (!current_favorites.is_empty()) {
		_tree_add_favorites(state);
	}
	_tree_finish(state);

	if (is_main_editor_inspector()) {
		// The update can invalidate some of the owners of editing.
		EditorNode::get_singleton()->hide_unused_editors();
	}
	if (was_following_focus) {
		root->set_follow_focus(true);
	}
	use_folding = old_use_folding;

	update_minimum_size();
}

int EditorInspector::_get_focusable_to_restore() {
	if (property_focusable == -1) {
		return -1;
	}
	// Only the first inspector above the focus owner counts, as inspectors can be nested.
	Control *focused = get_viewport() ? get_viewport()->gui_get_focus_owner() : nullptr;
	for (Entity *ancestor = focused ? focused->get_parent() : nullptr; ancestor; ancestor = ancestor->get_parent()) {
		if (EditorInspector *inspector = Object::cast_to<EditorInspector>(ancestor)) {
			return inspector == this ? property_focusable : -1;
		}
	}
	return -1;
}

void EditorInspector::_tree_collect_plugins(TreeState &io_state) {
	// The plugin that was added last goes first, so it can override the ones before it.
	for (int i = inspector_plugin_count - 1; i >= 0; i--) {
		if (inspector_plugins[i]->can_handle(io_state.object)) {
			io_state.plugins.push_back(inspector_plugins[i]);
		}
	}
}

void EditorInspector::_tree_read_object_flags(TreeState &io_state) {
	if (!is_inside_stage() || !EditorNode::get_singleton()) {
		return;
	}

	Object *object = io_state.object;
	io_state.all_read_only = object->call(CACHED_NAME("_is_read_only")).operator bool();

	Entity *node = Object::cast_to<Entity>(object);
	Entity *edited_scene = EditorNode::get_singleton()->get_edited_scene();
	if (node && edited_scene != node && node->get_owner() != edited_scene) {
		// Changes to a node outside of the edited scene may be lost, so it is drawn in the warning color.
		io_state.draw_warning = true;
		return;
	}
	Resource *resource = Object::cast_to<Resource>(object);
	if (resource && !io_state.all_read_only) {
		io_state.all_read_only = EditorNode::get_singleton()->is_resource_read_only(resource);
	}
}

void EditorInspector::_tree_parse_begin(TreeState &io_state) {
	if (io_state.plugins.is_empty()) {
		return;
	}
	for (Ref<EditorInspectorPlugin> &plugin : io_state.plugins) {
		plugin->parse_begin(io_state.object);
		_parse_added_editors(begin_vbox, nullptr, plugin);
	}
	if (begin_vbox->get_child_count() > 0) {
		begin_vbox->show();
	}
}

void EditorInspector::_tree_finish(TreeState &io_state) {
	Object *object = io_state.object;
	if (!hide_metadata && !object->call(CACHED_NAME("_hide_metadata_from_inspector"))) {
		// A small gap separates the Note button from the content above it.
		Control *spacer = heap_new(Control);
		spacer->set_custom_minimum_size(Size2(0, 4) * EDSCALE);
		main_vbox->add_child(spacer);

		Button *add_metadata = heap_new(EditorInspectorActionButton(TTRC("Note"), CACHED_NAME("Add")));
		add_metadata->set_tooltip_text(TTRC("Add a metadata value to this object."));
		add_metadata->connect(SCENE_NAME(pressed), member_callable(this, &EditorInspector::_show_add_meta_dialog));
		main_vbox->add_child(add_metadata);
		add_metadata->set_disabled(io_state.all_read_only);
	}

	for (Ref<EditorInspectorPlugin> &plugin : io_state.plugins) {
		plugin->parse_end(object);
		_parse_added_editors(main_vbox, nullptr, plugin);
	}
}

void EditorInspector::_tree_visit(TreeState &io_state, List<PropertyInfo>::Element *in_element) {
	const PropertyInfo &p = in_element->get();
	if (p.usage & PROPERTY_USAGE_SUBGROUP) {
		io_state.scope.enter_subgroup(p);
	} else if (p.usage & PROPERTY_USAGE_GROUP) {
		io_state.scope.enter_group(p);
	} else if (p.usage & PROPERTY_USAGE_CATEGORY) {
		_tree_enter_category(io_state, in_element);
	} else if (!_is_property_skipped(p, io_state.filter)) {
		const GroupScope &scope = io_state.scope;
		const bool in_subgroup = !scope.subgroup.is_empty();
		// A switch covers settings up to the next header of its level or higher.
		const uint32_t ends = PROPERTY_USAGE_CATEGORY | PROPERTY_USAGE_GROUP | (in_subgroup ? PROPERTY_USAGE_SUBGROUP : 0);
		if (!_is_filtered_unchanged(io_state.object, p.name) || _is_needed_switch(io_state.object, in_element, in_subgroup ? scope.subgroup_base : scope.group_base, ends)) {
			_tree_add_property(io_state, p);
		}
	}
}

// The Changed filter lists a setting only once it differs from its default.
bool EditorInspector::_is_filtered_unchanged(Object *in_object, const StringName &in_property) const {
	return show_only_changed && !EditorPropertyRevert::can_property_revert(in_object, in_property);
}

// A group's on/off switch is listed whenever a setting it covers is. The
// group ends at the next header of a kind in the given flags.
bool EditorInspector::_is_needed_switch(Object *in_object, const List<PropertyInfo>::Element *in_switch, const String &in_prefix, uint32_t in_ends) const {
	if (in_switch->get().hint != PROPERTY_HINT_GROUP_ENABLE) {
		return false;
	}
	for (const List<PropertyInfo>::Element *next = in_switch->next(); next; next = next->next()) {
		const PropertyInfo &property = next->get();
		if ((property.usage & in_ends) || !property.name.begins_with(in_prefix)) {
			break;
		}
		if ((property.usage & PROPERTY_USAGE_EDITOR) && !_is_filtered_unchanged(in_object, property.name)) {
			return true;
		}
	}
	return false;
}

void EditorInspector::set_show_only_changed(bool in_only_changed) {
	if (show_only_changed == in_only_changed) {
		return;
	}
	show_only_changed = in_only_changed;
	update_tree();
}

bool EditorInspector::_is_category_empty(Object *in_object, const List<PropertyInfo>::Element *in_category, const String &in_filter) const {
	const bool is_custom = in_category->get().hint_string.is_empty();
	for (const List<PropertyInfo>::Element *next = in_category->next(); next; next = next->next()) {
		const PropertyInfo &after = next->get();
		const bool is_shown = !after.name.begins_with("metadata/_") && (after.usage & PROPERTY_USAGE_EDITOR) && (!in_filter.is_empty() || !restrict_to_basic || (after.usage & PROPERTY_USAGE_EDITOR_BASIC_SETTING));
		// The script sits outside the cards, so it fills none of them.
		if (is_shown && !(show_only_changed && after.name == "script") && !_is_filtered_unchanged(in_object, after.name)) {
			return false;
		}
		// A custom category counts as a second level one, so a normal category followed by a custom one stays.
		// Normal after normal, custom after custom and normal after custom are empty.
		if ((after.usage & PROPERTY_USAGE_CATEGORY) && (is_custom || !after.hint_string.is_empty())) {
			return true;
		}
	}
	// The Changed filter also drops a last category that lists nothing.
	return show_only_changed;
}

String EditorInspector::_describe_class_category(TreeState &io_state, const PropertyInfo &in_info) {
	io_state.doc_name = in_info.name;

	// The script that owns the category can give the class another name for the docs.
	if (ResourceLoader::exists(in_info.hint_string, "Script") && !EditorNode::get_editor_data().is_type_recognized(in_info.name)) {
		const Ref<Script> script = ResourceLoader::load(in_info.hint_string, "Script");
		if (script.is_valid()) {
			io_state.doc_name = script->get_doc_class_name();
			// Favorites do not work with built-in scripts.
			if (script->is_built_in()) {
				io_state.disable_favorite = true;
			}
		}
	}

	// The bars separate the fields that EditorHelpBit reads.
	return use_doc_hints ? "class|" + io_state.doc_name + "|" : String();
}

void EditorInspector::_tree_enter_category(TreeState &io_state, const List<PropertyInfo>::Element *in_element) {
	const PropertyInfo &p = in_element->get();
	io_state.scope.leave_all();
	io_state.disable_favorite = false;
	io_state.vbox_per_path.clear();
	io_state.arrays_per_prefix.clear();

	if (_is_category_empty(io_state.object, in_element, io_state.filter)) {
		return;
	}

	// The hint holds a native class name or a script path. A category from export_category or from a property list has none.
	const bool is_custom = p.hint_string.is_empty();
	const String tooltip = is_custom ? String(p.name) : _describe_class_category(io_state, p);

	const bool shown = is_custom ? show_custom_categories : show_standard_categories;
	const bool hidden_multi_edit = Object::cast_to<MultiEntityEdit>(io_state.object) && p.name == "MultiEntityEdit";
	if (!shown || hidden_multi_edit) {
		return;
	}

	// Each class gets a card with the category as its head.
	EditorInspectorCategory *category = heap_new(EditorInspectorCategory);
	category->set_property_info(p);
	category->set_color_level(category_color_level);
	io_state.card_rows = _add_card(main_vbox, category);
	category->set_card(io_state.object, io_state.card_rows, use_folding);
	cards.push_back(category);
	io_state.card = category;
	io_state.category_vbox = nullptr;

	category->set_tooltip_text(tooltip);
	if (!is_custom) {
		category->set_doc_class_name(io_state.doc_name);
	}

	for (Ref<EditorInspectorPlugin> &plugin : io_state.plugins) {
		plugin->parse_category(io_state.object, p.name);
		_parse_added_editors(io_state.card_rows, nullptr, plugin);
	}
}

bool EditorInspector::_is_property_hidden(const TreeState &in_state, const PropertyInfo &in_info) {
	if ((in_info.usage & PROPERTY_USAGE_HIGH_END_GFX) && RS::get_singleton()->is_low_end()) {
		return true;
	}
	if (in_info.name == "script" && (hide_script || bool(in_state.object->call(CACHED_NAME("_hide_script_from_inspector"))))) {
		return true;
	}
	return in_info.name.begins_with("metadata/") && bool(in_state.object->call(CACHED_NAME("_hide_metadata_from_inspector")));
}

void EditorInspector::_tree_add_property(TreeState &io_state, const PropertyInfo &in_info) {
	if (in_info.name == "script") {
		// The script gets a box of its own, outside the cards.
		io_state.category_vbox = nullptr;
		io_state.card_rows = main_vbox;
		io_state.card = nullptr;
	}
	if (_is_property_hidden(io_state, in_info)) {
		return;
	}

	TreeProperty prop;
	prop.info = &in_info;
	_tree_resolve_names(io_state, prop);
	if (!_tree_passes_filter(io_state, prop) || !_tree_resolve_vbox(io_state, prop)) {
		return;
	}
	if (in_info.usage & PROPERTY_USAGE_ARRAY) {
		_tree_add_array(io_state, prop);
		return;
	}

	prop.checkable = in_info.usage & PROPERTY_USAGE_CHECKABLE;
	prop.checked = prop.checkable && (in_info.usage & PROPERTY_USAGE_CHECKED);
	prop.read_only = (in_info.usage & PROPERTY_USAGE_READ_ONLY) || read_only;

	// Editor settings that need a restart are marked, so the editor can ask for one.
	if (in_info.usage & PROPERTY_USAGE_RESTART_IF_CHANGED) {
		restart_request_props.insert(in_info.name);
	}

	_tree_describe(io_state, prop);
	if (_tree_apply_group_enable(io_state, prop)) {
		return;
	}
	_tree_add_editors(io_state, prop);
}

void EditorInspector::_tree_resolve_names(TreeState &io_state, TreeProperty &io_prop) {
	const PropertyInfo &p = *io_prop.info;

	io_prop.array_prefix = find_array_prefix(io_state.arrays_per_prefix, p.name, io_prop.array_index);
	const bool in_array = !io_prop.array_prefix.is_empty();
	// Array items cannot be favorites.
	io_state.disable_favorite = io_state.disable_favorite || in_array;

	String path = p.name;
	if (in_array) {
		path = path.trim_prefix(io_prop.array_prefix);
		const int slash = path.find_char('/');
		path = slash >= 0 ? path.right(-slash - 1) : vformat(TTR("Element %s"), io_prop.array_index);
	} else {
		path = io_state.scope.scoped_path(path);
	}

	String name_override = path.contains_char('/') ? path.substr(path.rfind_char('/') + 1) : path;
	String feature_tag;
	const int dot = name_override.find_char('.');
	if (dot != -1) {
		feature_tag = name_override.substr(dot);
		name_override = name_override.substr(0, dot);
	}
	name_override = name_override.uri_decode();

	// Metadata entries are looked up by their text, so the real key is shown.
	const EditorPropertyNameProcessor::Style style = path.begins_with("metadata/") ? EditorPropertyNameProcessor::STYLE_RAW : script_safe_style(p, property_name_style);
	io_prop.label = get_property_label(io_state.doc_name, p.name, name_override, style) + feature_tag;
	io_prop.name_override = name_override;

	// What is left in the path are the folders.
	const int last_slash = path.rfind_char('/');
	io_prop.path = last_slash > -1 ? path.left(last_slash) : "";
}

bool EditorInspector::_tree_passes_filter(const TreeState &in_state, TreeProperty &io_prop) {
	if (!use_filter || in_state.filter.is_empty()) {
		return true;
	}

	const PropertyInfo &p = *io_prop.info;
	const String property_path = property_prefix + (io_prop.path.is_empty() ? "" : io_prop.path + "/") + io_prop.name_override;
	if (_property_path_matches(property_path, in_state.filter, property_name_style) || matches_shown_words(in_state.filter, in_state.doc_name, { in_state.scope.group, in_state.scope.subgroup }, io_prop.label)) {
		return true;
	}

	// A resource property also matches when a property of the resource matches.
	if (!in_state.sub_inspectors_enabled || p.hint != PROPERTY_HINT_RESOURCE_TYPE) {
		return false;
	}
	const Ref<Resource> resource = in_state.object->get(p.name);
	if (resource.is_null() || !_resource_properties_matches(resource, in_state.filter)) {
		return false;
	}
	io_prop.sub_inspector_filter = true;
	return true;
}

bool EditorInspector::_tree_resolve_vbox(TreeState &io_state, TreeProperty &io_prop) {
	if (io_state.category_vbox == nullptr) {
		// A category or the script resets it, so the next property starts a new one.
		io_state.category_vbox = heap_new(VBoxContainer);
		io_state.category_vbox->set_theme_type_variation(CACHED_NAME("EditorPropertyContainer"));
		io_state.category_vbox->hide();
		io_state.card_rows->add_child(io_state.category_vbox);
	}

	VBoxContainer *root_vbox = io_state.category_vbox;
	if (!io_prop.array_prefix.is_empty()) {
		root_vbox = io_state.arrays_per_prefix[io_prop.array_prefix]->get_vbox(io_prop.array_index);
	}
	if (!root_vbox) {
		return false;
	}
	io_state.category_vbox->show();

	if (!io_state.vbox_per_path.has(root_vbox)) {
		io_state.vbox_per_path[root_vbox] = HashMap<String, VBoxContainer *>();
		io_state.vbox_per_path[root_vbox][""] = root_vbox;
	}

	VBoxContainer *current = root_vbox;
	String walked;
	int level = 1;
	const Vector<String> folders = io_prop.path.split("/");
	for (int i = 0; i < folders.size(); i++) {
		walked += i > 0 ? "/" + folders[i] : folders[i];
		if (!io_state.vbox_per_path[root_vbox].has(walked)) {
			io_prop.step_component = folders[i];
			io_prop.step_key = walked;
			io_prop.step_index = i;
			io_prop.level = level;
			EditorInspectorSection *section = _tree_make_section(io_state, io_prop, current);
			io_state.vbox_per_path[root_vbox][walked] = section->get_vbox();
		}
		current = io_state.vbox_per_path[root_vbox][walked];
		level = MIN(level + 1, 4);
	}
	io_prop.level = level;

	// Without a section the property goes to the category box, which handles the margins.
	if (current == main_vbox) {
		io_state.category_vbox->show();
		current = io_state.category_vbox;
	}
	io_prop.vbox = current;
	return true;
}

EditorInspectorSection *EditorInspector::_tree_make_section(TreeState &io_state, const TreeProperty &in_prop, VBoxContainer *in_parent) {
	const PropertyInfo &p = *in_prop.info;
	const String &component = in_prop.step_component;

	EditorInspectorSection *section = heap_new(EditorInspectorSection);
	get_root_inspector()->get_v_scroll_bar()->connect(SCENE_NAME(value_changed), member_callable(section, &EditorInspectorSection::reset_timer).unbind(1));
	_add_section_in_tree(section, in_parent);
	sections.push_back(section);

	const EditorPropertyNameProcessor::Style style = script_safe_style(p, property_name_style);
	const bool is_group_title = (in_prop.step_index == 0 && component == io_state.scope.group) || (in_prop.step_index == 1 && component == io_state.scope.subgroup);
	String label;
	String tooltip;
	if (is_group_title) {
		translate_group_title(component, style, label, tooltip);
		if (style != EditorPropertyNameProcessor::STYLE_RAW) {
			set_plain_heading(label, tooltip, io_state.doc_name, component);
		}
	} else {
		label = EditorPropertyNameProcessor::get_singleton()->process_name(component, style, p.name, io_state.doc_name);
		tooltip = EditorPropertyNameProcessor::get_singleton()->process_name(component, EditorPropertyNameProcessor::get_tooltip_style(style), p.name, io_state.doc_name);
	}

	Color tint = io_state.section_color;
	tint.a /= in_prop.level;
	section->setup(in_prop.step_key, label, io_state.object, tint, use_folding, io_state.scope.depth, in_prop.level);
	section->set_tooltip_text(tooltip);
	section->connect("section_toggled_by_user", member_callable(this, &EditorInspector::_section_toggled_by_user));
	section->connect("property_keyed", member_callable(this, &EditorInspector::_property_keyed));

	for (Ref<EditorInspectorPlugin> &plugin : io_state.plugins) {
		plugin->parse_group(io_state.object, in_prop.path);
		_parse_added_editors(section->get_vbox(), section, plugin);
	}
	return section;
}

int EditorInspector::_get_array_page(const StringName &in_prefix) {
	return per_array_page.has(in_prefix) ? per_array_page[in_prefix] : 0;
}

void EditorInspector::_tree_add_array(TreeState &io_state, const TreeProperty &in_prop) {
	const PropertyInfo &p = *in_prop.info;
	Color tint = io_state.section_color;
	tint.a /= in_prop.level;

	const bool counted_by_method = p.type == Variant::NIL;
	const Vector<String> parts = String(p.class_name).split(",");
	const property_array::Options options = property_array::parse_options(parts, counted_by_method ? 1 : 2, use_folding);

	EditorInspectorArray *array = nullptr;
	StringName element_prefix;
	if (counted_by_method) {
		// A method creates, moves and deletes the elements.
		element_prefix = parts[0];
		array = heap_new(EditorInspectorArray(io_state.all_read_only));
		const String label = EditorPropertyNameProcessor::get_singleton()->process_name(in_prop.label, property_name_style, p.name, io_state.doc_name);
		array->setup_with_move_element_function(io_state.object, p.hint_string, label, element_prefix, _get_array_page(element_prefix), tint, use_folding);
	} else if (p.type == Variant::INT && parts.size() >= 2) {
		// A count property and the built-in functions create, move and delete the elements.
		element_prefix = parts[1];
		array = heap_new(EditorInspectorArray(io_state.all_read_only));
		String label = parts[0];
		if (property_name_style == EditorPropertyNameProcessor::STYLE_LOCALIZED) {
			label = EditorPropertyNameProcessor::get_singleton()->translate_group_name(label);
		}
		array->setup_with_count_property(io_state.object, p.hint_string, label, p.name, element_prefix, _get_array_page(element_prefix), tint, options.foldable, options.movable, options.is_const, options.numbered, options.page_size, options.add_button_text, options.swap_method);
	}
	if (array == nullptr) {
		return;
	}

	array->connect("page_change_request", member_callable(this, &EditorInspector::_page_change_request).bind(element_prefix));
	_add_section_in_tree(array, in_prop.vbox);
	io_state.arrays_per_prefix[element_prefix] = array;
}

StringName EditorInspector::_get_doc_class_name(const TreeState &in_state) {
	if (!object_class.is_empty()) {
		return object_class;
	}
	if (const MultiEntityEdit *multi = Object::cast_to<MultiEntityEdit>(in_state.object)) {
		return multi->get_edited_class_name();
	}
	if (in_state.doc_name != "") {
		return in_state.doc_name;
	}

	StringName name = in_state.object->get_class_name();
	const Resource *resource = Object::cast_to<Resource>(in_state.object);
	if (resource && !resource->get_script().is_null()) {
		// The script of the resource gives the class that is documented.
		const Ref<Script> script = resource->get_script();
		const Vector<DocData::ClassDoc> docs = script.is_valid() ? script->get_documentation() : Vector<DocData::ClassDoc>();
		// The documentation of the main class of a script is the last entry. This is not guaranteed.
		if (!docs.is_empty()) {
			name = docs[docs.size() - 1].name;
		}
	}
	return name;
}

bool EditorInspector::_read_doc_cache(const StringName &in_class, const StringName &in_property, TreeProperty &io_prop) {
	HashMap<StringName, HashMap<StringName, DocCacheInfo>>::Iterator by_class = doc_cache.find(in_class);
	if (!by_class) {
		return false;
	}
	HashMap<StringName, DocCacheInfo>::Iterator cached = by_class->value.find(in_property);
	if (!cached) {
		return false;
	}
	io_prop.doc_path = cached->value.doc_path;
	io_prop.theme_item = cached->value.theme_item_name;
	return true;
}

void EditorInspector::_search_doc_data(const StringName &in_class, const StringName &in_property, TreeProperty &io_prop) {
	DocTools *docs = EditorHelp::get_doc_data();
	// Scripts change, so only native classes are cached.
	const bool is_native_class = ClassRegistry::class_exists(in_class);
	const Vector<String> slices = in_property.string().split("/");
	const bool is_theme_override = slices.size() == 2 && slices[0].begins_with("theme_override_");

	HashMap<String, DocData::ClassDoc>::ConstIterator found = docs->class_list.find(in_class);
	while (found) {
		const DocData::ClassDoc &doc = found->value;
		if (is_theme_override) {
			for (const DocData::ThemeItemDoc &item : doc.theme_properties) {
				if (item.name == slices[1]) {
					io_prop.doc_path = "class_theme_item:" + doc.name + ":" + item.name;
					io_prop.theme_item = item.name;
				}
			}
		} else {
			for (const DocData::PropertyDoc &entry : doc.properties) {
				if (entry.name == in_property.string()) {
					io_prop.doc_path = "class_property:" + doc.name + ":" + entry.name;
				}
			}
		}

		if (is_native_class) {
			DocCacheInfo info;
			info.doc_path = io_prop.doc_path;
			info.theme_item_name = io_prop.theme_item;
			doc_cache[in_class][in_property] = info;
		}

		if (!io_prop.doc_path.is_empty() || doc.inherits.is_empty()) {
			return;
		}
		// The class itself has no entry, so its parent class is tried.
		found = docs->class_list.find(doc.inherits);
	}
}

String EditorInspector::_make_doc_tooltip(const TreeProperty &in_prop) const {
	const PropertyInfo &p = *in_prop.info;
	// The bars separate the fields that EditorHelpBit reads.
	if (!in_prop.theme_item.is_empty()) {
		return "theme_item|" + in_prop.doc_class + "|" + in_prop.theme_item;
	}
	if (p.name.contains("shader_parameter/")) {
		return "property|" + p.class_name + "|" + property_prefix + in_prop.doc_property;
	}
	const String kind = (p.usage & PROPERTY_USAGE_INTERNAL) ? "internal_property|" : "property|";
	return kind + in_prop.doc_class + "|" + in_prop.doc_property;
}

void EditorInspector::_tree_describe(const TreeState &in_state, TreeProperty &io_prop) {
	if (!use_doc_hints) {
		return;
	}
	const PropertyInfo &p = *io_prop.info;

	StringName doc_class = _get_doc_class_name(in_state);
	StringName doc_property = property_prefix + p.name;
	for (const KeyValue<String, String> &remap : doc_property_class_remaps) {
		if (property_prefix.begins_with(remap.key)) {
			doc_property = property_prefix.trim_prefix(remap.key) + p.name;
			doc_class = remap.value;
			break;
		}
	}

	// The theme overrides are listed under Control, but they belong to the class that is edited.
	if ((doc_class == "Control" || doc_class == "Window") && p.name.begins_with("theme_override_")) {
		doc_class = get_edited_object()->get_class();
	}

	if (!_read_doc_cache(doc_class, doc_property, io_prop)) {
		_search_doc_data(doc_class, doc_property, io_prop);
	}
	io_prop.doc_class = doc_class;
	io_prop.doc_property = doc_property;
	io_prop.doc_tooltip = _make_doc_tooltip(io_prop);
}

bool EditorInspector::_tree_apply_group_enable(TreeState &io_state, const TreeProperty &in_prop) {
	const PropertyInfo &p = *in_prop.info;
	if (p.hint != PROPERTY_HINT_GROUP_ENABLE) {
		return false;
	}

	GroupScope &scope = io_state.scope;
	if (p.type != Variant::BOOL || !(p.name.begins_with(scope.group_base) || p.name.begins_with(scope.subgroup_base))) {
		PRINT_ERROR("PROPERTY_HINT_GROUP_ENABLE can only be used on boolean types and must have the same prefix as the group.");
		return false;
	}

	// The property turns the section above it into one with a checkbox.
	EditorInspectorSection *section = Object::cast_to<EditorInspectorSection>(in_prop.vbox->get_parent());
	if (!section) {
		return false;
	}
	bool valid = false;
	const Variant current = io_state.object->get(p.name, &valid);
	if (!valid) {
		return false;
	}

	section->set_checkable(p.name, p.hint_string == "checkbox_only", current.operator bool());
	section->set_keying(keying);
	if (p.name.begins_with(scope.group_base)) {
		scope.group_toggle = section;
	} else {
		scope.subgroup_toggle = section;
	}
	if (use_doc_hints) {
		section->set_doc_path(in_prop.doc_path);
		section->set_tooltip_text(in_prop.doc_tooltip);
	}
	return true;
}

Vector<EditorInspectorPlugin::AddedEditor> EditorInspector::_tree_collect_editors(TreeState &io_state, const PropertyInfo &in_info) {
	Vector<EditorInspectorPlugin::AddedEditor> editors;
	Vector<EditorInspectorPlugin::AddedEditor> late_editors;

	// The plugin that handles the property adds the editors. An exclusive one stops the search.
	for (Ref<EditorInspectorPlugin> &plugin : io_state.plugins) {
		const bool exclusive = plugin->parse_property(io_state.object, in_info.type, in_info.name, in_info.hint, in_info.hint_string, in_info.usage, wide_editors);
		for (const EditorInspectorPlugin::AddedEditor &added : plugin->added_editors) {
			(added.add_to_end ? late_editors : editors).push_back(added);
		}
		plugin->added_editors.clear();
		if (exclusive) {
			break;
		}
	}

	editors.append_array(late_editors);
	return editors;
}

bool EditorInspector::_is_metadata_deletable(const Object *in_object, const PropertyInfo &in_info) {
	// A key with a default value in the scene can only be reset, not deleted.
	const Entity *node = Object::cast_to<Entity>(in_object);
	if (node == nullptr) {
		return true;
	}
	Vector<SceneState::PackState> states = PropertyUtils::get_node_states_stack(node, EditorNode::get_singleton()->get_edited_scene());
	const Variant default_value = PropertyUtils::get_property_default_value(node, in_info.name, nullptr, &states, false, nullptr, nullptr);
	return default_value == Variant();
}

void EditorInspector::_tree_add_editors(TreeState &io_state, const TreeProperty &in_prop) {
	const PropertyInfo &p = *in_prop.info;
	const Vector<EditorInspectorPlugin::AddedEditor> editors = _tree_collect_editors(io_state, p);

	for (const EditorInspectorPlugin::AddedEditor &added : editors) {
		EditorProperty *ep = Object::cast_to<EditorProperty>(added.property_editor);
		if (ep) {
			// This is set before the control gets the ENTER_TREE notification.
			ep->object = io_state.object;
			_populate_property_map(ep, p, added, added.properties, in_prop.label);
			set_layer_note(ep, io_state.doc_name, p.name);

			bool disable_favorite = io_state.disable_favorite;
			bool deletable = deletable_properties;
			if (p.name.begins_with("metadata/")) {
				disable_favorite = true;
				deletable = !(in_prop.read_only || io_state.all_read_only) && _is_metadata_deletable(io_state.object, p);
			}
			_apply_property_editor_flags(ep, in_prop.sub_inspector_filter, disable_favorite, in_prop.read_only, io_state.all_read_only, in_prop.checkable, in_prop.checked, io_state.draw_warning, deletable);
		}

		if (ep && ep->is_favoritable() && current_favorites.has(p.name)) {
			_tree_add_favorite(io_state, in_prop, added, ep);
		} else {
			in_prop.vbox->add_child(added.property_editor);
			if (ep) {
				_search_and_connect_sections(ep, in_prop.vbox->get_parent());
			}
			if (ep && io_state.card) {
				io_state.card->count_property(ep);
			}
		}
		if (ep == nullptr) {
			continue;
		}

		// The rest is set after the editor got into the tree.
		_connect_property_editor_signals(ep, p.usage & PROPERTY_USAGE_UPDATE_ALL_IF_MODIFIED);
		_apply_property_editor_doc(ep, p, in_prop.doc_tooltip, in_prop.doc_path);

		// A favorite is not in the tree yet, so it is set up later.
		if (ep->is_inside_stage()) {
			_update_property_editor(ep);
			if (io_state.selected && ep->property == io_state.selected) {
				ep->select(io_state.focusable);
			}
		}
	}
}

void EditorInspector::_tree_add_favorite(TreeState &io_state, const TreeProperty &in_prop, const EditorInspectorPlugin::AddedEditor &in_added, EditorProperty *in_editor) {
	const PropertyInfo &p = *in_prop.info;
	GroupScope &scope = io_state.scope;

	in_editor->favorited = true;
	io_state.favorites_to_add[scope.group][scope.subgroup].push_back(in_editor);
	io_state.favorite_heading_classes[scope.group] = io_state.doc_name;
	io_state.favorite_heading_classes[scope.subgroup] = io_state.doc_name;
	if (scope.group_toggle) {
		io_state.toggle_sections[scope.group] = scope.group_toggle;
	}
	if (scope.subgroup_toggle) {
		io_state.toggle_sections[scope.group + "/" + scope.subgroup] = scope.subgroup_toggle;
	}

	// The copy stays at the original place and is kept in sync with the favorite.
	EditorProperty *copy = instantiate_property_editor(io_state.object, p.type, p.name, p.hint, p.hint_string, p.usage, wide_editors);
	if (!copy) {
		return;
	}
	copy->object = io_state.object;
	_populate_property_map(copy, p, in_added, in_added.properties, in_prop.label);
	set_layer_note(copy, io_state.doc_name, p.name);
	_apply_property_editor_flags(copy, in_prop.sub_inspector_filter, io_state.disable_favorite, in_prop.read_only, io_state.all_read_only, in_prop.checkable, in_prop.checked, io_state.draw_warning, deletable_properties);
	copy->favorited = true;

	in_prop.vbox->add_child(copy);
	_connect_property_editor_signals(copy, p.usage & PROPERTY_USAGE_UPDATE_ALL_IF_MODIFIED);
	_apply_property_editor_doc(copy, p, in_prop.doc_tooltip, in_prop.doc_path);
	_search_and_connect_sections(copy, in_prop.vbox->get_parent());
	if (io_state.card) {
		io_state.card->count_property(copy);
	}
	_update_property_editor(copy);
}

EditorInspectorSection *EditorInspector::_tree_make_favorite_section(const TreeState &in_state, VBoxContainer *in_parent, const String &in_name, const String &in_toggle_key) {
	// Without plain words the section shows the name as it is. The tooltip has the translated name, unless the names are localized already.
	const bool localized = property_name_style == EditorPropertyNameProcessor::STYLE_LOCALIZED;
	String label = in_name;
	String tooltip = localized ? in_name : EditorPropertyNameProcessor::get_singleton()->translate_group_name(in_name);
	if (property_name_style != EditorPropertyNameProcessor::STYLE_RAW) {
		set_plain_heading(label, tooltip, in_state.favorite_heading_classes[in_name], in_name);
	}

	EditorInspectorSection *section = heap_new(EditorInspectorSection);
	get_root_inspector()->get_v_scroll_bar()->connect(SCENE_NAME(value_changed), member_callable(section, &EditorInspectorSection::reset_timer).unbind(1));
	in_parent->add_child(section);
	section->setup("", label, in_state.object, in_state.section_color, false);
	section->set_tooltip_text(tooltip);

	// A favorite of a group that has a checkbox gets the checkbox as well.
	const HashMap<String, EditorInspectorSection *>::ConstIterator toggle = in_state.toggle_sections.find(in_toggle_key);
	if (!toggle) {
		return section;
	}
	const EditorInspectorSection *original = toggle->value;
	bool valid = false;
	const Variant current = in_state.object->get(original->related_enable_property, &valid);
	if (!valid) {
		return section;
	}
	section->section = original->section;
	section->label = original->label;
	section->set_checkable(original->related_enable_property, original->checkbox_only, current.operator bool());
	section->set_keying(keying);
	if (use_doc_hints) {
		section->set_doc_path(original->doc_path);
		section->set_tooltip_text(original->get_tooltip_text());
	}
	section->connect("section_toggled_by_user", member_callable(this, &EditorInspector::_section_toggled_by_user));
	section->connect("property_keyed", member_callable(this, &EditorInspector::_property_keyed));
	sections.push_back(section);
	return section;
}

void EditorInspector::_tree_add_favorites(TreeState &io_state) {
	favorites_section->show();
	favorites_category->set_color_level(category_color_level);

	// Favorites sit in copies of their sections, to keep the context and tell apart equal names.
	for (const KeyValue<String, HashMap<String, LocalVector<EditorProperty *>>> &by_group : io_state.favorites_to_add) {
		VBoxContainer *group_vbox = favorites_vbox;
		if (!by_group.key.is_empty()) {
			favorites_groups_vbox->show();
			EditorInspectorSection *group_section = _tree_make_favorite_section(io_state, favorites_groups_vbox, by_group.key, by_group.key);
			group_vbox = group_section->get_vbox();
		}

		for (const KeyValue<String, LocalVector<EditorProperty *>> &by_subgroup : by_group.value) {
			VBoxContainer *target = group_vbox;
			if (!by_subgroup.key.is_empty()) {
				target = _tree_make_favorite_section(io_state, group_vbox, by_subgroup.key, by_group.key + "/" + by_subgroup.key)->get_vbox();
			}
			for (EditorProperty *ep : by_subgroup.value) {
				target->add_child(ep);
				_search_and_connect_sections(ep, target->get_parent());

				// It is in the tree now, so it can be set up.
				_update_property_editor(ep);
				if (io_state.selected && ep->property == io_state.selected) {
					ep->select(io_state.focusable);
				}
			}
		}

		if (favorites_vbox->get_child_count() > 0) {
			favorites_vbox->show();
		}
	}

	// A separator divides the properties when there is no card above them.
	favorites_separator->set_visible(main_vbox->get_child_count() > 0 && !Object::cast_to<PanelContainer>(main_vbox->get_child(0)));

	// Sections that stayed empty are removed, starting from the last.
	for (List<EditorInspectorSection *>::Element *item = sections.back(); item;) {
		EditorInspectorSection *section = item->get();
		item = item->prev();
		if (section->get_vbox()->get_child_count() == 0) {
			sections.erase(section);
			heap_delete(section);
		}
	}
}
