/**************************************************************************/
/*  entity_spatial_editor_viewport_menu.cpp                               */

#include "core/math/math_funcs.h"
#include "core/object/callable_mp.h"
#include "core/string/translation_system.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/scene/spatial/entity_spatial_editor_constants.h"
#include "editor/scene/spatial/entity_spatial_editor_plugin.h"
#include "editor/scene/spatial/entity_spatial_editor_viewport.h"
#include "editor/scene/spatial/entity_spatial_selection_walk.h"
#include "scene/spatial/camera_spatial.h"
#include "scene/spatial/decal.h"
#include "scene/ui/check_box.h"
#include "scene/ui/label.h"
#include "scene/ui/menu_button.h"
#include "scene/ui/popup_menu.h"

using namespace Entity3DEditorConstants;

namespace {

// A decal looks down by default. Aligned with the view it must look the way the camera looks.
void turn_decal_to_view(const Entity3D &in_node, Basis &io_basis) {
	if (Object::cast_to<Decal>(&in_node)) {
		io_basis.rotate_local(Vector3(1, 0, 0), Math::TAU * 0.25);
	}
}

} //namespace

void Entity3DEditorViewport::_set_view_item_checked(int in_item, bool in_checked) {
	PopupMenu *menu = view_display_menu->get_popup();
	menu->set_item_checked(menu->get_item_index(in_item), in_checked);
}

void Entity3DEditorViewport::_set_cull_layer_visible(int in_layer, bool in_visible) {
	uint32_t layers = camera->get_cull_mask();
	layers &= ~(1 << in_layer);
	if (in_visible) {
		layers |= (1 << in_layer);
	}
	camera->set_cull_mask(layers);
}

void Entity3DEditorViewport::_set_standard_view(real_t in_pitch, real_t in_yaw, const String &in_message, View3DController::ViewType in_type) {
	View3DController::Cursor &cursor = view_3d_controller->cursor;
	cursor.x_rot = in_pitch;
	cursor.y_rot = in_yaw;
	cursor.unsnapped_x_rot = cursor.x_rot;
	cursor.unsnapped_y_rot = cursor.y_rot;
	set_message(in_message, 2);
	view_3d_controller->set_view_type(in_type);
}

void Entity3DEditorViewport::_set_projection_orthogonal(bool in_orthogonal) {
	_set_view_item_checked(VIEW_PERSPECTIVE, !in_orthogonal);
	_set_view_item_checked(VIEW_ORTHOGONAL, in_orthogonal);
	view_3d_controller->set_orthogonal(in_orthogonal);
	member_callable(this, &Entity3DEditorViewport::update_transform_gizmo_view).call_deferred();
	view_3d_controller->update_camera();
	_update_name();
}

void Entity3DEditorViewport::_align_selection_transform_with_view() {
	if (!get_selected_count()) {
		return;
	}
	const Transform3D camera_transform = camera->get_global_transform();
	const View3DController::Cursor &cursor = view_3d_controller->cursor;

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Align Transform with View"));
	EntitySelectionWalk::for_each_selected_item(*editor_selection, [&](Entity3D &in_node, Entity3DEditorSelectedItem &) {
		Transform3D xform = camera_transform;
		if (view_3d_controller->is_orthogonal()) {
			const Vector3 offset = camera_transform.basis.xform(Vector3(0, 0, cursor.distance));
			xform.origin = Vector3(cursor.pos_x, cursor.pos_y, cursor.pos_z) + offset;
		} else {
			xform.scale_basis(in_node.get_scale());
		}
		turn_decal_to_view(in_node, xform.basis);

		const Entity3D *parent = in_node.get_parent_entity_3d();
		const Transform3D local_xform = parent ? parent->get_global_transform().affine_inverse() * xform : xform;
		undo_redo->add_do_method(&in_node, "set_transform", local_xform);
		undo_redo->add_undo_method(&in_node, "set_transform", in_node.get_local_gizmo_transform());
	});
	undo_redo->commit_action();
}

