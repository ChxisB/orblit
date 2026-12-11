/**************************************************************************/
/*  entity_spatial_editor_viewport_ruler.cpp                              */

#include "core/input/input.h"
#include "core/string/translation_system.h"
#include "editor/editor_data.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/scene/spatial/entity_spatial_editor_plugin.h"
#include "editor/scene/spatial/entity_spatial_editor_viewport.h"
#include "editor/scene/spatial/entity_spatial_ruler_layout.h"
#include "editor/settings/editor_settings.h"
#include "scene/resources/immediate_mesh.h"
#include "scene/spatial/camera_spatial.h"
#include "scene/ui/label.h"

namespace {

// The line is moved a little towards the camera so it does not fight the surface it lies on.
constexpr real_t LINE_CAMERA_OFFSET = 0.01;
constexpr float XRAY_ALPHA = 0.15f;

struct Leg {
	Vector3 from;
	Vector3 to;
	Color color;
};

void rebuild_line(const Ref<ImmediateMesh> &in_mesh, const Vector3 &in_from, const Vector3 &in_to) {
	in_mesh->clear_surfaces();
	in_mesh->surface_begin(Mesh::PRIMITIVE_LINES);
	in_mesh->surface_add_vertex(in_from);
	in_mesh->surface_add_vertex(in_to);
	in_mesh->surface_end();
}

void rebuild_elbow(const Ref<ImmediateMesh> &in_mesh, const Leg (&in_legs)[2], const Vector3 &in_shift) {
	in_mesh->clear_surfaces();
	in_mesh->surface_begin(Mesh::PRIMITIVE_LINES);
	for (const Leg &leg : in_legs) {
		in_mesh->surface_set_color(leg.color);
		in_mesh->surface_add_vertex(leg.from + in_shift);
		in_mesh->surface_set_color(leg.color);
		in_mesh->surface_add_vertex(leg.to + in_shift);
	}
	in_mesh->surface_end();
}

// The measuring tool and the preview node snap to the grid step of the inspector.
String format_snapped_position(const Vector3 &in_position) {
	const double snap = GET_EDITOR_SETTING("interface/inspector/default_float_step");
	return vformat("%.*v", Math::range_step_decimals(snap), in_position);
}

} //namespace

Color Entity3DEditorViewport::_get_ruler_axis_color(EntityRulerLayout::Axis in_axis) const {
	switch (in_axis) {
		case EntityRulerLayout::Axis::X:
			return get_theme_color(CACHED_NAME("axis_x_color"), EditorStringName(Editor));
		case EntityRulerLayout::Axis::Y:
			return get_theme_color(CACHED_NAME("axis_y_color"), EditorStringName(Editor));
		case EntityRulerLayout::Axis::Z:
			break;
	}
	return get_theme_color(CACHED_NAME("axis_z_color"), EditorStringName(Editor));
}

void Entity3DEditorViewport::_update_ruler() {
	const Vector3 start = ruler_start_point->get_global_position();
	const Vector3 end = ruler_end_point->get_global_position();
	const Vector3 center = (start + end) / 2;
	const Vector3 shift = (camera->get_transform().origin - center).normalized() * LINE_CAMERA_OFFSET;

	rebuild_line(geometry, start + shift, end + shift);
	rebuild_line(geometry_xray, start, end);

	float distance = start.distance_to(end);
	if (distance < 0.001) {
		distance = 0.0;
	}
	ruler_label->set_text(TranslationSystem::get_singleton()->format_number(vformat("%.3f m", distance), _get_locale()));
	ruler_label->set_position(camera->unproject_position(center) - (ruler_label->get_custom_minimum_size() / 2));

	if (!Input::get_singleton()->is_key_pressed(Key::SHIFT)) {
		triangle_mesh->clear_surfaces();
		triangle_mesh_xray->clear_surfaces();
		ruler_label_x->set_visible(false);
		ruler_label_y->set_visible(false);
		ruler_label_z->set_visible(false);
		return;
	}

	// Holding Shift splits the length into the part along each axis.
	const Vector3 delta = EntityRulerLayout::get_component_delta(start, end);
	_update_ruler_elbow(start, end, delta, shift);
	_update_ruler_component_labels(start, end, delta);
}

void Entity3DEditorViewport::_update_ruler_elbow(const Vector3 &in_start, const Vector3 &in_end, const Vector3 &in_delta, const Vector3 &in_shift) {
	const EntityRulerLayout::Elbow elbow = EntityRulerLayout::get_elbow(in_delta, in_start, in_end);
	Leg legs[2] = {
		{ in_start, elbow.corner, _get_ruler_axis_color(elbow.first) },
		{ elbow.corner, in_end, _get_ruler_axis_color(elbow.second) },
	};
	rebuild_elbow(triangle_mesh, legs, in_shift);

	for (Leg &leg : legs) {
		leg.color.a = XRAY_ALPHA;
	}
	rebuild_elbow(triangle_mesh_xray, legs, Vector3());
}

