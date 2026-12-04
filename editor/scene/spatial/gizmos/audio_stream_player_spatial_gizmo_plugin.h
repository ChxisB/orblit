/**************************************************************************/
/*  audio_stream_player_spatial_gizmo_plugin.h                                 */

#pragma once

#include "editor/scene/spatial/entity_spatial_editor_gizmos.h"

class AudioStreamPlayer3DGizmoPlugin : public EditorEntity3DGizmoPlugin {
	ORBLIT_CLASS(AudioStreamPlayer3DGizmoPlugin, EditorEntity3DGizmoPlugin);

public:
	bool has_gizmo(Entity3D *in_spatial) override;
	String get_gizmo_name() const override;
	int get_priority() const override;

	String get_handle_name(const EditorEntity3DGizmo *in_gizmo, int in_id_arg, bool in_secondary) const override;
	Variant get_handle_value(const EditorEntity3DGizmo *in_gizmo, int in_id_arg, bool in_secondary) const override;
	void set_handle(const EditorEntity3DGizmo *in_gizmo, int in_id_arg, bool in_secondary, Camera3D *in_camera, const Point2 &in_point) override;
	void commit_handle(const EditorEntity3DGizmo *in_gizmo, int in_id_arg, bool in_secondary, const Variant &in_restore, bool in_cancel = false) override;
	void redraw(EditorEntity3DGizmo *in_gizmo) override;

	AudioStreamPlayer3DGizmoPlugin();
};
