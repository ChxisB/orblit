/**************************************************************************/
/*  skeleton_spatial_editor_properties.cpp                                */

#include "core/object/callable_mp.h"
#include "editor/animation/animation_player_editor_plugin.h"
#include "editor/editor_string_names.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/inspector/editor_properties.h"
#include "editor/inspector/editor_properties_vector.h"
#include "editor/scene/spatial/skeleton_spatial_editor_plugin.h"
#include "scene/ui/tree.h"

namespace {

EditorPropertyRangeHint get_large_range() {
	EditorPropertyRangeHint hint;
	hint.min = -10000;
	hint.max = 10000;
	hint.step = 0.001;
	return hint;
}

// A rotation is a unit quaternion, so a step finer than the float precision means nothing.
EditorPropertyRangeHint get_quaternion_range() {
#ifdef REAL_T_IS_DOUBLE
	constexpr double QUATERNION_STEP = 1e-14;
#else
	constexpr double QUATERNION_STEP = 1e-6;
#endif
	EditorPropertyRangeHint hint;
	hint.min = -1.0;
	hint.max = 1.0;
	hint.step = QUATERNION_STEP;
	return hint;
}

} //namespace

void BonePropertiesEditor::create_editors() {
	section = heap_new(EditorInspectorSection);
	// The section opens unfolded.
	section->setup("trf_properties", label, this, Color(0.0f, 0.0f, 0.0f), true);
	add_child(section);
	section->unfold();

	enabled_checkbox = heap_new(EditorPropertyCheck());
	enabled_checkbox->set_label("Pose Enabled");
	enabled_checkbox->set_selectable(false);
	enabled_checkbox->connect("property_changed", member_callable(this, &BonePropertiesEditor::_value_changed));
	section->get_vbox()->add_child(enabled_checkbox);

	_create_pose_editors();
	_create_rest_and_skin_editors();
	_create_meta_section();

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->connect("version_changed", member_callable(this, &BonePropertiesEditor::_update_properties));
	undo_redo->connect("history_changed", member_callable(this, &BonePropertiesEditor::_update_properties));
}

void BonePropertiesEditor::_create_pose_editors() {
	const EditorPropertyRangeHint large_range = get_large_range();

	position_property = heap_new(EditorPropertyVector3());
	position_property->setup(large_range);
	rotation_property = heap_new(EditorPropertyQuaternion());
	rotation_property->setup(get_quaternion_range());
	scale_property = heap_new(EditorPropertyVector3());
	scale_property->setup(large_range, true);

	// The three pose editors change the pose, and each of them can key it into an animation.
	const std::pair<EditorProperty *, const char *> pose_editors[] = {
		{ position_property, "Position" },
		{ rotation_property, "Rotation" },
		{ scale_property, "Scale" },
	};
	for (const auto &entry : pose_editors) {
		entry.first->set_label(entry.second);
		entry.first->set_selectable(false);
		entry.first->connect("property_changed", member_callable(this, &BonePropertiesEditor::_value_changed));
		entry.first->connect("property_keyed", member_callable(this, &BonePropertiesEditor::_property_keyed));
		section->get_vbox()->add_child(entry.first);
	}
}

void BonePropertiesEditor::_create_rest_and_skin_editors() {
	const EditorPropertyRangeHint large_range = get_large_range();

	// The rest pose is shown as a matrix.
	rest_section = heap_new(EditorInspectorSection);
	rest_section->setup("trf_properties_transform", "Rest", this, Color(0.0f, 0.0f, 0.0f), true);
	section->get_vbox()->add_child(rest_section);

	rest_matrix = heap_new(EditorPropertyTransform3D());
	rest_matrix->setup(large_range);
	rest_matrix->set_selectable(false);
	rest_matrix->set_label("Transform");
	rest_section->get_vbox()->add_child(rest_matrix);

	skin_section = heap_new(EditorInspectorSection);
	skin_section->setup("trf_properties_skin", "Skin", this, Color(0.0f, 0.0f, 0.0f), true);
	section->get_vbox()->add_child(skin_section);

	skin_scale_property = heap_new(EditorPropertyVector3());
	skin_scale_property->setup(large_range, true);
	skin_scale_property->set_label("Scale");
	skin_scale_property->set_selectable(false);
	skin_scale_property->connect("property_changed", member_callable(this, &BonePropertiesEditor::_value_changed));
	skin_section->get_vbox()->add_child(skin_scale_property);
}

void BonePropertiesEditor::_create_meta_section() {
	meta_section = heap_new(EditorInspectorSection);
	meta_section->setup("bone_meta", TTR("Bone Metadata"), this, Color(.0f, .0f, .0f), true);
	section->get_vbox()->add_child(meta_section);

	EditorInspectorActionButton *add_metadata_button = heap_new(EditorInspectorActionButton(TTRC("Add Bone Metadata"), CACHED_NAME("Add")));
	add_metadata_button->connect(SCENE_NAME(pressed), member_callable(this, &BonePropertiesEditor::_show_add_meta_dialog));
	section->get_vbox()->add_child(add_metadata_button);
}