void Entity3DEditorViewport::_update_ruler_component_labels(const Vector3 &in_start, const Vector3 &in_end, const Vector3 &in_delta) {
	static const char *const LENGTH_FORMATS[3] = { "X: %.3f m", "Y: %.3f m", "Z: %.3f m" };
	const EntityRulerLayout::LabelPlan plan = EntityRulerLayout::get_label_plan(in_delta, in_start, in_end);
	Label *const labels[3] = { ruler_label_x, ruler_label_y, ruler_label_z };

	for (int i = 0; i < 3; i++) {
		const EntityRulerLayout::LabelSlot &slot = plan.slots[i];
		labels[i]->set_visible(slot.visible);
		if (!slot.visible) {
			continue;
		}

		const int axis = int(slot.axis);
		labels[i]->add_theme_color_override(SCENE_NAME(font_color), _get_ruler_axis_color(slot.axis));
		labels[i]->set_text(TranslationSystem::get_singleton()->format_number(vformat(LENGTH_FORMATS[axis], in_delta[axis]), _get_locale()));
		labels[i]->set_position(camera->unproject_position(slot.anchor) - (labels[i]->get_custom_minimum_size() / 2));
	}
}

Entity3D *Entity3DEditorViewport::_get_reposition_target() const {
	if (ruler->is_inside_stage()) {
		return ruler_start_point->is_visible() ? ruler_end_point : ruler_start_point;
	}
	const List<Entity *> &selection = editor_selection->get_top_selected_node_list();
	return selection.size() == 1 ? Object::cast_to<Entity3D>(selection.front()->get()) : nullptr;
}

void Entity3DEditorViewport::_step_collision_reposition() {
	Entity3D *target = _get_reposition_target();
	if (!target) {
		return;
	}

	const bool measuring = ruler->is_inside_stage();
	if (!measuring) {
		set_message(vformat(TTR("Translating: %s"), format_snapped_position(target->get_global_position())));
	}
	target->set_global_position(spatial_editor->snap_point(_get_instance_position(_edit.mouse_pos, target)));

	// The first move of the end point starts the measurement at the start point.
	if (measuring && !ruler_start_point->is_visible()) {
		ruler_end_point->set_global_position(ruler_start_point->get_global_position());
		ruler_start_point->set_visible(true);
		ruler_end_point->set_visible(true);
		ruler_label->set_visible(true);
		ruler_label_x->set_visible(false);
		ruler_label_y->set_visible(false);
		ruler_label_z->set_visible(false);
	}
}

void Entity3DEditorViewport::_step_preview_node() {
	if (!update_preview_node) {
		return;
	}
	if (preview_node->is_inside_stage()) {
		preview_node_pos = spatial_editor->snap_point(_get_instance_position(preview_node_viewport_pos, preview_node));
		set_message(vformat(TTR("Instantiating: %s"), format_snapped_position(preview_node_pos)));
		preview_node->set_global_transform(Transform3D(Basis(), preview_node_pos));
		if (!preview_node->is_visible()) {
			preview_node->show();
		}
	}
	update_preview_node = false;
}

void Entity3DEditorViewport::_start_ruler() {
	EditorNode::get_singleton()->get_scene_root()->add_child(ruler);
	collision_reposition = true;
}

void Entity3DEditorViewport::_stop_ruler() {
	EditorNode::get_singleton()->get_scene_root()->remove_child(ruler);
	collision_reposition = false;

	ruler_start_point->set_visible(false);
	ruler_end_point->set_visible(false);
	for (Label *label : { ruler_label, ruler_label_x, ruler_label_y, ruler_label_z }) {
		label->set_visible(false);
	}
	for (const Ref<ImmediateMesh> &mesh : { geometry, geometry_xray, triangle_mesh, triangle_mesh_xray }) {
		mesh->clear_surfaces();
	}
}

void Entity3DEditorViewport::_style_ruler_labels() {
	Control *const labels[4] = { ruler_label, ruler_label_x, ruler_label_y, ruler_label_z };
	const Ref<Font> bold = get_theme_font(CACHED_NAME("bold"), EditorStringName(EditorFonts));

	ruler_label->add_theme_color_override(SCENE_NAME(font_color), Color(1.0, 0.9, 0.0, 1.0));
	for (Control *label : labels) {
		label->add_theme_color_override("font_outline_color", Color(0.0, 0.0, 0.0, 1.0));
		label->add_theme_constant_override("outline_size", 4 * EDSCALE);
		label->add_theme_font_size_override(SCENE_NAME(font_size), 15 * EDSCALE);
		label->add_theme_font_override(SCENE_NAME(font), bold);
	}
}
