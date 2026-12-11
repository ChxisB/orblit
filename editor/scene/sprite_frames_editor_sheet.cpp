/**************************************************************************/
/*  sprite_frames_editor_sheet.cpp                                        */

#include "core/input/input.h"
#include "core/io/resource_loader.h"
#include "core/object/callable_mp.h"
#include "core/string/translation_system.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/scene/sprite_frames_editor_plugin.h"
#include "editor/scene/sprite_frames_editor_undo.h"
#include "editor/themes/editor_scale.h"
#include "editor/widgets/editor_file_dialog.h"
#include "scene/resources/atlas_texture.h"
#include "scene/ui/option_button.h"

namespace SpriteSheetPaint {

struct GridPaint {
	Control *canvas;
	Point2 origin;
	Size2 gap;
	Size2 cell;
	Size2 total;
	Size2i count;
	Size2i separation;
};

// Draws the lines that run along `axis`. Axis 0 gives the vertical lines, axis 1 the horizontal ones.
void paint_grid_axis(const GridPaint &grid, int axis) {
	const Color line_color(1, 1, 1, 0.3);
	const Color shadow_color(0, 0, 0, 0.3);
	const int other = 1 - axis;

	Vector2 across;
	across[axis] = 1;
	Vector2 along;
	along[other] = 1;
	const Vector2 extent = along * grid.total[other];

	const auto shadowed_line = [&](const Point2 &from) {
		grid.canvas->draw_line(from, from + extent, line_color);
		grid.canvas->draw_line(from + across, from + extent + across, shadow_color);
	};

	shadowed_line(grid.origin);
	for (int i = 0; i < grid.count[axis] - 1; i++) {
		const Point2 start = grid.origin + across * (i * grid.gap[axis] + (i + 1) * grid.cell[axis]);
		if (grid.separation[axis] == 0) {
			shadowed_line(start);
		} else {
			grid.canvas->draw_rect(Rect2(start, across * grid.gap[axis] + extent), line_color);
		}
	}
	shadowed_line(grid.origin + across * grid.total[axis]);
}

} // namespace SpriteSheetPaint

Size2i SpriteFramesEditor::_get_frame_count() const {
	return Size2i(sheet.columns->get_value(), sheet.rows->get_value());
}

Size2i SpriteFramesEditor::_get_frame_size() const {
	return Size2i(sheet.size_x->get_value(), sheet.size_y->get_value());
}

Size2i SpriteFramesEditor::_get_offset() const {
	return Size2i(sheet.offset_x->get_value(), sheet.offset_y->get_value());
}

Size2i SpriteFramesEditor::_get_separation() const {
	return Size2i(sheet.separation_x->get_value(), sheet.separation_y->get_value());
}

SpriteSheetRules::Grid SpriteFramesEditor::_sheet_grid() const {
	return { _get_frame_count(), _get_frame_size(), _get_offset(), _get_separation() };
}

void SpriteFramesEditor::_open_sprite_sheet() {
	_fill_texture_filters(sheet.picker);
	sheet.picker->popup_file_dialog();
}

void SpriteFramesEditor::_prepare_sprite_sheet(const String &in_file) {
	Ref<Texture2D> texture = ResourceLoader::load(in_file);
	if (texture.is_null()) {
		EditorNode::get_singleton()->show_warning(TTR("Unable to load images"));
		RETURN_IF(texture.is_null());
	}
	sheet_selection.reset();

	const bool first_open = sheet.preview->get_texture().is_null();
	const bool is_new = texture != sheet.preview->get_texture();
	sheet.preview->set_texture(texture);
	if (is_new) {
		_adopt_sheet_texture(texture, first_open);
	}

	sheet.dialog->popup_centered_ratio(0.65);
}

