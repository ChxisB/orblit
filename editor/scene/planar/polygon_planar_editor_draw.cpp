/**************************************************************************/
/*  polygon_planar_editor_draw.cpp                                        */

#include "editor/docks/editor_dock.h"
#include "editor/scene/planar/polygon_planar_editor_plugin.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "editor/widgets/editor_zoom_widget.h"
#include "scene/planar/skeleton_planar.h"
#include "scene/ui/check_box.h"
#include "scene/ui/scroll_container.h"
#include "scene/ui/slider.h"
#include "scene/ui/spin_box.h"
#include "systems/rendering/rendering_system.h"

namespace {

// Colors of the overlay. The outline fades when custom polygons take over.
const Color OUTLINE_COLOR(0.9, 0.5, 0.5);
const Color POLYGON_LINE_COLOR(0.5, 0.5, 0.9);
const Color PREVIOUS_OUTLINE_COLOR(0.5, 0.5, 0.5);
const Color GRID_COLOR(1.0, 1.0, 1.0, 0.15);

} //namespace

void Polygon2DEditor::_canvas_draw() {
	// The dock draws only while it is on screen and has a polygon.
	const bool is_active = polygon_edit->is_visible() && _get_node() != nullptr;
	if (!is_active) {
		return;
	}
	// Only now the canvas has its final size, so the first draw centers the view.
	if (center_view_on_draw) {
		_center_view();
	}

	const Transform2D xform = _get_view().get_transform();
	_draw_background(xform);
	if (snap_show_grid) {
		_draw_snap_grid(xform);
	}

	const Vector<Vector2> points = current_mode == MODE_UV ? node->get_uv() : node->get_polygon();
	// The internal vertices are listed after the outline and are not part of it.
	const int outline_count = MAX(0, (int)points.size() - node->get_internal_vertex_count());

	_draw_outline(xform, points, outline_count);
	_draw_custom_polygons(xform, points);

	// The bone mode shows the weights of the chosen bone instead of the handles.
	Vector<float> weights;
	if (current_mode == MODE_BONES) {
		const int bone = _get_selected_bone();
		if (bone != -1 && node->get_bone_weights(bone).size() == points.size()) {
			weights = node->get_bone_weights(bone);
		}
	}
	if (!weights.is_empty()) {
		_draw_weights(xform, points, weights.ptr());
	} else {
		_draw_handles(xform, points, outline_count);
	}

	for (int i = 0; i < polygon_create.size(); i++) {
		const Vector2 from = points[polygon_create[i]];
		const Vector2 to = (i + 1) < polygon_create.size() ? points[polygon_create[i + 1]] : create_to;
		canvas->draw_line(xform.xform(from), xform.xform(to), POLYGON_LINE_COLOR, Math::round(EDSCALE));
	}

	if (selected_action == ACTION_PAINT_WEIGHT || selected_action == ACTION_CLEAR_WEIGHT) {
		_draw_bone_overlay(xform);
		canvas->draw_circle(bone_paint_pos, bone_paint_radius->get_value() * EDSCALE, Color(1, 1, 1, 0.1));
	}
}

void Polygon2DEditor::_draw_background(const Transform2D &in_xform) {
	// The texture is the background when editing the UV, when drawing a polygon, or when the polygon
	// has no matching UV. Otherwise a preview shows the polygon as the game draws it.
	const bool shows_texture = current_mode == MODE_UV || selected_action == ACTION_CREATE || node->get_polygon().is_empty() || node->get_uv().size() != node->get_polygon().size();
	if (shows_texture) {
		const Ref<Texture2D> texture = node->get_texture();
		if (texture.is_valid()) {
			const Transform2D placement = Transform2D(node->get_texture_rotation(), node->get_texture_offset()).scaled(node->get_texture_scale());
			RS::get_singleton()->canvas_item_add_set_transform(canvas->get_canvas_item(), in_xform * placement.affine_inverse());
			canvas->draw_texture(texture, Point2());
			RS::get_singleton()->canvas_item_add_set_transform(canvas->get_canvas_item(), Transform2D());
		}
		preview_polygon->hide();
		return;
	}

	preview_polygon->set_transform(in_xform);
	// The internal vertices come after the polygon, because their count is limited by its size.
	preview_polygon->set_polygon(node->get_polygon());
	preview_polygon->set_uv(node->get_uv());
	preview_polygon->set_internal_vertex_count(node->get_internal_vertex_count());
	// Custom polygons are drawn by the editor while one is added.
	preview_polygon->set_polygons(selected_action == ACTION_ADD_POLYGON ? Array() : node->get_polygons());
	// The preview copies every property that changes how the polygon looks.
	preview_polygon->set_invert(node->get_invert());
	preview_polygon->set_invert_border(node->get_invert_border());
	preview_polygon->set_texture(node->get_texture());
	preview_polygon->set_texture_offset(node->get_texture_offset());
	preview_polygon->set_texture_rotation(node->get_texture_rotation());
	preview_polygon->set_texture_scale(node->get_texture_scale());
	preview_polygon->set_texture_filter(node->get_texture_filter_in_tree());
	preview_polygon->set_texture_repeat(node->get_texture_repeat_in_tree());
	preview_polygon->show();
}

