/**************************************************************************/
/*  rich_text_label_caches.cpp                                            */

#include "core/os/os.h"
#include "scene/resources/text_paragraph.h"
#include "scene/ui/rich_text_label.h"
#include "scene/ui/scroll_bar.h"

/* Every paragraph keeps three marks: the first one whose fonts, whose width and
 * whose shaping is out of date. Each pass below brings the paragraphs from its
 * mark to the end up to date and moves the mark. */

RichTextLabel::LayoutPass RichTextLabel::_begin_layout_pass() const {
	const Rect2 text_rect = _get_text_rect();
	return { text_rect, _get_wrap_width(text_rect), float(get_size().height), float(vscroll->get_value()) };
}

/* Shows or hides the scroll bar when the text no longer fits or now fits. The
 * lines are then resized again, because the bar takes room from their width.
 * Returns the height of the text. */
float RichTextLabel::_update_scroll_exceeds(float in_total_height, const LayoutPass &in_pass, int in_line_index) {
	updating_scroll = true;

	float total_height = in_total_height;
	const bool exceeds = scroll_active && in_total_height > in_pass.control_height && in_pass.wrap_width > vscroll->get_bound_minimum_size().width;
	if (exceeds != scroll_visible) {
		if (exceeds) {
			scroll_visible = true;
			_prepare_scroll_anchor();
			vscroll->show();
		} else {
			scroll_visible = false;
			scroll_w = 0;
		}

		main->first_resized_line.store(0);
		total_height = 0;
		for (int i = 0; i <= in_line_index; i++) {
			total_height = _resize_line({ main, i, int(in_pass.wrap_width - scroll_w), total_height }, _normal_font(_get_layout_font_size()));
			main->first_resized_line.store(i);
		}
	}

	vscroll->set_max(total_height);
	vscroll->set_page(in_pass.text_rect.size.height);
	vscroll->set_value((scroll_follow && scroll_following) ? total_height : in_pass.old_scroll);
	updating_scroll = false;
	return total_height;
}

void RichTextLabel::_update_invalid_fonts() {
	const int line_count = main->lines.size();
	const int first_invalid = main->first_invalid_font_line.load();
	if (first_invalid == line_count) {
		return;
	}
	for (int i = first_invalid; i < line_count; i++) {
		_update_line_font(main, i, theme_cache.normal_font, _get_layout_font_size());
	}
	main->first_resized_line.store(first_invalid);
	main->first_invalid_font_line.store(line_count);
}

void RichTextLabel::_resize_invalid_lines(const LayoutPass &in_pass) {
	const int first_resized = main->first_resized_line.load();
	float total_height = (first_resized == 0) ? 0 : _calculate_line_vertical_offset(main->lines[first_resized - 1]);
	for (int i = first_resized; i < (int)main->lines.size(); i++) {
		total_height = _resize_line({ main, i, int(in_pass.wrap_width - scroll_w), total_height }, _normal_font(_get_layout_font_size()));
		total_height = _update_scroll_exceeds(total_height, in_pass, i);
		main->first_resized_line.store(i);
	}
}

/* Resizing can change the height of the lines above the view. This scrolls so
 * that the character that was at the top of the view stays there. */
void RichTextLabel::_restore_scroll_to_first_drawn_line() {
	// The line drawn first may have been removed since it was drawn.
	const Line &top_line = main->lines[MIN(first_line, (int)main->lines.size() - 1)];
	int offset_y = 0;
	for (int i = 0; i < top_line.text_buf->get_line_count(); i++) {
		const Vector2i range = top_line.text_buf->get_line_range(i);
		if (character_inside_first_drawn_subline >= range.x && character_inside_first_drawn_subline < range.y) {
			break;
		}
		offset_y += _get_subline_pitch(top_line.text_buf, i);
	}
	vscroll->set_value(top_line.offset.y + offset_y + theme_cache.line_separation);
}

void RichTextLabel::_finish_validation() {
	validating.store(false);
	if (!scroll_visible) {
		vscroll->hide();
	}
	queue_accessibility_update();
}

/* Every paragraph is shaped. Brings their fonts and widths up to date without
 * shaping again. */
void RichTextLabel::_refresh_shaped_lines() {
	MutexLock data_lock(data_mutex);
	const LayoutPass pass = _begin_layout_pass();

	_update_invalid_fonts();
	if (main->first_resized_line.load() == (int)main->lines.size()) {
		vscroll->set_value(pass.old_scroll);
		_finish_validation();
		return;
	}

	_resize_invalid_lines(pass);
	if (!(scroll_follow && scroll_following)) {
		_restore_scroll_to_first_drawn_line();
	}
	main->first_resized_line.store(main->lines.size());

	if (fit_content) {
		update_minimum_size();
	}
	_finish_validation();
}

bool RichTextLabel::_start_shaping_thread() {
	updating.store(true);
	loaded.store(true);
	task = WorkerThreadPool::get_singleton()->add_template_task(this, &RichTextLabel::_thread_function, nullptr, true, vformat("RichTextLabelShape:%x", (int64_t)get_instance_id()));
	set_internal_step_enabled(true);
	loading_started = OS::get_singleton()->get_ticks_msec();
	queue_accessibility_update();
	return false;
}