void SpriteFramesEditor::_adopt_sheet_texture(const Ref<Texture2D> &in_texture, bool in_first_open) {
	const Size2i size = in_texture->get_size();
	// Clamping a value fires its callback, so the order of these limits decides what the callbacks see.
	const struct {
		SpinBox *spin;
		int limit;
	} limits[] = {
		{ sheet.size_x, size.x },
		{ sheet.size_y, size.y },
		{ sheet.separation_x, size.x },
		{ sheet.separation_y, size.y },
		{ sheet.offset_x, size.x },
		{ sheet.offset_y, size.y },
	};
	for (const auto &entry : limits) {
		entry.spin->set_max(entry.limit);
	}

	// A texture of another size starts from a 4 by 4 grid.
	if (size != previous_texture_size) {
		dominant_param = PARAM_FRAME_COUNT;
		updating_split_settings = true;
		_apply_sheet_counts(size, Size2i(4, 4));
		updating_split_settings = false;
	}
	previous_texture_size = size;

	if (!in_first_open) {
		_sheet_zoom_fit();
		return;
	}
	// The dialog has no size before it is shown, so fitting waits until it gets focus.
	_sheet_zoom_reset();
	sheet.dialog->connect(SCENE_NAME(focus_entered), member_callable(this, &SpriteFramesEditor::_sheet_zoom_fit), CONNECT_ONE_SHOT);
}

void SpriteFramesEditor::_apply_sheet_counts(const Size2i &in_texture_size, const Size2i &in_counts) {
	const Size2i frame_size = in_texture_size / in_counts;
	sheet.columns->set_value(in_counts.x);
	sheet.rows->set_value(in_counts.y);
	sheet.size_x->set_value(frame_size.x);
	sheet.size_y->set_value(frame_size.y);
	sheet.separation_x->set_value(0);
	sheet.separation_y->set_value(0);
	sheet.offset_x->set_value(0);
	sheet.offset_y->set_value(0);
}

void SpriteFramesEditor::_auto_slice_sprite_sheet() {
	if (updating_split_settings) {
		return;
	}
	updating_split_settings = true;
	const Ref<Texture2D> texture = sheet.preview->get_texture();
	_apply_sheet_counts(texture->get_size(), _estimate_sprite_sheet_size(texture));
	updating_split_settings = false;
	_reset_sheet_selection();
}

Size2i SpriteFramesEditor::_estimate_sprite_sheet_size(const Ref<Texture2D> in_texture) {
	Ref<Image> image = in_texture->get_image();
	if (image->is_compressed()) {
		image = image->duplicate();
		// An unreadable image gets the same grid as one with no frames to find.
		RETURN_VALUE_IF(image->decompress() != OK, Size2i(4, 4));
	}
	return SpriteSheetRules::estimate_frame_counts(image);
}

void SpriteFramesEditor::_reset_sheet_selection() {
	sheet_selection.reset();
	sheet.preview->queue_redraw();
}

void SpriteFramesEditor::_sheet_spin_changed(double in_value, int in_dominant_param) {
	if (updating_split_settings) {
		return;
	}
	updating_split_settings = true;

	if (in_dominant_param != PARAM_USE_CURRENT) {
		dominant_param = in_dominant_param;
	}
	const Size2i texture_size = sheet.preview->get_texture()->get_size();
	const Size2i area = texture_size - _get_offset();
	if (dominant_param == PARAM_SIZE) {
		_limit_sheet_by_size(texture_size, area);
	} else if (dominant_param == PARAM_FRAME_COUNT) {
		_limit_sheet_by_count(texture_size, area);
	}

	updating_split_settings = false;
	_reset_sheet_selection();
}

void SpriteFramesEditor::_limit_sheet_by_size(const Size2i &in_texture_size, const Size2i &in_area) {
	const Size2i frame_size = _get_frame_size();
	const Size2i offset_max = SpriteSheetRules::offset_limit(in_texture_size, frame_size);
	sheet.offset_x->set_max(offset_max.x);
	sheet.offset_y->set_max(offset_max.y);
	const Size2i separation_max = SpriteSheetRules::separation_limit_for_size(in_area, frame_size);
	sheet.separation_x->set_max(separation_max.x);
	sheet.separation_y->set_max(separation_max.y);

	// The limits above can clamp the separation, so it is read afterwards.
	const Size2i counts = SpriteSheetRules::count_for_size(in_area, frame_size, _get_separation());
	sheet.columns->set_value(counts.x);
	sheet.rows->set_value(counts.y);
}