void Entity3DEditorViewport::_align_selection_rotation_with_view() {
	if (!get_selected_count()) {
		return;
	}
	const Transform3D camera_transform = camera->get_global_transform();

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Align Rotation with View"));
	EntitySelectionWalk::for_each_selected_item(*editor_selection, [&](Entity3D &in_node, Entity3DEditorSelectedItem &) {
		Basis basis = camera_transform.basis;
		turn_decal_to_view(in_node, basis);
		undo_redo->add_do_method(&in_node, "set_rotation", basis.get_euler_normalized());
		undo_redo->add_undo_method(&in_node, "set_rotation", in_node.get_rotation());
	});
	undo_redo->commit_action();
}

void Entity3DEditorViewport::_toggle_cinematic_preview() {
	const bool current = !_is_view_item_checked(VIEW_CINEMATIC_PREVIEW);
	_set_view_item_checked(VIEW_CINEMATIC_PREVIEW, current);
	_toggle_cinema_preview(current);

	cinema_label->set_visible(current);
	_update_centered_labels();
	surface->queue_redraw();

	if (current) {
		preview_camera->hide();
	} else if (previewing != nullptr) {
		preview_camera->show();
	}
}

void Entity3DEditorViewport::_select_display_mode(int in_option) {
	struct DisplayMode {
		int id;
		Viewport::DebugDraw draw;
	};
	static const DisplayMode MODES[] = {
		{ VIEW_DISPLAY_NORMAL, Viewport::DEBUG_DRAW_DISABLED },
		{ VIEW_DISPLAY_WIREFRAME, Viewport::DEBUG_DRAW_WIREFRAME },
		{ VIEW_DISPLAY_OVERDRAW, Viewport::DEBUG_DRAW_OVERDRAW },
		{ VIEW_DISPLAY_UNSHADED, Viewport::DEBUG_DRAW_UNSHADED },
		{ VIEW_DISPLAY_LIGHTING, Viewport::DEBUG_DRAW_LIGHTING },
		{ VIEW_DISPLAY_NORMAL_BUFFER, Viewport::DEBUG_DRAW_NORMAL_BUFFER },
		{ VIEW_DISPLAY_DEBUG_SHADOW_ATLAS, Viewport::DEBUG_DRAW_SHADOW_ATLAS },
		{ VIEW_DISPLAY_DEBUG_DIRECTIONAL_SHADOW_ATLAS, Viewport::DEBUG_DRAW_DIRECTIONAL_SHADOW_ATLAS },
		{ VIEW_DISPLAY_DEBUG_VOXEL_GI_ALBEDO, Viewport::DEBUG_DRAW_VOXEL_GI_ALBEDO },
		{ VIEW_DISPLAY_DEBUG_VOXEL_GI_LIGHTING, Viewport::DEBUG_DRAW_VOXEL_GI_LIGHTING },
		{ VIEW_DISPLAY_DEBUG_VOXEL_GI_EMISSION, Viewport::DEBUG_DRAW_VOXEL_GI_EMISSION },
		{ VIEW_DISPLAY_DEBUG_SCENE_LUMINANCE, Viewport::DEBUG_DRAW_SCENE_LUMINANCE },
		{ VIEW_DISPLAY_DEBUG_SSAO, Viewport::DEBUG_DRAW_SSAO },
		{ VIEW_DISPLAY_DEBUG_SSIL, Viewport::DEBUG_DRAW_SSIL },
		{ VIEW_DISPLAY_DEBUG_GI_BUFFER, Viewport::DEBUG_DRAW_GI_BUFFER },
		{ VIEW_DISPLAY_DEBUG_DISABLE_LOD, Viewport::DEBUG_DRAW_DISABLE_LOD },
		{ VIEW_DISPLAY_DEBUG_PSSM_SPLITS, Viewport::DEBUG_DRAW_PSSM_SPLITS },
		{ VIEW_DISPLAY_DEBUG_DECAL_ATLAS, Viewport::DEBUG_DRAW_DECAL_ATLAS },
		{ VIEW_DISPLAY_DEBUG_AREA_LIGHT_ATLAS, Viewport::DEBUG_DRAW_AREA_LIGHT_ATLAS },
		{ VIEW_DISPLAY_DEBUG_SDFGI, Viewport::DEBUG_DRAW_SDFGI },
		{ VIEW_DISPLAY_DEBUG_SDFGI_PROBES, Viewport::DEBUG_DRAW_SDFGI_PROBES },
		{ VIEW_DISPLAY_DEBUG_CLUSTER_OMNI_LIGHTS, Viewport::DEBUG_DRAW_CLUSTER_OMNI_LIGHTS },
		{ VIEW_DISPLAY_DEBUG_CLUSTER_SPOT_LIGHTS, Viewport::DEBUG_DRAW_CLUSTER_SPOT_LIGHTS },
		{ VIEW_DISPLAY_DEBUG_CLUSTER_AREA_LIGHTS, Viewport::DEBUG_DRAW_CLUSTER_AREA_LIGHTS },
		{ VIEW_DISPLAY_DEBUG_CLUSTER_DECALS, Viewport::DEBUG_DRAW_CLUSTER_DECALS },
		{ VIEW_DISPLAY_DEBUG_CLUSTER_REFLECTION_PROBES, Viewport::DEBUG_DRAW_CLUSTER_REFLECTION_PROBES },
		{ VIEW_DISPLAY_DEBUG_OCCLUDERS, Viewport::DEBUG_DRAW_OCCLUDERS },
		{ VIEW_DISPLAY_MOTION_VECTORS, Viewport::DEBUG_DRAW_MOTION_VECTORS },
		{ VIEW_DISPLAY_INTERNAL_BUFFER, Viewport::DEBUG_DRAW_INTERNAL_BUFFER },
	};

	// Any other menu entry leaves the checks of the modes as they are.
	const DisplayMode *chosen = nullptr;
	for (const DisplayMode &mode : MODES) {
		if (mode.id == in_option) {
			chosen = &mode;
		}
	}
	if (!chosen) {
		return;
	}

	PopupMenu *popup = view_display_menu->get_popup();
	for (const DisplayMode &mode : MODES) {
		const int popup_idx = popup->get_item_index(mode.id);
		if (popup_idx != -1) {
			popup->set_item_checked(popup_idx, mode.id == in_option);
		}
		const int submenu_idx = display_submenu->get_item_index(mode.id);
		if (submenu_idx != -1) {
			display_submenu->set_item_checked(submenu_idx, mode.id == in_option);
		}
	}
	viewport->set_debug_draw(chosen->draw);
}