void Polygon2DEditor::_draw_snap_grid(const Transform2D &in_xform) {
	const Transform2D inverse = in_xform.affine_inverse();
	const Size2 size = canvas->get_size();
	const real_t width = Math::round(EDSCALE);

	// A line is drawn wherever the pixel column or row starts a new grid cell.
	if (snap_step.x != 0) {
		int last_cell = 0;
		for (int x = 0; x < size.width; x++) {
			const int cell = Math::fast_ftoi(Math::floor((inverse.xform(Vector2(x, 0)).x - snap_offset.x) / snap_step.x));
			if (x > 0 && cell != last_cell) {
				canvas->draw_line(Point2(x, 0), Point2(x, size.height), GRID_COLOR, width);
			}
			last_cell = cell;
		}
	}
	if (snap_step.y != 0) {
		int last_cell = 0;
		for (int y = 0; y < size.height; y++) {
			const int cell = Math::fast_ftoi(Math::floor((inverse.xform(Vector2(0, y)).y - snap_offset.y) / snap_step.y));
			if (y > 0 && cell != last_cell) {
				canvas->draw_line(Point2(0, y), Point2(size.width, y), GRID_COLOR, width);
			}
			last_cell = cell;
		}
	}
}

void Polygon2DEditor::_draw_outline(const Transform2D &in_xform, const Vector<Vector2> &in_points, int in_outline_count) {
	Color line_color = OUTLINE_COLOR;
	if (node->get_polygons().size() || polygon_create.size()) {
		line_color.a *= 0.25; // Custom polygons draw their own lines, so the outline steps back.
	}
	const real_t width = Math::round(EDSCALE);
	const bool shows_previous = is_dragging && current_action == ACTION_EDIT_POINT && GET_EDITOR_SETTING("editors/polygon_editor/show_previous_outline");

	for (int i = 0; i < in_points.size(); i++) {
		const int next = in_outline_count > 0 ? (i + 1) % in_outline_count : 0;
		if (i < in_outline_count && shows_previous) {
			canvas->draw_line(in_xform.xform(editing_points[i]), in_xform.xform(editing_points[next]), PREVIOUS_OUTLINE_COLOR, width);
		}

		// The last line of a polygon that is being drawn ends at the pointer.
		Vector2 next_point = in_points[next];
		if (is_creating && i == in_points.size() - 1) {
			next_point = create_to;
		}
		if (i < in_outline_count) {
			canvas->draw_line(in_xform.xform(in_points[i]), in_xform.xform(next_point), line_color, width);
		}
	}
}

void Polygon2DEditor::_draw_custom_polygons(const Transform2D &in_xform, const Vector<Vector2> &in_points) {
	const Array polygons = node->get_polygons();
	Color fill_color = POLYGON_LINE_COLOR;
	fill_color.a *= 0.5;

	for (int i = 0; i < polygons.size(); i++) {
		const Vector<int> indices = polygons[i];
		Vector<Vector2> outline;
		for (int j = 0; j < indices.size(); j++) {
			const int index = indices[j];
			if (index < 0 || index >= in_points.size()) {
				continue;
			}
			outline.push_back(in_xform.xform(in_points[index]));

			const int next_index = indices[(j + 1) % indices.size()];
			if (next_index < 0 || next_index >= in_points.size()) {
				continue;
			}
			canvas->draw_line(in_xform.xform(in_points[index]), in_xform.xform(in_points[next_index]), POLYGON_LINE_COLOR, Math::round(EDSCALE));
		}
		if (indices.size() >= 3) {
			canvas->draw_colored_polygon(outline, fill_color);
		}
	}
}