void BonePropertiesEditor::_notification(int in_what) {
	if (in_what != NOTIFICATION_THEME_CHANGED) {
		return;
	}
	const Color section_color = get_theme_color(CACHED_NAME("prop_subsection"), EditorStringName(Editor));
	for (EditorInspectorSection *each : { section, rest_section, skin_section }) {
		each->set_bg_color(section_color);
	}
}

void BonePropertiesEditor::_value_changed(const String &in_property, const Variant &in_value, const String &in_name_arg, bool in_changing) {
	// The editors are being filled, or the skeleton is gone.
	if (updating || !skeleton) {
		return;
	}

	// Edits of one drag merge into one undo step.
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Set Bone Transform"), UndoRedo::MERGE_ENDS);
	undo_redo->add_undo_property(skeleton, in_property, skeleton->get(in_property));
	undo_redo->add_do_property(skeleton, in_property, in_value);

	// The joint tree shows the pose, so it is refreshed with the change.
	Skeleton3DEditor *se = Skeleton3DEditor::get_singleton();
	if (se) {
		undo_redo->add_undo_method(se, "update_joint_tree");
		undo_redo->add_do_method(se, "update_joint_tree");
	}

	undo_redo->commit_action();
}

bool BonePropertiesEditor::_get_meta_target(const String &in_property, int &out_bone, String &out_key) const {
	// A metadata property is named bones/<bone>/bone_meta/<key>.
	if (!skeleton || in_property.get_slicec('/', 2) != "bone_meta") {
		return false;
	}
	out_bone = in_property.get_slicec('/', 1).to_int();
	if (out_bone >= skeleton->get_bone_count()) {
		return false;
	}
	out_key = in_property.get_slicec('/', 3);
	return skeleton->has_bone_meta(out_bone, out_key);
}

void BonePropertiesEditor::_meta_changed(const String &in_property, const Variant &in_value, const String &in_name_arg, bool in_changing) {
	int bone = 0;
	String key;
	if (!_get_meta_target(in_property, bone, key)) {
		return;
	}

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(vformat(TTR("Modify metadata '%s' for bone '%s'"), key, skeleton->get_bone_name(bone)));
	undo_redo->add_do_property(skeleton, in_property, in_value);
	undo_redo->add_do_method(meta_editors[in_property], "update_property");
	undo_redo->add_undo_property(skeleton, in_property, skeleton->get_bone_meta(bone, key));
	undo_redo->add_undo_method(meta_editors[in_property], "update_property");
	undo_redo->commit_action();
}

void BonePropertiesEditor::_meta_deleted(const String &in_property) {
	int bone = 0;
	String key;
	if (!_get_meta_target(in_property, bone, key)) {
		return;
	}

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(vformat(TTR("Remove metadata '%s' from bone '%s'"), key, skeleton->get_bone_name(bone)));
	undo_redo->add_do_property(skeleton, in_property, Variant());
	undo_redo->add_undo_property(skeleton, in_property, skeleton->get_bone_meta(bone, key));
	undo_redo->commit_action();

	emit_signal(CACHED_NAME("property_deleted"), in_property);
}

void BonePropertiesEditor::_show_add_meta_dialog() {
	if (!add_meta_dialog) {
		add_meta_dialog = heap_new(AddMetadataDialog());
		add_meta_dialog->connect(SCENE_NAME(confirmed), member_callable(this, &BonePropertiesEditor::_add_meta_confirm));
		add_child(add_meta_dialog);
	}

	const int bone = Skeleton3DEditor::get_singleton()->get_selected_bone();
	List<StringName> existing_meta_keys;
	skeleton->get_bone_meta_list(bone, &existing_meta_keys);
	add_meta_dialog->open(skeleton->get_bone_name(bone), existing_meta_keys);
}

void BonePropertiesEditor::_add_meta_confirm() {
	const int bone = Skeleton3DEditor::get_singleton()->get_selected_bone();
	const String name = add_meta_dialog->get_meta_name();
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(vformat(TTR("Add metadata '%s' to bone '%s'"), name, skeleton->get_bone_name(bone)));
	undo_redo->add_do_method(skeleton, "set_bone_meta", bone, name, add_meta_dialog->get_meta_defval());
	// Setting nil as the value removes the key again.
	undo_redo->add_undo_method(skeleton, "set_bone_meta", bone, name, Variant());
	undo_redo->commit_action();
}

BonePropertiesEditor::BonePropertiesEditor(Skeleton3D *in_skeleton) {
	create_editors();
	set_skeleton(in_skeleton);
}

void BonePropertiesEditor::set_keyable(const bool in_keyable) {
	position_property->set_keying(in_keyable);
	rotation_property->set_keying(in_keyable);
	scale_property->set_keying(in_keyable);
}