void SpriteFramesEditor::_limit_sheet_by_count(const Size2i &in_texture_size, const Size2i &in_area) {
	const Size2i counts = _get_frame_count();
	const Size2i offset_max = SpriteSheetRules::offset_limit(in_texture_size, counts);
	sheet.offset_x->set_max(offset_max.x);
	sheet.offset_y->set_max(offset_max.y);
	const Size2i separation_max = SpriteSheetRules::separation_limit_for_count(in_area, counts);
	sheet.separation_x->set_max(separation_max.x);
	sheet.separation_y->set_max(separation_max.y);

	const Size2i frame_size = SpriteSheetRules::size_for_count(in_area, counts, _get_separation());
	sheet.size_x->set_value(frame_size.x);
	sheet.size_y->set_value(frame_size.y);
}

void SpriteFramesEditor::_sheet_preview_draw() {
	_draw_sheet_grid();

	Button *ok = sheet.dialog->get_ok_button();
	if (sheet_selection.is_empty()) {
		ok->set_disabled(true);
		sheet.dialog->set_ok_button_text(TTRC("No Frames Selected"));
		return;
	}
	_draw_sheet_selection();
	ok->set_disabled(false);
	sheet.dialog->set_ok_button_text(vformat(TTR("Add %d Frame(s)"), sheet_selection.size()));
}

void SpriteFramesEditor::_draw_sheet_grid() {
	const Size2i counts = _get_frame_count();
	SpriteSheetPaint::GridPaint grid;
	grid.canvas = sheet.preview;
	grid.origin = Size2(_get_offset()) * sheet_zoom.level;
	grid.gap = Size2(_get_separation()) * sheet_zoom.level;
	grid.cell = Size2(_get_frame_size()) * sheet_zoom.level;
	grid.total = grid.cell * counts + grid.gap * (counts - Size2i(1, 1));
	grid.count = counts;
	grid.separation = _get_separation();

	SpriteSheetPaint::paint_grid_axis(grid, 0);
	SpriteSheetPaint::paint_grid_axis(grid, 1);
}

void SpriteFramesEditor::_draw_sheet_selection() {
	const SpriteSheetRules::Grid grid = _sheet_grid();
	const Size2 gap = Size2(grid.separation) * sheet_zoom.level;
	const Size2 cell = Size2(grid.frame_size) * sheet_zoom.level;
	const Point2 origin = Size2(grid.offset) * sheet_zoom.level;
	const Color accent = get_theme_color("accent_color", EditorStringName(Editor));
	const Color black(0, 0, 0, 1);

	const Ref<Font> font = get_theme_font(CACHED_NAME("bold"), EditorStringName(EditorFonts));
	const int font_size = get_theme_font_size(CACHED_NAME("bold_size"), EditorStringName(EditorFonts));

	// A frame is framed from the outside in with these colors, one pixel per ring.
	const Color rings[] = { black, black, accent, accent, black, black };
	const Vector<int> &order = sheet_selection.ordered(SpriteSheetRules::FrameOrder(sheet.order->get_selected_id()), grid.count);
	for (int rank = 0; rank < order.size(); rank++) {
		const Point2 cell_pos = Point2(order[rank] % grid.count.x, order[rank] / grid.count.x);
		const Point2 pos = origin + cell_pos * (cell + gap);
		sheet.preview->draw_rect(Rect2(pos + Size2(5, 5), cell - Size2(10, 10)), Color(0, 0, 0, 0.35), true);
		for (int ring = 0; ring < 6; ring++) {
			sheet.preview->draw_rect(Rect2(pos + Size2(ring, ring), cell - Size2(ring, ring) * 2), rings[ring], false);
		}

		const String label = itos(rank);
		const Vector2 label_size = font->get_string_size(label, HORIZONTAL_ALIGNMENT_LEFT, -1, font_size);
		// Labels that do not fit the frame are left out.
		if (label_size.x + 6 >= cell.x || label_size.y / 2 + 10 >= cell.y) {
			continue;
		}
		const Point2 baseline = pos + Size2(5, 7) + Size2(0, label_size.y / 2);
		sheet.preview->draw_string_outline(font, baseline, label, HORIZONTAL_ALIGNMENT_LEFT, label_size.x, font_size, 1, black);
		sheet.preview->draw_string(font, baseline, label, HORIZONTAL_ALIGNMENT_LEFT, label_size.x, font_size, Color(1, 1, 1));
	}
}

