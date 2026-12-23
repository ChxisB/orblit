/**************************************************************************/
/*  texture_region_editor_draw.cpp                                        */

#include "core/object/callable_mp.h"
#include "editor/editor_string_names.h"
#include "editor/scene/texture/texture_region_editor_plugin.h"
#include "editor/themes/editor_scale.h"
#include "scene/resources/texture.h"
#include "scene/ui/panel_container.h"
#include "scene/ui/scroll_bar.h"
#include "systems/rendering/rendering_system.h"

namespace {

// Hides a bar whose whole range fits in one page. Returns whether it shows.
bool fit_scroll_bar(ScrollBar *p_bar, const Vector2 &p_range, real_t p_page, real_t p_value) {
	p_bar->set_min(p_range.x);
	p_bar->set_max(p_range.y);
	if (Math::abs(p_range.x - p_range.y) <= p_page) {
		p_bar->hide();
		return false;
	}
	p_bar->show();
	p_bar->set_page(p_page);
	p_bar->set_value(p_value);
	return true;
}

} // namespace

Transform2D TextureRegionEditor::_get_view_transform() const {
	return Transform2D(Vector2(zoom, 0), Vector2(0, zoom), -view_offset * zoom);
}

void TextureRegionEditor::_queue_redraws() {
	preview->queue_redraw();
	overlay->queue_redraw();
}

void TextureRegionEditor::_draw_preview() {
	const Ref<Texture2D> texture = target.get_texture();
	if (texture.is_null()) {
		return;
	}

	RenderingSystem *renderer = RS::get_singleton();
	const RID canvas_item = preview->get_canvas_item();
	renderer->canvas_item_add_set_transform(canvas_item, _get_view_transform());
	// The outline shows where the texture ends when its border is transparent.
	preview->draw_rect(Rect2(Point2(), texture->get_size()), Color(0.5, 0.5, 0.5, 0.5), false);
	preview->draw_texture(texture, Point2());
	renderer->canvas_item_add_set_transform(canvas_item, Transform2D());
}

void TextureRegionEditor::_draw_overlay() {
	const Ref<Texture2D> texture = target.get_texture();
	if (texture.is_null()) {
		return;
	}

	const Transform2D view = _get_view_transform();
	if (snap_mode == SNAP_GRID) {
		_draw_grid(view);
	} else if (snap_mode == SNAP_AUTOSLICE) {
		_draw_islands(view);
	}

	_update_scrollbars(_draw_region_frame(view, texture->get_size()));

	// After the scroll bars, which can move the view.
	if (target.has_margins()) {
		_draw_margins(view);
	}
}

// A line where one grid cell ends, or a band as wide as the separation.
void TextureRegionEditor::_draw_grid(const Transform2D &p_view) {
	Color color = get_theme_color(CACHED_NAME("mono_color"), EditorStringName(Editor));
	color.a *= 0.15;
	const Transform2D to_texture = p_view.affine_inverse();
	const Size2 overlay_size = overlay->get_size();

	for (int axis = 0; axis < 2; axis++) {
		if (grid.step[axis] == 0) {
			continue;
		}
		const real_t separation = grid.separation[axis];
		int last_cell = 0;
		for (int i = 0; i < overlay_size[axis] + separation; i++) {
			Point2 on_screen;
			on_screen[axis] = i;
			const int cell = Math::fast_ftoi(Math::floor((to_texture.xform(on_screen)[axis] - grid.offset[axis]) / (grid.step[axis] + separation)));
			const bool boundary = i > 0 && cell != last_cell;
			last_cell = cell;
			if (!boundary) {
				continue;
			}
			if (separation == 0) {
				Point2 end = on_screen;
				end[1 - axis] = overlay_size[1 - axis];
				overlay->draw_line(on_screen, end, color);
			} else {
				Rect2 band;
				band.position[axis] = i - separation * zoom;
				band.size[axis] = separation * zoom;
				band.size[1 - axis] = overlay_size[1 - axis];
				overlay->draw_rect(band, color);
			}
		}
	}
}

void TextureRegionEditor::_draw_islands(const Transform2D &p_view) {
	const Vector2 shift = view_offset * zoom;
	for (const Rect2 &island : islands) {
		Vector2 corners[4];
		TextureRegionGeometry::get_corners(island, corners);
		for (int i = 0; i < 4; i++) {
			const Point2 from = p_view.basis_xform(corners[i]) - shift;
			const Point2 to = p_view.basis_xform(corners[(i + 1) % 4]) - shift;
			overlay->draw_line(from, to, Color(0.3, 0.7, 1, 1), 2);
		}
	}
}

