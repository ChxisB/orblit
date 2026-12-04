/**************************************************************************/
/*  physical_bone_spatial_editor_plugin.h                                      */

#pragma once

#include "editor/plugins/editor_plugin.h"
#include "scene/ui/box_container.h"
#include "scene/ui/button.h"

class PhysicalBone3D;

class PhysicalBone3DEditor : public Object {
	ORBLIT_CLASS(PhysicalBone3DEditor, Object);

	HBoxContainer *spatial_editor_hb = nullptr;
	Button *button_transform_joint = nullptr;

	PhysicalBone3D *selected = nullptr;

private:
	void _on_toggle_button_transform_joint(bool in_is_pressed);
	void _set_move_joint();

public:
	PhysicalBone3DEditor();

	void set_selected(PhysicalBone3D *in_pb);

	void hide();
	void show();
};

class PhysicalBone3DEditorPlugin : public EditorPlugin {
	ORBLIT_CLASS(PhysicalBone3DEditorPlugin, EditorPlugin);

	PhysicalBone3D *selected = nullptr;
	PhysicalBone3DEditor physical_bone_editor;

public:
	virtual String get_plugin_name() const override { return "PhysicalBone3D"; }
	virtual bool handles(Object *in_object) const override { return in_object->is_class("PhysicalBone3D"); }
	virtual void make_visible(bool in_visible) override;
	virtual void edit(Object *in_node_arg) override;
};