void Entity3DEditorViewport::_menu_option(int in_option) {
	switch (in_option) {
		case VIEW_TOP:
			_set_standard_view(Math::PI / 2.0, 0, TTR("Top View."), View3DController::VIEW_TYPE_TOP);
			break;
		case VIEW_BOTTOM:
			_set_standard_view(-Math::PI / 2.0, 0, TTR("Bottom View."), View3DController::VIEW_TYPE_BOTTOM);
			break;
		case VIEW_LEFT:
			_set_standard_view(0, Math::PI / 2.0, TTR("Left View."), View3DController::VIEW_TYPE_LEFT);
			break;
		case VIEW_RIGHT:
			_set_standard_view(0, -Math::PI / 2.0, TTR("Right View."), View3DController::VIEW_TYPE_RIGHT);
			break;
		case VIEW_FRONT:
			_set_standard_view(0, 0, TTR("Front View."), View3DController::VIEW_TYPE_FRONT);
			break;
		case VIEW_REAR:
			_set_standard_view(0, Math::PI, TTR("Rear View."), View3DController::VIEW_TYPE_REAR);
			break;
		case VIEW_CENTER_TO_ORIGIN:
			view_3d_controller->cursor.pos_x = 0;
			view_3d_controller->cursor.pos_y = 0;
			view_3d_controller->cursor.pos_z = 0;
			_disable_follow_mode();
			break;
		case VIEW_CENTER_TO_SELECTION:
			focus_selection();
			break;
		case VIEW_CENTER_TO_AABB:
			focus_aabb();
			break;
		case VIEW_ALIGN_TRANSFORM_WITH_VIEW:
			_align_selection_transform_with_view();
			break;
		case VIEW_ALIGN_ROTATION_WITH_VIEW:
			_align_selection_rotation_with_view();
			break;
		case VIEW_ENVIRONMENT: {
			const bool current = !_is_view_item_checked(VIEW_ENVIRONMENT);
			if (current) {
				camera->set_environment(Ref<Resource>());
			} else {
				camera->set_environment(Entity3DEditor::get_singleton()->get_viewport_environment());
			}
			_set_view_item_checked(VIEW_ENVIRONMENT, current);
		} break;
		case VIEW_PERSPECTIVE:
			_set_projection_orthogonal(false);
			break;
		case VIEW_ORTHOGONAL:
			_set_projection_orthogonal(true);
			break;
		case VIEW_SWITCH_PERSPECTIVE_ORTHOGONAL:
			_menu_option(view_3d_controller->is_orthogonal() ? VIEW_PERSPECTIVE : VIEW_ORTHOGONAL);
			break;
		case VIEW_AUTO_ORTHOGONAL: {
			const bool current = !_is_view_item_checked(VIEW_AUTO_ORTHOGONAL);
			_set_view_item_checked(VIEW_AUTO_ORTHOGONAL, current);
			view_3d_controller->set_auto_orthogonal_allowed(current);
			_update_name();
		} break;
		case VIEW_LOCK_ROTATION:
			_set_lock_view_rotation(!_is_view_item_checked(VIEW_LOCK_ROTATION));
			break;
		case VIEW_AUDIO_LISTENER: {
			const bool current = !_is_view_item_checked(VIEW_AUDIO_LISTENER);
			viewport->set_as_audio_listener_3d(current);
			_set_view_item_checked(VIEW_AUDIO_LISTENER, current);
		} break;
		case VIEW_AUDIO_DOPPLER: {
			const bool current = !_is_view_item_checked(VIEW_AUDIO_DOPPLER);
			camera->set_doppler_tracking(current ? Camera3D::DOPPLER_TRACKING_IDLE_STEP : Camera3D::DOPPLER_TRACKING_DISABLED);
			_set_view_item_checked(VIEW_AUDIO_DOPPLER, current);
		} break;
		case VIEW_CINEMATIC_PREVIEW:
			_toggle_cinematic_preview();
			break;
		case VIEW_GIZMOS: {
			const bool current = !_is_view_item_checked(VIEW_GIZMOS);
			_set_cull_layer_visible(GIZMO_EDIT_LAYER, current);
			_set_view_item_checked(VIEW_GIZMOS, current);
		} break;
		case VIEW_TRANSFORM_GIZMO: {
			const bool current = !_is_view_item_checked(VIEW_TRANSFORM_GIZMO);
			transform_gizmo_visible = current;
			spatial_editor->update_transform_gizmo();
			_set_view_item_checked(VIEW_TRANSFORM_GIZMO, current);
		} break;
		case VIEW_HALF_RESOLUTION:
			_set_view_item_checked(VIEW_HALF_RESOLUTION, !_is_view_item_checked(VIEW_HALF_RESOLUTION));
			_update_shrink();
			break;
		case VIEW_INFORMATION:
			_set_view_item_checked(VIEW_INFORMATION, !_is_view_item_checked(VIEW_INFORMATION));
			break;
		case VIEW_FRAME_TIME:
			_set_view_item_checked(VIEW_FRAME_TIME, !_is_view_item_checked(VIEW_FRAME_TIME));
			break;
		case VIEW_GRID: {
			const bool current = !_is_view_item_checked(VIEW_GRID);
			_set_cull_layer_visible(GIZMO_GRID_LAYER, current);
			_set_view_item_checked(VIEW_GRID, current);
		} break;
		default:
			_select_display_mode(in_option);
			break;
	}
}