Rect2 TextureRegionEditor::_draw_region_frame(const Transform2D &p_view, const Size2 &p_texture_size) {
	const Ref<Texture2D> handle = get_editor_theme_icon(CACHED_NAME("EditorHandle"));
	const Color color = get_theme_color(CACHED_NAME("mono_color"), EditorStringName(Editor));
	const Vector2 shift = view_offset * zoom;
	const Vector2 half_icon = handle->get_size() / 2;
	const real_t reach = handle->get_size().width / 2;

	Vector2 corners[4];
	TextureRegionGeometry::get_corners(region, corners);
	Rect2 scroll_area(Point2(), p_texture_size);
	for (Vector2 &corner : corners) {
		scroll_area.expand_to(corner);
		corner = p_view.basis_xform(corner);
	}

	for (int i = 0; i < 4; i++) {
		const Vector2 corner = corners[i];
		const Vector2 next = corners[(i + 1) % 4];
		const Vector2 previous = corners[(i + 3) % 4];
		overlay->draw_line(corner - shift, next - shift, color, 2);
		// Sliced islands are picked whole, so they need no handles.
		if (snap_mode == SNAP_AUTOSLICE) {
			continue;
		}
		const Vector2 outwards = ((corner - previous).normalized() + (corner - next).normalized()).normalized() * (Math::SQRT2 * reach);
		const Vector2 to_middle = (next - corner) / 2 + (next - corner).orthogonal().normalized() * reach;
		overlay->draw_texture(handle, (corner + outwards - half_icon).floor() - shift);
		overlay->draw_texture(handle, (corner + to_middle - half_icon).floor() - shift);
	}
	return scroll_area;
}

void TextureRegionEditor::_draw_margins(const Transform2D &p_view) {
	const Vector2 shift = view_offset * zoom;
	const Point2 top_left = p_view.basis_xform(region.position) - shift;
	const Point2 bottom_right = p_view.basis_xform(region.get_end()) - shift;

	for (int i = 0; i < TextureRegionGeometry::MARGIN_COUNT; i++) {
		const int axis = TextureRegionGeometry::margin_axis(i);
		const Point2 edge = i % 2 == 0 ? top_left : bottom_right;
		// The line runs across the whole overlay.
		Point2 from;
		from[axis] = edge[axis] + TextureRegionGeometry::margin_sign(i) * target.get_margin(TextureRegionGeometry::MARGIN_SIDES[i]) * zoom;
		Point2 to = from;
		to[1 - axis] = overlay->get_size()[1 - axis];
		_draw_dashed_line(from, to);
	}
}

void TextureRegionEditor::_draw_dashed_line(const Point2 &p_from, const Point2 &p_to) {
	const Vector2 dash = (p_to - p_from).normalized() * 10;
	const int width = Math::round(2 * EDSCALE);
	const Color color = get_theme_color(CACHED_NAME("mono_color"), EditorStringName(Editor));

	// A faint line in the opposite color keeps the dashes visible on any texture.
	overlay->draw_line(p_from, p_to, color.inverted() * Color(1, 1, 1, 0.5), width);
	for (Point2 at = p_from; at.distance_squared_to(p_to) > 200; at += dash * 2) {
		overlay->draw_line(at, at + dash, color, width);
	}
}

void TextureRegionEditor::_update_scrollbars(Rect2 p_area) {
	// A page of spare room on every side lets the texture be panned off center.
	const Size2 page = overlay->get_size() / zoom;
	p_area.position -= page;
	p_area.size += page * 2;
	const Point2 end = p_area.position + p_area.size;
	ScrollBar *across = scroll_bars[Vector2::AXIS_X];
	ScrollBar *down = scroll_bars[Vector2::AXIS_Y];

	updating_scroll = true;
	fit_scroll_bar(across, Vector2(p_area.position.x, end.x), page.x, view_offset.x);
	if (!fit_scroll_bar(down, Vector2(p_area.position.y, end.y), page.y, view_offset.y)) {
		view_offset.y = p_area.position.y;
	}
	// Each bar stops short of the other one.
	across->set_anchor_and_offset(SIDE_RIGHT, Control::ANCHOR_END, down->is_visible() ? -down->get_combined_minimum_size().width : 0);
	down->set_anchor_and_offset(SIDE_BOTTOM, Control::ANCHOR_END, across->is_visible() ? -across->get_combined_minimum_size().height : 0);
	updating_scroll = false;

	if (center_requested && across->get_min() < 0) {
		for (ScrollBar *bar : scroll_bars) {
			bar->set_value((bar->get_min() + bar->get_max() - bar->get_page()) / 2);
		}
		// Deferred so the view catches up once the bars have their new values.
		member_callable(this, &TextureRegionEditor::_pan).call_deferred(Vector2(1, 0), Ref<InputEvent>());
		member_callable(this, &TextureRegionEditor::_scroll_changed).call_deferred(0.0);
		center_requested = false;
	}
}
