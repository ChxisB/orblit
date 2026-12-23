/**************************************************************************/
/*  bone_map_editor_plugin.cpp                                            */

#include "bone_map_editor_plugin.h"

#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "editor/import/spatial/post_import_plugin_skeleton_renamer.h"
#include "editor/import/spatial/post_import_plugin_skeleton_rest_fixer.h"
#include "editor/import/spatial/post_import_plugin_skeleton_track_organizer.h"
#include "editor/import/spatial/scene_import_settings.h"
#include "editor/inspector/editor_properties.h"
#include "editor/scene/spatial/bone_map_auto_mapper.h"
#include "editor/scene/spatial/bone_map_editor_widgets.h"
#include "editor/themes/editor_scale.h"
#include "scene/resources/texture.h"
#include "scene/spatial/skeleton_spatial.h"
#include "scene/ui/aspect_ratio_container.h"
#include "scene/ui/color_rect.h"
#include "scene/ui/separator.h"
#include "scene/ui/texture_rect.h"

// Shows one profile group at a time as handles on a body silhouette.
class BoneMapper final : public VBoxContainer {
	ORBLIT_CLASS(BoneMapper, VBoxContainer);

public:
	BoneMapper(Skeleton3D *in_skeleton, const Ref<BoneMap> &in_bone_map) :
			skeleton(in_skeleton), bone_map(in_bone_map) {}

	// Bound as properties, so inspector rows and handles can set them.
	void set_current_group_idx(int in_group_idx);
	[[nodiscard]] int get_current_group_idx() const { return current_group_idx; }
	void set_current_bone_idx(int in_bone_idx);
	[[nodiscard]] int get_current_bone_idx() const { return current_bone_idx; }

protected:
	void _notification(int in_what);
	static void register_members();

private:
	Skeleton3D *skeleton;
	Ref<BoneMap> bone_map;
	int current_group_idx = 0;
	int current_bone_idx = -1;

	BonePicker *picker = nullptr;
	StringName picker_target; // The profile bone the picker was opened for.
	EditorPropertyEnum *group_selector = nullptr;
	TextureRect *silhouette = nullptr;
	Vector<BoneMapperButton *> handles;
	VBoxContainer *row_box = nullptr;
	Vector<BoneMapperItem *> rows; // In profile bone order.

	void _build();
	void _build_profile_row();
	void _build_group_row();
	void _build_silhouette();

	void _rebuild_rows();
	void _clear_rows();
	void _refresh_group_names();
	void _show_group();
	void _show_silhouette(const Ref<SkeletonProfile> &in_profile);
	void _add_handle(const Ref<SkeletonProfile> &in_profile, int in_bone);
	void _refresh_handles();
	[[nodiscard]] BoneMapperButton::BoneMapState _state_of(const BoneMapperButton &in_handle) const;
	[[nodiscard]] bool _is_chain_broken(const StringName &in_profile_bone, int in_bone) const;

	void _pick_bone(const StringName &in_profile_bone);
	void _apply_picker_selection();
	void _clear_mapping_current_group();
	void _apply_group(const String &in_property, const Variant &in_value, const String &in_field, bool in_changing);
	void _apply_profile(const String &in_property, const Variant &in_value, const String &in_field, bool in_changing);
};

void BoneMapper::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_current_group_idx", "current_group_idx"), &BoneMapper::set_current_group_idx);
	ClassRegistry::bind_method(D_METHOD("get_current_group_idx"), &BoneMapper::get_current_group_idx);
	ClassRegistry::bind_method(D_METHOD("set_current_bone_idx", "current_bone_idx"), &BoneMapper::set_current_bone_idx);
	ClassRegistry::bind_method(D_METHOD("get_current_bone_idx"), &BoneMapper::get_current_bone_idx);
	ADD_PROPERTY(PropertyInfo(Variant::INT, "current_group_idx"), "set_current_group_idx", "get_current_group_idx");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "current_bone_idx"), "set_current_bone_idx", "get_current_bone_idx");
}

void BoneMapper::_notification(int in_what) {
	if (in_what == NOTIFICATION_ENTER_STAGE) {
		_build();
		bone_map->connect("bone_map_updated", member_callable(this, &BoneMapper::_refresh_handles));
		bone_map->connect("profile_updated", member_callable(this, &BoneMapper::_rebuild_rows));
		return;
	}
	if (in_what != NOTIFICATION_EXIT_STAGE) {
		return;
	}
	_clear_rows();
	if (bone_map.is_null()) {
		return;
	}
	const Callable refresh = member_callable(this, &BoneMapper::_refresh_handles);
	if (bone_map->is_connected("bone_map_updated", refresh)) {
		bone_map->disconnect("bone_map_updated", refresh);
	}
	const Callable rebuild = member_callable(this, &BoneMapper::_rebuild_rows);
	if (bone_map->is_connected("profile_updated", rebuild)) {
		bone_map->disconnect("profile_updated", rebuild);
	}
}