void SpriteFramesEditor::_sheet_preview_input(const Ref<InputEvent> &in_event) {
	const Ref<InputEventMouseButton> button = in_event;
	if (button.is_valid()) {
		_sheet_press(button);
	}
	const Ref<InputEventMouseMotion> motion = in_event;
	if (motion.is_valid() && motion->get_button_mask().has_flag(MouseButtonMask::LEFT)) {
		_sheet_drag(motion);
	}
}

void SpriteFramesEditor::_sheet_press(const Ref<InputEventMouseButton> &in_event) {
	if (in_event->get_button_index() != MouseButton::LEFT) {
		return;
	}
	if (!in_event->is_pressed()) {
		sheet_selection.release_hold();
		return;
	}

	const int index = _sheet_grid().cell_at(in_event->get_position() / sheet_zoom.level);
	if (index != -1) {
		if (in_event->is_shift_pressed() && sheet_selection.last_index() >= 0) {
			sheet_selection.pick_range(index, in_event->is_command_or_control_pressed());
		} else {
			sheet_selection.pick(index);
		}
	}
	if (sheet_selection.last_index() != index || index != -1) {
		sheet_selection.remember(index);
		sheet.preview->queue_redraw();
	}
}

void SpriteFramesEditor::_sheet_drag(const Ref<InputEventMouseMotion> &in_event) {
	const int index = _sheet_grid().cell_at(in_event->get_position() / sheet_zoom.level);
	if (index == -1 || !sheet_selection.pick_unheld(index)) {
		return;
	}
	sheet_selection.remember(index);
	sheet.preview->queue_redraw();
}

void SpriteFramesEditor::_sheet_scroll_input(const Ref<InputEvent> &in_event) {
	// Zooming is handled here, on the scroll area, so it works with the pointer anywhere
	// in the view and not only over the texture. It checks Ctrl on purpose, because macOS users expect Ctrl as well.
	const Ref<InputEventMouseButton> wheel = in_event;
	if (wheel.is_valid() && wheel->is_pressed() && wheel->is_ctrl_pressed()) {
		const MouseButton which = wheel->get_button_index();
		if (which == MouseButton::WHEEL_UP || which == MouseButton::WHEEL_DOWN) {
			_sheet_zoom_on_position(which == MouseButton::WHEEL_UP ? ZOOM_STEP : 1 / ZOOM_STEP, wheel->get_position());
			// The scroll area would also scroll if it saw the wheel event.
			sheet.scroll->accept_event();
		}
	}

	const Ref<InputEventMouseMotion> pan = in_event;
	if (pan.is_valid() && pan->get_button_mask().has_flag(MouseButtonMask::MIDDLE)) {
		const Vector2 dragged = Input::get_singleton()->warp_mouse_motion(pan, sheet.scroll->get_global_rect());
		sheet.scroll->set_h_scroll(sheet.scroll->get_h_scroll() - dragged.x);
		sheet.scroll->set_v_scroll(sheet.scroll->get_v_scroll() - dragged.y);
	}
}

