/**************************************************************************/
/*  bone_map_editor_plugin.h                                              */

#pragma once

#include "editor/editor_node.h"
#include "editor/inspector/editor_properties.h"
#include "editor/plugins/editor_plugin.h"
#include "scene/resources/bone_map.h"
#include "scene/spatial/skeleton_spatial.h"
#include "scene/ui/box_container.h"
#include "scene/ui/color_rect.h"
#include "scene/ui/dialogs.h"
#include "scene/ui/texture_button.h"

class AspectRatioContainer;

class BoneMapperButton : public TextureButton {
	ORBLIT_CLASS(BoneMapperButton, TextureButton);

public:
	enum BoneMapState {
		BONE_MAP_STATE_UNSET,
		BONE_MAP_STATE_SET,
		BONE_MAP_STATE_MISSING,
		BONE_MAP_STATE_ERROR
	};

private:
	StringName profile_bone_name;
	bool selected = false;
	bool require = false;

	TextureRect *circle = nullptr;

	void fetch_textures();

protected:
	void _notification(int in_what);

public:
	StringName get_profile_bone_name() const;
	void set_state(BoneMapState in_state_arg);

	bool is_require() const;

	BoneMapperButton(const StringName &in_profile_bone_name, bool in_require, bool in_selected);
};

class BoneMapperItem : public VBoxContainer {
	ORBLIT_CLASS(BoneMapperItem, VBoxContainer);

	StringName profile_bone_name;

	Ref<BoneMap> bone_map;

	EditorPropertyText *skeleton_bone_selector = nullptr;
	Button *picker_button = nullptr;

	void _update_property();
	void _open_picker();

protected:
	void _notification(int in_what);
	static void register_members();
	virtual void _value_changed(const String &in_property, const Variant &in_value, const String &in_name_arg, bool in_changing);
	virtual void create_editor();

public:
	void assign_button_id(int in_button_id);

	BoneMapperItem(Ref<BoneMap> &in_bone_map, const StringName &in_profile_bone_name = StringName());
};

class BonePicker : public AcceptDialog {
	ORBLIT_CLASS(BonePicker, AcceptDialog);

	Skeleton3D *skeleton = nullptr;
	Tree *bones = nullptr;

public:
	void popup_bones_tree(const Size2i &in_minsize = Size2i());
	bool has_selected_bone();
	StringName get_selected_bone();

protected:
	void _notification(int in_what);
	void _confirm();

private:
	void create_editors();
	void create_bones_tree(Skeleton3D *in_skeleton);

public:
	BonePicker(Skeleton3D *in_skeleton);
};

class BoneMapper : public VBoxContainer {
	ORBLIT_CLASS(BoneMapper, VBoxContainer);

	Skeleton3D *skeleton = nullptr;
	Ref<BoneMap> bone_map;

	EditorPropertyResource *profile_selector = nullptr;

	Vector<BoneMapperItem *> bone_mapper_items;

	Button *clear_mapping_button = nullptr;

	VBoxContainer *mapper_item_vbox = nullptr;

	int current_group_idx = 0;
	int current_bone_idx = -1;

	AspectRatioContainer *bone_mapper_field = nullptr;
	EditorPropertyEnum *profile_group_selector = nullptr;
	ColorRect *profile_bg = nullptr;
	TextureRect *profile_texture = nullptr;
	Vector<BoneMapperButton *> bone_mapper_buttons;

	void create_editor();
	void recreate_editor();
	void clear_items();
	void recreate_items();
	void update_group_idx();
	void _update_state();

	/* Bone picker */
	BonePicker *picker = nullptr;
	StringName picker_key_name;
	void _pick_bone(const StringName &in_bone_name);
	void _apply_picker_selection();
	void _clear_mapping_current_group();

	/* For auto mapping */
	enum BoneSegregation {
		BONE_SEGREGATION_NONE,
		BONE_SEGREGATION_LEFT,
		BONE_SEGREGATION_RIGHT
	};
	bool is_match_with_bone_name(const String &in_bone_name, const String &in_word_arg);
	int search_bone_by_name(Skeleton3D *in_skeleton, const Vector<String> &in_picklist, BoneSegregation in_segregation = BONE_SEGREGATION_NONE, int in_parent = -1, int in_child = -1, int in_children_count = -1);
	BoneSegregation guess_bone_segregation(const String &in_bone_name);
	void auto_mapping_process(Ref<BoneMap> &in_bone_map);
	void _run_auto_mapping();

protected:
	void _notification(int in_what);
	static void register_members();
	virtual void _value_changed(const String &in_property, const Variant &in_value, const String &in_name_arg, bool in_changing);
	virtual void _profile_changed(const String &in_property, const Variant &in_value, const String &in_name_arg, bool in_changing);

public:
	void set_current_group_idx(int in_group_idx);
	int get_current_group_idx() const;
	void set_current_bone_idx(int in_bone_idx);
	int get_current_bone_idx() const;

	BoneMapper(Skeleton3D *in_skeleton, Ref<BoneMap> &in_bone_map);
};

class BoneMapEditor : public VBoxContainer {
	ORBLIT_CLASS(BoneMapEditor, VBoxContainer);

	Skeleton3D *skeleton = nullptr;
	Ref<BoneMap> bone_map;
	BoneMapper *bone_mapper = nullptr;

	void fetch_objects();
	void create_editors();

protected:
	void _notification(int in_what);

public:
	BoneMapEditor(Ref<BoneMap> &in_bone_map);
};

class EditorInspectorPluginBoneMap : public EditorInspectorPlugin {
	ORBLIT_CLASS(EditorInspectorPluginBoneMap, EditorInspectorPlugin);
	BoneMapEditor *editor = nullptr;

public:
	virtual bool can_handle(Object *in_object) override;
	virtual void parse_begin(Object *in_object) override;
};

class BoneMapEditorPlugin : public EditorPlugin {
	ORBLIT_CLASS(BoneMapEditorPlugin, EditorPlugin);

public:
	virtual String get_plugin_name() const override { return "BoneMap"; }
	BoneMapEditorPlugin();
};
