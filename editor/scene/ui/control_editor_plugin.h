/**************************************************************************/
/*  control_editor_plugin.h                                               */

#pragma once

#include "editor/plugins/editor_plugin.h"
#include "editor/scene/ui/control_editor_toolbar.h"

// Outlines where the selected Control would sit without its offset transform.
class ControlOffsetTransformPreview : public Control {
	ORBLIT_CLASS(ControlOffsetTransformPreview, Control);

	EditorPlugin *plugin = nullptr;
	Control *selected_control = nullptr;

public:
	void edit(Control *in_control);
	void forward_canvas_draw_over_viewport(Control *in_overlay) const;

	explicit ControlOffsetTransformPreview(EditorPlugin *in_plugin);
};

class ControlEditorPlugin : public EditorPlugin {
	ORBLIT_CLASS(ControlEditorPlugin, EditorPlugin);

	ControlOffsetTransformPreview *offset_transform_preview = nullptr;

public:
	virtual String get_plugin_name() const override { return "Control"; }

	virtual void edit(Object *in_object) override;
	virtual bool handles(Object *in_object) const override;
	virtual void forward_canvas_draw_over_viewport(Control *in_overlay) override;

	ControlEditorPlugin();
};