void SpriteFramesEditor::_sheet_add_frames() {
	const SpriteSheetRules::Grid grid = _sheet_grid();
	const Ref<Texture2D> atlas = sheet.preview->get_texture();
	const int first_new = frames->get_frame_count(edited_anim);

	SpriteFramesUndo undo(this, frames.ptr());
	undo.begin(TTR("Add Frame"));
	const auto order = SpriteSheetRules::FrameOrder(sheet.order->get_selected_id());
	for (const int index : sheet_selection.ordered(order, grid.count)) {
		Ref<AtlasTexture> region;
		region.instantiate();
		region->set_atlas(atlas);
		region->set_region(grid.region_of(index));

		undo.do_frames("add_frame", edited_anim, region, 1.0, -1);
		undo.undo_frames("remove_frame", edited_anim, first_new);
	}
	undo.commit();
}

void SpriteFramesEditor::_sheet_order_selected(int in_option) {
	sheet_selection.invalidate_order();
	sheet.preview->queue_redraw();
}

void SpriteFramesEditor::_sheet_select_all_frames() {
	sheet_selection.pick_all(int(sheet.columns->get_value() * sheet.rows->get_value()));
	sheet.preview->queue_redraw();
}

void SpriteFramesEditor::_sheet_clear_all_frames() {
	sheet_selection.clear();
	sheet.preview->queue_redraw();
}

void SpriteFramesEditor::_toggle_show_settings() {
	sheet.settings->set_visible(!sheet.settings->is_visible());
	_update_show_settings();
}

void SpriteFramesEditor::_update_show_settings() {
	// The arrow points away from the panel, and the panel sits on the other side in right to left layouts.
	const bool points_forward = sheet.settings->is_visible() != is_layout_rtl();
	sheet.toggle_settings->set_button_icon(get_editor_theme_icon(points_forward ? "Forward" : "Back"));
}

void SpriteFramesEditor::_sheet_update_zoom_label() {
	TranslationSystem *translation = TranslationSystem::get_singleton();
	const String locale = translation->get_tool_locale();
	const double percent = SpriteSheetRules::displayed_percent(sheet_zoom.level, EDSCALE);
	sheet.zoom_reset->set_text(translation->format_number(rtos(percent), locale) + " " + translation->get_percent_sign(locale));
}

void SpriteFramesEditor::_sheet_apply_zoom() {
	const Size2 texture_size = sheet.preview->get_texture()->get_size();
	sheet.preview->set_custom_minimum_size(texture_size * sheet_zoom.level);
	_sheet_update_zoom_label();
}

void SpriteFramesEditor::_sheet_zoom_on_position(float in_zoom, const Vector2 &in_position) {
	const float previous = sheet_zoom.level;
	sheet_zoom.level = CLAMP(previous * in_zoom, sheet_zoom.least, sheet_zoom.most);
	_sheet_apply_zoom();

	// Keeps the point under the pointer where it was.
	const Vector2 scrolled = Vector2(sheet.scroll->get_h_scroll(), sheet.scroll->get_v_scroll());
	const Vector2 target = (scrolled + in_position) / previous * sheet_zoom.level - in_position;
	sheet.scroll->set_h_scroll(target.x);
	sheet.scroll->set_v_scroll(target.y);
}

void SpriteFramesEditor::_sheet_zoom_in() {
	_sheet_zoom_on_position(ZOOM_STEP, Vector2());
}

void SpriteFramesEditor::_sheet_zoom_out() {
	_sheet_zoom_on_position(1 / ZOOM_STEP, Vector2());
}

void SpriteFramesEditor::_sheet_zoom_reset() {
	// Matches the editor scale, but never shrinks below 100% or pixel art turns blurry.
	sheet_zoom.level = MAX(1.0f, EDSCALE);
	_sheet_apply_zoom();
}

void SpriteFramesEditor::_sheet_zoom_fit() {
	const Size2 texture_size = sheet.preview->get_texture()->get_size();
	sheet_zoom.level = CLAMP(SpriteSheetRules::fit_zoom(sheet.scroll->get_size(), texture_size), sheet_zoom.least, sheet_zoom.most);
	_sheet_apply_zoom();
}