void Polygon2DEditor::_draw_weights(const Transform2D &in_xform, const Vector<Vector2> &in_points, const float *in_weights) {
	for (int i = 0; i < in_points.size(); i++) {
		const Vector2 position = in_xform.xform(in_points[i]);
		const float weight = in_weights[i];
		canvas->draw_rect(Rect2(position - Vector2(2, 2) * EDSCALE, Vector2(5, 5) * EDSCALE), Color(weight, weight, weight, 1.0), Math::round(EDSCALE));
	}
}

void Polygon2DEditor::_draw_handles(const Transform2D &in_xform, const Vector<Vector2> &in_points, int in_outline_count) {
	// All UV points are sharp, so the sharp handle icon fits.
	const Ref<Texture2D> handle = get_editor_theme_icon(CACHED_NAME("EditorPathSharpHandle"));
	const Vector2 half_size = handle->get_size() * 0.5;

	const Color outline_tint(1, 1, 1);
	const Color outline_hovered(0.65, 0.65, 0.65);
	const Color internal_tint(0.6, 0.8, 1);
	const Color internal_hovered(0.35, 0.55, 0.75);

	for (int i = 0; i < in_points.size(); i++) {
		const bool internal = i >= in_outline_count;
		// The internal vertices also light up while they are the ones to remove.
		const bool hovered = i == hovered_point && (internal || selected_action != ACTION_REMOVE_INTERNAL);
		const Color tint = internal ? (hovered ? internal_hovered : internal_tint) : (hovered ? outline_hovered : outline_tint);
		canvas->draw_texture(handle, in_xform.xform(in_points[i]) - half_size, tint);
	}
}

void Polygon2DEditor::_draw_bone_line(const Transform2D &in_xform, const Transform2D &in_from, const Transform2D &in_to, bool in_current) {
	const Color color = in_current ? Color(1, 1, 1) : Color(0.5, 0.5, 0.5);
	const Vector2 from = in_xform.xform(in_from.get_origin());
	const Vector2 to = in_xform.xform(in_to.get_origin());
	// A dark line under a lighter one makes the bone stand out on any texture.
	canvas->draw_line(from, to, Color(0, 0, 0), Math::round((in_current ? 5 : 4) * EDSCALE));
	canvas->draw_line(from, to, color, Math::round((in_current ? 3 : 2) * EDSCALE));
}

void Polygon2DEditor::_draw_bone_overlay(const Transform2D &in_xform) {
	const int selected = _get_selected_bone();
	const EntityPath selected_path = selected != -1 ? node->get_bone_path(selected) : EntityPath();

	Skeleton2D *skeleton = Object::cast_to<Skeleton2D>(node->get_entity_or_null(node->get_skeleton()));
	if (!skeleton) {
		return;
	}

	const Transform2D skeleton_xform = node->get_global_transform().affine_inverse().translated(-node->get_offset()) * skeleton->get_global_transform();
	const int bone_count = skeleton->get_bone_count();
	for (int i = 0; i < bone_count; i++) {
		Bone2D *bone = skeleton->get_bone(i);
		const bool has_no_rest_pose = bone->get_rest() == Transform2D(0, 0, 0, 0, 0, 0);
		if (has_no_rest_pose) {
			continue;
		}

		const bool current = selected_path == skeleton->get_path_to(bone);
		const Transform2D bone_xform = skeleton_xform * bone->get_skeleton_rest();

		// A bone is drawn to each child bone, or along its own length when it has none.
		bool found_child = false;
		for (int j = 0; j < bone->get_child_count(); j++) {
			Bone2D *child = Object::cast_to<Bone2D>(bone->get_child(j));
			if (child) {
				found_child = true;
				_draw_bone_line(in_xform, bone_xform, bone_xform * child->get_transform(), current);
			}
		}
		if (!found_child) {
			_draw_bone_line(in_xform, bone_xform, bone_xform * Transform2D(0, Vector2(bone->get_length(), 0)).rotated(bone->get_bone_angle()), current);
		}
	}
}