void BoneMapper::_build() {
	picker = heap_new(BonePicker(skeleton));
	picker->connect(SCENE_NAME(confirmed), member_callable(this, &BoneMapper::_apply_picker_selection));
	add_child(picker, false, INTERNAL_MODE_FRONT);

	_build_profile_row();
	_build_group_row();
	_build_silhouette();

	row_box = heap_new(VBoxContainer);
	add_child(row_box);
	_rebuild_rows();
}

void BoneMapper::_build_profile_row() {
	EditorPropertyResource *profile_selector = heap_new(EditorPropertyResource);
	profile_selector->setup(bone_map.ptr(), "profile", "SkeletonProfile");
	profile_selector->set_object_and_property(bone_map.ptr(), "profile");
	profile_selector->set_label("Profile");
	profile_selector->set_selectable(false);
	profile_selector->update_property();
	profile_selector->connect("property_changed", member_callable(this, &BoneMapper::_apply_profile));
	add_child(profile_selector);
	add_child(heap_new(HSeparator));
}

void BoneMapper::_build_group_row() {
	HBoxContainer *row = heap_new(HBoxContainer);
	add_child(row);

	group_selector = heap_new(EditorPropertyEnum);
	group_selector->set_object_and_property(this, "current_group_idx");
	group_selector->set_label("Group");
	group_selector->set_selectable(false);
	group_selector->set_h_size_flags(SIZE_EXPAND_FILL);
	group_selector->update_property();
	group_selector->connect("property_changed", member_callable(this, &BoneMapper::_apply_group));
	row->add_child(group_selector);

	Button *clear_button = heap_new(Button);
	clear_button->set_tooltip_text(TTR("Clear mappings in current group."));
	clear_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("Clear")));
	clear_button->connect(SCENE_NAME(pressed), member_callable(this, &BoneMapper::_clear_mapping_current_group));
	row->add_child(clear_button);
}

void BoneMapper::_build_silhouette() {
	AspectRatioContainer *field = heap_new(AspectRatioContainer);
	field->set_stretch_mode(AspectRatioContainer::STRETCH_FIT);
	field->set_h_size_flags(Control::SIZE_FILL);
	field->set_custom_minimum_size(Vector2(0, 256.0) * EDSCALE);
	add_child(field);

	ColorRect *backdrop = heap_new(ColorRect);
	backdrop->set_color(Color(0, 0, 0, 1));
	silhouette = heap_new(TextureRect);
	silhouette->set_expand_mode(TextureRect::EXPAND_IGNORE_SIZE);
	silhouette->set_stretch_mode(TextureRect::STRETCH_KEEP_ASPECT_CENTERED);
	for (Control *layer : { static_cast<Control *>(backdrop), static_cast<Control *>(silhouette) }) {
		layer->set_h_size_flags(Control::SIZE_FILL);
		layer->set_v_size_flags(Control::SIZE_FILL);
		field->add_child(layer);
	}
}

void BoneMapper::_rebuild_rows() {
	_clear_rows();

	const Ref<SkeletonProfile> profile = bone_map->get_profile();
	const int bone_count = profile.is_valid() ? profile->get_bone_size() : 0;
	for (int i = 0; i < bone_count; i++) {
		BoneMapperItem *row = heap_new(BoneMapperItem(bone_map, profile->get_bone_name(i)));
		row->connect("pick", member_callable(this, &BoneMapper::_pick_bone), CONNECT_DEFERRED);
		row_box->add_child(row);
		rows.push_back(row);
	}

	_refresh_group_names();
	_show_group();
}

void BoneMapper::_clear_rows() {
	for (BoneMapperItem *row : rows) {
		row->disconnect("pick", member_callable(this, &BoneMapper::_pick_bone));
		row_box->remove_child(row);
		heap_delete(row);
	}
	rows.clear();
}

void BoneMapper::_refresh_group_names() {
	const Ref<SkeletonProfile> profile = bone_map->get_profile();
	if (profile.is_null()) {
		return;
	}

	PackedStringArray names;
	for (int i = 0; i < profile->get_group_size(); i++) {
		names.push_back(profile->get_group_name(i));
	}
	if (current_group_idx >= names.size()) {
		current_group_idx = 0;
	}
	if (!names.is_empty()) {
		group_selector->setup(names);
		group_selector->update_property();
		group_selector->set_read_only(false);
	}
}