bool RichTextLabel::_shape_lines_now() {
	updating.store(true);
	_process_line_caches();
	if (!scroll_visible) {
		vscroll->hide();
	}
	queue_accessibility_update();
	queue_redraw();
	return true;
}

/* Brings the paragraphs up to date. Returns true when they are, and false when
 * shaping runs on another thread and is not done yet. */
bool RichTextLabel::_validate_line_caches() {
	if (updating.load()) {
		return false;
	}
	validating.store(true);
	if (main->first_invalid_line.load() == (int)main->lines.size()) {
		_refresh_shaped_lines();
		return true;
	}

	validating.store(false);
	stop_thread.store(false);
	return threaded ? _start_shaping_thread() : _shape_lines_now();
}

bool RichTextLabel::_needs_font_fit() const {
	return resize_font_to_fit && (main->first_invalid_line.load() == 0 || main->first_invalid_font_line.load() == 0 || main->first_resized_line.load() == 0);
}

/* Finds the largest font size at which all the text fits the height of the
 * label, by bisecting between the smallest and largest allowed size. */
void RichTextLabel::_fit_font_to_height(const Rect2 &in_text_rect) {
	int low = minimum_font_size;
	int high = maximum_font_size;
	int best = minimum_font_size;

	while (low <= high) {
		const int probe = low + (high - low) / 2;
		current_fitted_font_size = probe;

		float total_height = 0;
		int chars = 0;
		for (int i = 0; i < (int)main->lines.size(); i++) {
			total_height = _shape_line({ main, i, int(in_text_rect.get_size().width - scroll_w), total_height }, _normal_font(current_fitted_font_size), chars);
		}

		if (total_height <= in_text_rect.size.height) {
			best = probe;
			low = probe + 1;
		} else {
			high = probe - 1;
		}
	}
	current_fitted_font_size = best;
}

/* Updates fonts and widths of the paragraphs before the first one that needs
 * shaping. Returns false when it was asked to stop. */
bool RichTextLabel::_refresh_lines_before(int in_first_invalid, const LayoutPass &in_pass) {
	const int first_to_resize = MIN(main->first_invalid_font_line.load(), main->first_resized_line.load());

	for (int i = main->first_invalid_font_line.load(); i < in_first_invalid; i++) {
		_update_line_font(main, i, theme_cache.normal_font, current_fitted_font_size);
		main->first_invalid_font_line.store(i);
		if (stop_thread.load()) {
			return false;
		}
	}

	float total_height = (first_to_resize == 0) ? 0 : _calculate_line_vertical_offset(main->lines[first_to_resize - 1]);
	for (int i = first_to_resize; i < in_first_invalid; i++) {
		total_height = _resize_line({ main, i, int(in_pass.wrap_width - scroll_w), total_height }, _normal_font(current_fitted_font_size));
		total_height = _update_scroll_exceeds(total_height, in_pass, i);
		main->first_resized_line.store(i);
		if (stop_thread.load()) {
			return false;
		}
	}
	return true;
}

/* Shapes the paragraphs from the first invalid one to the end. Returns false
 * when it was asked to stop. */
bool RichTextLabel::_shape_lines_from(int in_first_invalid, int in_char_offset, const LayoutPass &in_pass) {
	int total_chars = in_char_offset;
	float total_height = (in_first_invalid == 0) ? 0 : _calculate_line_vertical_offset(main->lines[in_first_invalid - 1]);

	for (int i = in_first_invalid; i < (int)main->lines.size(); i++) {
		total_height = _shape_line({ main, i, int(in_pass.wrap_width - scroll_w), total_height }, _normal_font(current_fitted_font_size), total_chars);
		total_height = _update_scroll_exceeds(total_height, in_pass, i);

		main->first_invalid_line.store(i);
		main->first_resized_line.store(i);
		main->first_invalid_font_line.store(i);
		if (stop_thread.load()) {
			return false;
		}
		loaded.store(double(i) / double(main->lines.size()));
	}

	main->first_invalid_line.store(main->lines.size());
	main->first_resized_line.store(main->lines.size());
	main->first_invalid_font_line.store(main->lines.size());
	return true;
}

/* Returns true when every paragraph is up to date, and false when it was asked
 * to stop first. */
bool RichTextLabel::_shape_invalid_lines(const LayoutPass &in_pass) {
	int first_invalid = main->first_invalid_line.load();
	int char_offset = main->lines[first_invalid].char_offset;

	if (_needs_font_fit()) {
		_fit_font_to_height(in_pass.text_rect);
		first_invalid = 0;
		char_offset = 0;
		main->first_invalid_line.store(0);
		main->first_invalid_font_line.store(0);
		main->first_resized_line.store(0);
	} else if (!resize_font_to_fit) {
		current_fitted_font_size = theme_cache.normal_font_size;
	}

	if (first_invalid != 0 && !_refresh_lines_before(first_invalid, in_pass)) {
		return false;
	}
	return _shape_lines_from(first_invalid, char_offset, in_pass);
}

void RichTextLabel::_process_line_caches() {
	if (!is_inside_stage()) {
		updating.store(false);
		return;
	}

	MutexLock data_lock(data_mutex);
	const bool completed = _shape_invalid_lines(_begin_layout_pass());
	updating.store(false);
	if (!completed) {
		return;
	}

	if (fit_content) {
		update_minimum_size();
	}
	emit_signal(SCENE_NAME(finished));
}
