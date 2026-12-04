/**************************************************************************/
/*  gpu_particles_spatial_gizmo_plugin.h                                       */

#pragma once

#include "editor/scene/spatial/entity_spatial_editor_gizmos.h"

class GPUParticles3DGizmoPlugin : public EditorEntity3DGizmoPlugin {
	ORBLIT_CLASS(GPUParticles3DGizmoPlugin, EditorEntity3DGizmoPlugin);

public:
	bool has_gizmo(Entity3D *in_spatial) override;
	String get_gizmo_name() const override;
	int get_priority() const override;
	bool is_selectable_when_hidden() const override;
	void redraw(EditorEntity3DGizmo *in_gizmo) override;

	GPUParticles3DGizmoPlugin();
};