void BoneMapper::set_current_group_idx(int in_group_idx) {
	current_group_idx = in_group_idx;
	_show_group();
}

void BoneMapper::set_current_bone_idx(int in_bone_idx) {
	current_bone_idx = in_bone_idx;
	_show_group();
}

// Replaces the handles and shows the row of the selected bone alone.
void BoneMapper::_show_group() {
	for (BoneMapperButton *handle : handles) {
		silhouette->remove_child(handle);
		heap_delete(handle);
	}
	handles.clear();

	for (int i = 0; i < rows.size(); i++) {
		rows[i]->set_visible(current_bone_idx == i);
	}

	const Ref<SkeletonProfile> profile = bone_map->get_profile();
	_show_silhouette(profile);
	if (profile.is_null()) {
		return;
	}
	for (int i = 0; i < rows.size(); i++) {
		if (profile->get_group(i) == profile->get_group_name(current_group_idx)) {
			_add_handle(profile, i);
		}
	}
	_refresh_handles();
}

void BoneMapper::_show_silhouette(const Ref<SkeletonProfile> &in_profile) {
	if (in_profile.is_null()) {
		silhouette->set_texture(Ref<Texture2D>());
		return;
	}
	if (!Object::cast_to<SkeletonProfileHumanoid>(in_profile.ptr())) {
		silhouette->set_texture(in_profile->get_texture(current_group_idx));
		return;
	}
	// The humanoid profile has editor icons. Other group names keep the last one.
	static const struct {
		const char *group;
		const char *icon;
	} ICONS[] = {
		{ "Body", "BoneMapHumanBody" },
		{ "Face", "BoneMapHumanFace" },
		{ "LeftHand", "BoneMapHumanLeftHand" },
		{ "RightHand", "BoneMapHumanRightHand" },
	};
	const StringName group = in_profile->get_group_name(current_group_idx);
	for (const auto &entry : ICONS) {
		if (group == entry.group) {
			silhouette->set_texture(get_editor_theme_icon(entry.icon));
			return;
		}
	}
}

void BoneMapper::_add_handle(const Ref<SkeletonProfile> &in_profile, int in_bone) {
	BoneMapperButton *handle = heap_new(BoneMapperButton(in_profile->get_bone_name(in_bone), in_profile->is_required(in_bone), current_bone_idx == in_bone));
	handle->connect(SCENE_NAME(pressed), member_callable(this, &BoneMapper::set_current_bone_idx).bind(in_bone), CONNECT_DEFERRED);
	handle->set_h_grow_direction(GROW_DIRECTION_BOTH);
	handle->set_v_grow_direction(GROW_DIRECTION_BOTH);
	handles.push_back(handle);

	const Vector2 at = in_profile->get_handle_offset(in_bone);
	silhouette->add_child(handle);
	handle->set_anchor(SIDE_LEFT, at.x);
	handle->set_anchor(SIDE_RIGHT, at.x);
	handle->set_anchor(SIDE_TOP, at.y);
	handle->set_anchor(SIDE_BOTTOM, at.y);
}

void BoneMapper::_refresh_handles() {
	for (BoneMapperButton *handle : handles) {
		handle->set_state(_state_of(*handle));
	}
}

BoneMapperButton::BoneMapState BoneMapper::_state_of(const BoneMapperButton &in_handle) const {
	const StringName profile_bone = in_handle.get_profile_bone_name();
	const StringName skeleton_bone = bone_map->get_skeleton_bone_name(profile_bone);
	const int bone = skeleton->find_bone(skeleton_bone);
	if (bone < 0) {
		return in_handle.is_require() ? BoneMapperButton::BONE_MAP_STATE_MISSING : BoneMapperButton::BONE_MAP_STATE_UNSET;
	}
	// One skeleton bone cannot play two parts.
	if (bone_map->get_skeleton_bone_name_count(skeleton_bone) != 1 || _is_chain_broken(profile_bone, bone)) {
		return BoneMapperButton::BONE_MAP_STATE_ERROR;
	}
	return BoneMapperButton::BONE_MAP_STATE_SET;
}

