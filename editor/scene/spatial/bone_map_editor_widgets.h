/**************************************************************************/
/*  bone_map_editor_widgets.h                                             */

#pragma once

#include "scene/resources/bone_map.h"
#include "scene/ui/box_container.h"
#include "scene/ui/dialogs.h"
#include "scene/ui/texture_button.h"

class EditorPropertyText;
class Skeleton3D;
class TextureRect;
class Tree;

// A handle on the body silhouette. The color of its dot says how well its
// profile bone is mapped.
class BoneMapperButton final : public TextureButton {
	ORBLIT_CLASS(BoneMapperButton, TextureButton);

public:
	enum BoneMapState { BONE_MAP_STATE_UNSET,
		BONE_MAP_STATE_SET,
		BONE_MAP_STATE_MISSING,
		BONE_MAP_STATE_ERROR };

	BoneMapperButton(const StringName &in_profile_bone_name, bool in_require, bool in_selected);

	[[nodiscard]] StringName get_profile_bone_name() const { return profile_bone_name; }
	[[nodiscard]] bool is_require() const { return require; }
	void set_state(BoneMapState in_state);

protected:
	void _notification(int in_what);

private:
	const StringName profile_bone_name;
	const bool require;
	const bool selected;
	TextureRect *dot = nullptr;

	void _build();
};

// The inspector row that names the skeleton bone of one profile bone.
class BoneMapperItem final : public VBoxContainer {
	ORBLIT_CLASS(BoneMapperItem, VBoxContainer);

public:
	BoneMapperItem(const Ref<BoneMap> &in_bone_map, const StringName &in_profile_bone_name);

protected:
	void _notification(int in_what);
	static void register_members();

private:
	Ref<BoneMap> bone_map;
	const StringName profile_bone_name;
	EditorPropertyText *name_field = nullptr;

	void _build();
	void _refresh();
	void _request_picker();
	void _write_value(const String &in_property, const Variant &in_value, const String &in_field, bool in_changing);
};

// Picks one bone from the skeleton hierarchy.
class BonePicker final : public AcceptDialog {
	ORBLIT_CLASS(BonePicker, AcceptDialog);

public:
	BonePicker(const Skeleton3D *in_skeleton);

	void popup_bones_tree(const Size2i &in_minsize = Size2i()) { popup_centered(in_minsize); }
	[[nodiscard]] bool has_selected_bone() const;
	[[nodiscard]] StringName get_selected_bone() const;

protected:
	void _notification(int in_what);

private:
	const Skeleton3D *skeleton;
	Tree *bones = nullptr;

	void _build();
	void _fill_tree();
	void _accept() { _ok_pressed(); }
};
