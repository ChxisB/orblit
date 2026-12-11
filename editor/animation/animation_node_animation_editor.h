/**************************************************************************/
/*  animation_node_animation_editor.h                                     */

#pragma once

#include "editor/inspector/editor_inspector.h"
#include "scene/animation/animation_blend_tree.h"
#include "scene/ui/box_container.h"
#include "scene/ui/dialogs.h"

class Button;
class OptionButton;

// Picks the two markers that a custom timeline runs between.
class AnimationNodeAnimationEditorDialog : public ConfirmationDialog {
	ORBLIT_CLASS(AnimationNodeAnimationEditorDialog, ConfirmationDialog);

	friend class AnimationNodeAnimationEditor;

	OptionButton *select_start = nullptr;
	OptionButton *select_end = nullptr;

public:
	AnimationNodeAnimationEditorDialog();
};

// The inspector button that sets a custom timeline from markers.
class AnimationNodeAnimationEditor : public VBoxContainer {
	ORBLIT_CLASS(AnimationNodeAnimationEditor, VBoxContainer);

	struct TimelineRange {
		double start = 0;
		double end = 0;
	};

	Ref<AnimationNodeAnimation> animation_node_animation;
	Button *button = nullptr;
	AnimationNodeAnimationEditorDialog *dialog = nullptr;

	Ref<Animation> _get_animation() const;
	TimelineRange _get_selected_range(const Ref<Animation> &in_animation) const;
	void _open_set_custom_timeline_from_marker_dialog();
	void _validate_markers(int in_id_arg);
	void _confirm_set_custom_timeline_from_marker_dialog();

protected:
	void _notification(int in_what);

public:
	explicit AnimationNodeAnimationEditor(const Ref<AnimationNodeAnimation> &in_animation_node_animation);
};

class EditorInspectorPluginAnimationNodeAnimation : public EditorInspectorPlugin {
	ORBLIT_CLASS(EditorInspectorPluginAnimationNodeAnimation, EditorInspectorPlugin);

public:
	virtual bool can_handle(Object *in_object) override;
	virtual bool parse_property(Object *in_object, const Variant::Type in_type_arg, const String &in_path, const PropertyHint in_hint, const String &in_hint_text, const BitField<PropertyUsageFlags> in_usage, const bool in_wide) override;
};