void BonePropertiesEditor::set_skeleton(Skeleton3D *in_skeleton) {
	skeleton = in_skeleton;
	if (skeleton) {
		return;
	}

	// Without a skeleton the editors have nothing to show.
	for (EditorProperty *editor : _get_pose_editors()) {
		editor->set_object_and_property(nullptr, String());
	}
	for (const KeyValue<StringName, EditorProperty *> &entry : meta_editors) {
		entry.value->set_object_and_property(nullptr, String());
	}
}

// The editors of the properties of one bone, in the order of their names.
std::array<EditorProperty *, 6> BonePropertiesEditor::_get_pose_editors() const {
	return { enabled_checkbox, position_property, rotation_property, scale_property, rest_matrix, skin_scale_property };
}

void BonePropertiesEditor::set_target(const String &in_prop) {
	static const char *const NAMES[] = { "enabled", "position", "rotation", "scale", "rest", "skin_scale" };
	const std::array<EditorProperty *, 6> editors = _get_pose_editors();
	for (int i = 0; i < 6; i++) {
		editors[i]->set_object_and_property(skeleton, in_prop + NAMES[i]);
		editors[i]->update_property();
	}
}

void BonePropertiesEditor::_property_keyed(const String &in_path, bool in_advance) {
	AnimationTrackEditor *track_editor = AnimationPlayerEditor::get_singleton()->get_track_editor();
	if (!track_editor || !track_editor->has_keying()) {
		return;
	}
	track_editor->_clear_selection();

	// The path is bones/<index>/<property>.
	const PackedStringArray parts = in_path.split("/");
	if (parts.size() != 3 || parts[0] != "bones") {
		return;
	}
	const String bone_name = skeleton->get_bone_name(parts[1].to_int());
	if (parts[2] == "position") {
		track_editor->insert_transform_3d_key(skeleton, bone_name, Animation::TYPE_POSITION_3D, (Vector3)skeleton->get(in_path) / skeleton->get_motion_scale());
	}
	if (parts[2] == "rotation") {
		track_editor->insert_transform_3d_key(skeleton, bone_name, Animation::TYPE_ROTATION_3D, skeleton->get(in_path));
	}
	if (parts[2] == "scale") {
		track_editor->insert_transform_3d_key(skeleton, bone_name, Animation::TYPE_SCALE_3D, skeleton->get(in_path));
	}
}

void BonePropertiesEditor::_refresh_editor(EditorProperty *in_editor, const PropertyInfo &in_info) {
	in_editor->set_read_only(in_info.usage & PROPERTY_USAGE_READ_ONLY);
	in_editor->update_property();
	in_editor->update_editor_property_status();
	in_editor->queue_redraw();
}

void BonePropertiesEditor::_add_meta_editor(const PropertyInfo &in_info, const PackedStringArray &in_parts) {
	EditorProperty *editor = EditorInspectorDefaultPlugin::get_editor_for_property(skeleton, in_info.type, in_info.name, PROPERTY_HINT_NONE, "", in_info.usage);
	editor->set_label(in_parts[3]);
	editor->set_object_and_property(skeleton, in_info.name);
	editor->set_deletable(true);
	editor->set_selectable(false);
	editor->connect("property_changed", member_callable(this, &BonePropertiesEditor::_meta_changed));
	editor->connect("property_deleted", member_callable(this, &BonePropertiesEditor::_meta_deleted));

	meta_section->get_vbox()->add_child(editor);
	// The editor is filled once it is in the section.
	editor->update_property();
	editor->update_editor_property_status();
	editor->queue_redraw();

	meta_editors[in_info.name] = editor;
}

void BonePropertiesEditor::_update_properties() {
	if (!skeleton || !Skeleton3DEditor::get_singleton()) {
		return;
	}
	const int selected = Skeleton3DEditor::get_singleton()->get_selected_bone();
	static const char *const NAMES[] = { "enabled", "position", "rotation", "scale", "rest", "skin_scale" };
	const std::array<EditorProperty *, 6> editors = _get_pose_editors();

	// The properties of the skeleton name every bone. Only those of the selected bone count.
	HashSet<StringName> meta_seen;
	List<PropertyInfo> props;
	skeleton->get_property_list(&props);
	for (const PropertyInfo &info : props) {
		const PackedStringArray parts = info.name.split("/");
		if (parts.size() < 3 || parts[0] != "bones" || parts[1].to_int() != selected) {
			continue;
		}

		for (int i = 0; i < 6; i++) {
			if (parts[2] == NAMES[i]) {
				_refresh_editor(editors[i], info);
			}
		}
		if (parts[2] == "bone_meta") {
			meta_seen.insert(info.name);
			if (!meta_editors.find(info.name)) {
				_add_meta_editor(info, parts);
			}
		}
	}

	// The editors of metadata that no longer exists are removed.
	for (KeyValue<StringName, EditorProperty *> entry : meta_editors) {
		if (!meta_seen.has(entry.key)) {
			member_callable((Entity *)meta_section->get_vbox(), &Entity::remove_child).call_deferred(entry.value);
			meta_editors.remove(meta_editors.find(entry.key));
		}
	}
}