// A mapped bone must sit below every bone that its profile ancestors map to.
bool BoneMapper::_is_chain_broken(const StringName &in_profile_bone, int in_bone) const {
	Vector<int> ancestors;
	for (int id = skeleton->get_bone_parent(in_bone); id >= 0; id = skeleton->get_bone_parent(id)) {
		ancestors.push_back(id);
	}

	const Ref<SkeletonProfile> profile = bone_map->get_profile();
	bool broken = false;
	StringName parent = profile->get_bone_parent(profile->find_bone(in_profile_bone));
	while (parent != StringName()) {
		const int mapped = skeleton->find_bone(bone_map->get_skeleton_bone_name(parent));
		broken = broken || (mapped != -1 && !ancestors.has(mapped));
		const int index = profile->find_bone(parent);
		if (index == -1) {
			break;
		}
		parent = profile->get_bone_parent(index);
	}
	return broken;
}

void BoneMapper::_pick_bone(const StringName &in_profile_bone) {
	picker_target = in_profile_bone;
	picker->popup_bones_tree(Size2(500, 500) * EDSCALE);
}

void BoneMapper::_apply_picker_selection() {
	if (picker->has_selected_bone()) {
		bone_map->set_skeleton_bone_name(picker_target, picker->get_selected_bone());
	}
}

void BoneMapper::_clear_mapping_current_group() {
	if (bone_map.is_null()) {
		return;
	}
	const Ref<SkeletonProfile> profile = bone_map->get_profile();
	if (profile.is_null() || profile->get_group_size() <= 0) {
		return;
	}
	for (int i = 0; i < profile->get_bone_size(); i++) {
		if (profile->get_group(i) == profile->get_group_name(current_group_idx)) {
			bone_map->_set_skeleton_bone_name(profile->get_bone_name(i), StringName());
		}
	}
	_rebuild_rows();
}

void BoneMapper::_apply_group(const String &in_property, const Variant &in_value, const String &in_field, bool in_changing) {
	set(in_property, in_value);
	_show_group();
}

void BoneMapper::_apply_profile(const String &in_property, const Variant &in_value, const String &in_field, bool in_changing) {
	bone_map->set(in_property, in_value);

	// Picking the humanoid profile in the editor maps the bones right away.
	const Ref<SkeletonProfile> profile = bone_map->get_profile();
	if (profile.is_null() || !Object::cast_to<SkeletonProfileHumanoid>(profile.ptr())) {
		return;
	}
	BoneMapAutoMapper(*skeleton, **bone_map).run();
	_rebuild_rows();
}

// The skeleton picked in the open scene import dialog, if any.
static Skeleton3D *_selected_import_skeleton() {
	SceneImportSettingsDialog *dialog = SceneImportSettingsDialog::get_singleton();
	if (!dialog || !dialog->is_visible()) {
		return nullptr;
	}
	return Object::cast_to<Skeleton3D>(dialog->get_selected_node());
}

class BoneMapEditor final : public VBoxContainer {
	ORBLIT_CLASS(BoneMapEditor, VBoxContainer);

public:
	BoneMapEditor(const Ref<BoneMap> &in_bone_map) :
			bone_map(in_bone_map) {}

protected:
	void _notification(int in_what) {
		if (in_what != NOTIFICATION_ENTER_STAGE) {
			return;
		}
		// Without a skeleton there is nothing to map onto.
		if (Skeleton3D *skeleton = _selected_import_skeleton()) {
			add_child(heap_new(BoneMapper(skeleton, bone_map)));
		}
	}

private:
	Ref<BoneMap> bone_map;
};

class EditorInspectorPluginBoneMap final : public EditorInspectorPlugin {
	ORBLIT_CLASS(EditorInspectorPluginBoneMap, EditorInspectorPlugin);

public:
	bool can_handle(Object *in_object) override {
		return Object::cast_to<BoneMap>(in_object) != nullptr;
	}

	void parse_begin(Object *in_object) override {
		BoneMap *bone_map = Object::cast_to<BoneMap>(in_object);
		if (bone_map) {
			add_custom_control(heap_new(BoneMapEditor(Ref<BoneMap>(bone_map))));
		}
	}
};

BoneMapEditorPlugin::BoneMapEditorPlugin() {
	Ref<EditorInspectorPluginBoneMap> inspector_plugin;
	inspector_plugin.instantiate();
	add_inspector_plugin(inspector_plugin);

	// Import runs these in the order they are added.
	const auto add_import_step = [this](auto in_step) {
		in_step.instantiate();
		add_scene_post_import_plugin(in_step);
	};
	add_import_step(Ref<PostImportPluginSkeletonTrackOrganizer>());
	add_import_step(Ref<PostImportPluginSkeletonRenamer>());
	add_import_step(Ref<PostImportPluginSkeletonRestFixer>());
}
