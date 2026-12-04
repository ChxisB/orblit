/**************************************************************************/
/*  rich_text_label.cpp                                                   */

#include "rich_text_label.h"

#include "core/math/math_defs.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "core/os/keyboard.h"
#include "scene/resources/atlas_texture.h"
#include "scene/resources/text_paragraph.h"
#include "scene/resources/texture.h"
#include "scene/theme/theme_db.h"
#include "scene/ui/label.h"
#include "scene/ui/menu_accelerator.h"
#include "scene/ui/popup_menu.h"
#include "scene/ui/rich_text_effect.h"
#include "scene/ui/scroll_bar.h"
#include "systems/display/accessibility_system.h"
#include "systems/display/display_system.h"

RichTextLabel::ItemDropcap::~ItemDropcap() {
	RichTextLabel *label = font.is_valid() ? ObjectRegistry::get_instance<RichTextLabel>(owner) : nullptr;
	if (label) {
		font->disconnect_changed(member_callable(label, &RichTextLabel::_invalidate_fonts));
	}
}

RichTextLabel::ItemImage::~ItemImage() {
	RichTextLabel *label = image.is_valid() ? ObjectRegistry::get_instance<RichTextLabel>(owner) : nullptr;
	if (label) {
		label->hr_list.erase(rid);
		image->disconnect_changed(member_callable(label, &RichTextLabel::_texture_changed));
	}
}

RichTextLabel::ItemFont::~ItemFont() {
	RichTextLabel *label = font.is_valid() ? ObjectRegistry::get_instance<RichTextLabel>(owner) : nullptr;
	if (label) {
		font->disconnect_changed(member_callable(label, &RichTextLabel::_invalidate_fonts));
	}
}

RichTextLabel::ItemCustomFX::ItemCustomFX() {
	char_fx_transform.instantiate();
}

RichTextLabel::ItemCustomFX::~ItemCustomFX() {
	// Children go first, while the effect they were run with is still held.
	_clear_children();
}

void RichTextLabel::Line::free_accessibility_elements() {
	if (accessibility_line_element.is_valid()) {
		AccessibilitySystem::get_singleton()->free_element(accessibility_line_element);
	}
	accessibility_line_element = RID();
	accessibility_text_element = RID();
}

RichTextLabel::Line::~Line() {
	free_accessibility_elements();
}

RichTextLabel::Item *RichTextLabel::_get_next_item(Item *in_item, bool in_free) const {
	if (!in_item) {
		return nullptr;
	}
	if (in_free) {
		if (in_item->subitems.size()) {
			return in_item->subitems.front()->get();
		} else if (!in_item->parent) {
			return nullptr;
		} else if (in_item->E->next()) {
			return in_item->E->next()->get();
		} else {
			// Go up until something with a next is found.
			while (in_item->parent && !in_item->E->next()) {
				in_item = in_item->parent;
			}

			if (in_item->parent) {
				return in_item->E->next()->get();
			} else {
				return nullptr;
			}
		}

	} else {
		if (in_item->subitems.size() && in_item->type != ITEM_TABLE) {
			return in_item->subitems.front()->get();
		} else if (in_item->type == ITEM_FRAME) {
			return nullptr;
		} else if (in_item->E->next()) {
			return in_item->E->next()->get();
		} else {
			// Go up until something with a next is found.
			while (in_item->parent && in_item->type != ITEM_FRAME && !in_item->E->next()) {
				in_item = in_item->parent;
			}

			if (in_item->type != ITEM_FRAME) {
				return in_item->E->next()->get();
			} else {
				return nullptr;
			}
		}
	}
}

RichTextLabel::Item *RichTextLabel::_get_prev_item(Item *in_item, bool in_free) const {
	if (!in_item) {
		return nullptr;
	}
	if (in_free) {
		if (!in_item->parent) {
			return nullptr;
		} else if (in_item->E->prev()) {
			in_item = in_item->E->prev()->get();
			while (in_item->subitems.size()) {
				in_item = in_item->subitems.back()->get();
			}
			return in_item;
		} else {
			if (in_item->parent) {
				return in_item->parent;
			} else {
				return nullptr;
			}
		}

	} else {
		if (in_item->type == ITEM_FRAME) {
			return nullptr;
		} else if (in_item->E->prev()) {
			in_item = in_item->E->prev()->get();
			while (in_item->subitems.size() && in_item->type != ITEM_TABLE) {
				in_item = in_item->subitems.back()->get();
			}
			return in_item;
		} else {
			if (in_item->parent && in_item->type != ITEM_FRAME) {
				return in_item->parent;
			} else {
				return nullptr;
			}
		}
	}
}

float RichTextLabel::_get_line_origin_x(const ItemFrame *in_frame, const Line &in_line, int in_frame_width, float in_text_width) const {
	const bool is_main = in_frame == main;
	const bool layout_rtl = is_layout_rtl();
	if (in_line.text_buf->get_direction() == TextSystem::DIRECTION_RTL) {
		float x = in_frame_width - in_line.offset.x - in_text_width;
		if (!layout_rtl && is_main) {
			x -= scroll_w;
		}
		return x;
	}
	float x = in_line.offset.x;
	if (layout_rtl && is_main) {
		x += scroll_w;
	}
	return x;
}

float RichTextLabel::_align_line_x(float in_x, const TextParagraph &in_text, bool in_rtl, float in_width, float in_length) {
	switch (in_text.get_alignment()) {
		case HORIZONTAL_ALIGNMENT_FILL:
		case HORIZONTAL_ALIGNMENT_LEFT: {
			if (in_rtl) {
				in_x += in_width - in_length;
			}
		} break;
		case HORIZONTAL_ALIGNMENT_CENTER: {
			in_x += Math::floor((in_width - in_length) / 2.0);
		} break;
		case HORIZONTAL_ALIGNMENT_RIGHT: {
			if (!in_rtl) {
				in_x += in_width - in_length;
			}
		} break;
	}
	return in_x;
}

float RichTextLabel::_shift_for_dropcap(float in_x, const TextParagraph &in_text, int in_subline, bool in_rtl) {
	if (in_subline > in_text.get_dropcap_lines()) {
		return in_x;
	}
	const float width = in_text.get_dropcap_size().x;
	return in_rtl ? in_x - width : in_x + width;
}

/* Text that is shorter than the control sits at the top, in the middle, at the bottom, or is spread over the height. */
RichTextLabel::VerticalLayout RichTextLabel::_get_vertical_layout(const Rect2 &in_text_rect, int in_from_line, int in_to_line) const {
	VerticalLayout layout;
	if (in_to_line == 0 || vertical_alignment == VERTICAL_ALIGNMENT_TOP) {
		return layout;
	}
	const Line &last = main->lines[in_to_line - 1];
	int total_height;
	{
		MutexLock lock(last.text_buf->get_mutex());
		if (theme_cache.line_separation < 0) {
			// Do not apply to the last line to avoid cutting text.
			total_height = last.offset.y + last.text_buf->get_size().y + (last.text_buf->get_line_count() - 1) * theme_cache.line_separation;
		} else {
			total_height = last.get_height(theme_cache.line_separation, theme_cache.paragraph_separation);
		}
	}
	if (!(in_text_rect.size.y > total_height)) {
		return layout;
	}
	switch (vertical_alignment) {
		case VERTICAL_ALIGNMENT_CENTER: {
			layout.begin = (in_text_rect.size.y - total_height) / 2;
		} break;
		case VERTICAL_ALIGNMENT_BOTTOM: {
			layout.begin = in_text_rect.size.y - total_height;
		} break;
		case VERTICAL_ALIGNMENT_FILL: {
			int lines = 0;
			for (int i = in_from_line; i < in_to_line; i++) {
				MutexLock lock(main->lines[i].text_buf->get_mutex());
				lines += main->lines[i].text_buf->get_line_count();
			}
			if (lines > 1) {
				layout.separation = (in_text_rect.size.y - total_height) / (lines - 1);
			}
		} break;
		default:
			break;
	}
	return layout;
}

Rect2 RichTextLabel::_get_text_rect() const {
	return Rect2(theme_cache.normal_style->get_offset(), get_size() - theme_cache.normal_style->get_minimum_size());
}

int RichTextLabel::_get_wrap_width(const Rect2 &in_text_rect) const {
	const int width = int(in_text_rect.size.width);
	const float cap = get_combined_maximum_size().x;
	if (autowrap_mode == TextSystem::AUTOWRAP_OFF || !(cap > 0.0)) {
		return width;
	}
	// A maximum size narrower than the margins still leaves one pixel to wrap in.
	const int inner_cap = int(cap - theme_cache.normal_style->get_minimum_size().width);
	return MAX(MIN(width, MAX(inner_cap, 1)), 1);
}

// The item of a paragraph that covers a position counted in characters from its start.
RichTextLabel::Item *RichTextLabel::_get_item_at_pos(Item *in_item_from, Item *in_item_to, int in_position) {
	int offset = 0;
	for (Item *item = in_item_from; item && item != in_item_to; item = _get_next_item(item)) {
		// A table takes up its cells' characters as one block, and is never the answer.
		if (item->type == ITEM_TABLE) {
			offset += static_cast<ItemTable *>(item)->char_count;
		}
		if (item->type != ITEM_TEXT && item->type != ITEM_NEWLINE && item->type != ITEM_IMAGE) {
			continue;
		}
		offset += _get_item_char_count(item);
		// A newline is found at the position after it, anything else at the positions it covers.
		if (item->type == ITEM_NEWLINE ? offset == in_position : offset > in_position) {
			return item;
		}
	}
	return in_item_from;
}

// The first paragraph in [in_from, in_to) that reaches down to `in_vofs`. Paragraph bottoms only grow, so bisect.
int RichTextLabel::_find_first_line(int in_from, int in_to, int in_vofs) const {
	int low = in_from;
	int high = in_to;
	while (low < high) {
		const int middle = low + (high - low) / 2;
		MutexLock lock(main->lines[middle].text_buf->get_mutex());
		const int bottom = _calculate_line_vertical_offset(main->lines[middle]);
		if (bottom < in_vofs) {
			low = middle + 1;
		} else {
			high = middle;
		}
	}
	return MIN(low, (int)main->lines.size() - 1);
}

void RichTextLabel::_update_theme_item_cache() {
	Control::_update_theme_item_cache();

	theme_cache.base_scale = get_theme_default_base_scale();
	use_selected_font_color = theme_cache.font_selected_color != Color(0, 0, 0, 0);
}

PackedStringArray RichTextLabel::get_accessibility_configuration_warnings() const {
	PackedStringArray warnings = Control::get_accessibility_configuration_warnings();

	// One warning per image, so that the count shows how many need fixing.
	for (Item *item = main; item; item = _get_next_item(item, true)) {
		if (item->type == ITEM_IMAGE && static_cast<ItemImage *>(item)->alt_text.strip_edges().is_empty()) {
			warnings.push_back(RTR("Image alternative text must not be empty."));
		}
	}

	return warnings;
}

void RichTextLabel::_accessibility_action_menu(const Variant &in_data_arg) {
	if (context_menu_enabled) {
		_popup_context_menu(get_screen_position());
	}
}

// The action's argument asks for a short step of a quarter page, or a whole page.
void RichTextLabel::_accessibility_scroll_by_page(const Variant &in_data_arg, int in_direction) {
	const double step = (uint8_t)in_data_arg == 0 ? vscroll->get_page() / 4 : vscroll->get_page();
	vscroll->set_value(vscroll->get_value() + in_direction * step);
}

void RichTextLabel::_accessibility_scroll_down(const Variant &in_data_arg) {
	_accessibility_scroll_by_page(in_data_arg, 1);
}

void RichTextLabel::_accessibility_scroll_up(const Variant &in_data_arg) {
	_accessibility_scroll_by_page(in_data_arg, -1);
}

void RichTextLabel::_accessibility_scroll_set(const Variant &in_data_arg) {
	const Point2 &pos = in_data_arg;
	vscroll->set_value(pos.y);
}

void RichTextLabel::_accessibility_focus_item(const Variant &in_data_arg, uint64_t in_item, bool in_line, bool in_foucs) {
	if (!in_foucs) {
		keyboard_focus_frame = nullptr;
		keyboard_focus_line = 0;
		keyboard_focus_item = nullptr;
		keyboard_focus_on_text = true;
		return;
	}
	Item *item = reinterpret_cast<Item *>(in_item);
	ItemFrame *frame = nullptr;
	_find_frame(item, &frame, nullptr);
	if (frame && item) {
		_set_keyboard_focus(frame, item, in_line);
	}
}

void RichTextLabel::_accessibility_scroll_to_item(const Variant &in_data_arg, uint64_t in_item) {
	Item *it = reinterpret_cast<Item *>(in_item);
	ItemFrame *f = nullptr;
	_find_frame(it, &f, nullptr);

	if (f && it) {
		vscroll->set_value(f->lines[it->line].offset.y);
	}
}

void RichTextLabel::_invalidate_accessibility() {
	if (accessibility_scroll_element.is_null()) {
		return;
	}

	// Freeing a paragraph element frees what hangs from it, so items only forget theirs.
	for (Item *item = main; item; item = _get_next_item(item, true)) {
		item->accessibility_item_element = RID();
		if (item->type != ITEM_FRAME) {
			continue;
		}
		for (Line &line : static_cast<ItemFrame *>(item)->lines) {
			line.free_accessibility_elements();
		}
	}
}

/* The element of the item or paragraph that has the keyboard focus. With no
 * focused item it is the first paragraph. False when there is nothing to
 * point at, which leaves the element unset. */
bool RichTextLabel::_find_focused_accessibility_element(RID &out_element) const {
	if (keyboard_focus_frame != nullptr && keyboard_focus_item != nullptr) {
		if (keyboard_focus_on_text) {
			out_element = keyboard_focus_frame->lines[keyboard_focus_line].accessibility_text_element;
			return true;
		}
		out_element = keyboard_focus_item->accessibility_item_element;
		return out_element.is_valid();
	}
	if (main->lines.is_empty()) {
		return false;
	}
	out_element = main->lines[0].accessibility_text_element;
	return true;
}

RID RichTextLabel::get_focused_accessibility_element() const {
	RID element;
	return _find_focused_accessibility_element(element) ? element : get_accessibility_element();
}

void RichTextLabel::_prepare_scroll_anchor() {
	scroll_w = vscroll->get_bound_minimum_size().width;
	vscroll->set_anchor_and_offset(SIDE_LEFT, ANCHOR_END, -scroll_w);
}

void RichTextLabel::_thread_function(void *in_userdata) {
	set_current_thread_safe_for_nodes(true);
	_process_line_caches();
	member_callable(this, &RichTextLabel::_thread_end).call_deferred();
}

void RichTextLabel::_thread_end() {
	set_internal_step_enabled(false);
	// The progress bar may have shown the scroll bar while loading.
	if (!scroll_visible) {
		vscroll->hide();
	}
	if (!is_visible_in_stage()) {
		return;
	}
	queue_accessibility_update();
	queue_redraw();
}

void RichTextLabel::_stop_thread() {
	if (threaded) {
		stop_thread.store(true);
		wait_until_finished();
	}
}

int RichTextLabel::get_pending_paragraphs() const {
	return int(main->lines.size()) - main->first_invalid_line.load();
}

bool RichTextLabel::is_finished() const {
	const_cast<RichTextLabel *>(this)->_validate_line_caches();

	const int count = main->lines.size();
	return !updating.load() && main->first_invalid_line.load() == count && main->first_resized_line.load() == count && main->first_invalid_font_line.load() == count;
}

bool RichTextLabel::is_updating() const {
	return updating.load() || validating.load();
}

void RichTextLabel::wait_until_finished() {
	if (task != WorkerThreadPool::INVALID_TASK_ID) {
		WorkerThreadPool::get_singleton()->wait_for_task_completion(task);
		task = WorkerThreadPool::INVALID_TASK_ID;
	}
}

void RichTextLabel::set_threaded(bool in_threaded) {
	if (threaded != in_threaded) {
		_stop_thread();
		threaded = in_threaded;
		queue_redraw();
	}
}

// A texture that changed size moves the text around it, so shaping starts over.
void RichTextLabel::_texture_changed(RID in_item) {
	Item *item = items.get_or_null(in_item);
	if (item && item->type == ITEM_IMAGE) {
		ItemImage *image_item = static_cast<ItemImage *>(item);
		const Size2 size = _get_image_size(image_item->image, image_item->rq_size.width, image_item->rq_size.height, image_item->region);
		if (image_item->size != size) {
			image_item->size = size;
			main->first_invalid_line.store(0);
		}
	}
	queue_redraw();
}

// A side that is not asked for follows the other one, in the proportions of the region or else of the texture.
Size2 RichTextLabel::_get_image_size(const Ref<Texture2D> &in_image_arg, float in_width_arg, float in_height_arg, const Rect2 &in_region_arg) {
	const bool has_width = in_width_arg > 0;
	const bool has_height = in_height_arg > 0;
	if (has_width && has_height) {
		return Size2(in_width_arg, in_height_arg);
	}
	if (!has_width && !has_height) {
		return in_region_arg.has_area() ? in_region_arg.size : in_image_arg->get_size();
	}
	const Size2 source = in_region_arg.has_area() ? in_region_arg.size : Size2(in_image_arg->get_width(), in_image_arg->get_height());
	if (has_width) {
		return Size2(in_width_arg, source.height * in_width_arg / source.width);
	}
	return Size2(source.width * in_height_arg / source.height, in_height_arg);
}

void RichTextLabel::add_hr(int in_width_arg, int in_height_arg, const Color &in_color, HorizontalAlignment in_alignment, bool in_width_in_percent, bool in_height_in_percent) {
	_stop_thread();
	MutexLock data_lock(data_mutex);

	if (current->type == ITEM_TABLE) {
		return;
	}

	RETURN_IF(in_width_arg < 0);
	RETURN_IF(in_height_arg < 0);

	ItemParagraph *in_item = heap_new(ItemParagraph);
	in_item->alignment = in_alignment;
	_add_item(in_item, true, true);

	ItemImage *item = heap_new(ItemImage);
	item->owner = get_instance_id();
	item->rid = items.make_rid(item);

	item->image = theme_cache.horizontal_rule;
	item->color = in_color;
	item->inline_align = INLINE_ALIGNMENT_CENTER;
	item->rq_size = Size2(in_width_arg, in_height_arg);
	item->size = _get_image_size(theme_cache.horizontal_rule, in_width_arg, in_height_arg, Rect2());
	item->width_unit = in_width_in_percent ? IMAGE_UNIT_PERCENT : IMAGE_UNIT_PIXEL;
	item->height_unit = in_height_in_percent ? IMAGE_UNIT_PERCENT : IMAGE_UNIT_PIXEL;

	item->image->connect_changed(member_callable(this, &RichTextLabel::_texture_changed).bind(item->rid), CONNECT_REFERENCE_COUNTED);

	_add_item(item, false);
	hr_list.insert(item->rid);

	_leave_current_tag();
}

void RichTextLabel::add_image(const Ref<Texture2D> &in_image_arg, float in_width_arg, float in_height_arg, const Color &in_color, InlineAlignment in_alignment, const Rect2 &in_region_arg, const Variant &in_key, bool in_pad, const String &in_tooltip, ImageUnit in_width_unit, ImageUnit in_height_unit, const String &in_alt_text) {
	_stop_thread();
	MutexLock data_lock(data_mutex);

	if (current->type == ITEM_TABLE) {
		return;
	}

	RETURN_IF(in_image_arg.is_null());
	RETURN_IF(in_image_arg->get_width() == 0);
	RETURN_IF(in_image_arg->get_height() == 0);
	RETURN_IF(in_width_arg < 0);
	RETURN_IF(in_height_arg < 0);

	ItemImage *item = heap_new(ItemImage);
	item->owner = get_instance_id();
	item->rid = items.make_rid(item);

	if (in_region_arg.has_area()) {
		Ref<AtlasTexture> atlas_tex = heap_new(AtlasTexture);
		atlas_tex->set_atlas(in_image_arg);
		atlas_tex->set_region(in_region_arg);
		item->image = atlas_tex;
	} else {
		item->image = in_image_arg;
	}
	item->color = in_color;
	item->inline_align = in_alignment;
	item->rq_size = Size2(in_width_arg, in_height_arg);
	item->region = in_region_arg;
	item->size = _get_image_size(in_image_arg, in_width_arg, in_height_arg, in_region_arg);
	item->width_unit = in_width_unit;
	item->height_unit = in_height_unit;
	item->pad = in_pad;
	item->key = in_key;
	item->tooltip = in_tooltip;
	item->alt_text = in_alt_text;

	item->image->connect_changed(member_callable(this, &RichTextLabel::_texture_changed).bind(item->rid), CONNECT_REFERENCE_COUNTED);

	_add_item(item, false);
	update_configuration_warnings();
}

void RichTextLabel::update_image(const Variant &in_key, BitField<ImageUpdateMask> in_mask_arg, const Ref<Texture2D> &in_image_arg, float in_width_arg, float in_height_arg, const Color &in_color, InlineAlignment in_alignment, const Rect2 &in_region_arg, bool in_pad, const String &in_tooltip, ImageUnit in_width_unit, ImageUnit in_height_unit) {
	_stop_thread();
	MutexLock data_lock(data_mutex);

	if (in_mask_arg & UPDATE_TEXTURE) {
		RETURN_IF(in_image_arg.is_null());
		RETURN_IF(in_image_arg->get_width() == 0);
		RETURN_IF(in_image_arg->get_height() == 0);
	}

	RETURN_IF(in_width_arg < 0);
	RETURN_IF(in_height_arg < 0);

	bool reshape = false;

	Item *it = main;
	while (it) {
		if (it->type == ITEM_IMAGE) {
			ItemImage *it_img = static_cast<ItemImage *>(it);
			if (it_img->key == in_key) {
				ItemImage *item = it_img;
				if (in_mask_arg & UPDATE_REGION) {
					item->region = in_region_arg;
					if (!(in_mask_arg & UPDATE_TEXTURE)) {
						// Update existing atlas texture region, if texture is not updated.
						Ref<AtlasTexture> atlas_tex = item->image;
						if (atlas_tex.is_valid()) {
							atlas_tex->set_region(item->region);
						}
					}
				}
				if (in_mask_arg & UPDATE_TEXTURE) {
					if (item->image.is_valid()) {
						item->image->disconnect_changed(member_callable(this, &RichTextLabel::_texture_changed));
					}
					if (item->region.has_area()) {
						Ref<AtlasTexture> atlas_tex = heap_new(AtlasTexture);
						atlas_tex->set_atlas(in_image_arg);
						atlas_tex->set_region(item->region);
						item->image = atlas_tex;
					} else {
						item->image = in_image_arg;
					}
					item->image->connect_changed(member_callable(this, &RichTextLabel::_texture_changed).bind(item->rid), CONNECT_REFERENCE_COUNTED);
				}
				if (in_mask_arg & UPDATE_COLOR) {
					item->color = in_color;
				}
				if (in_mask_arg & UPDATE_TOOLTIP) {
					item->tooltip = in_tooltip;
				}
				if (in_mask_arg & UPDATE_PAD) {
					item->pad = in_pad;
				}
				if (in_mask_arg & UPDATE_ALIGNMENT) {
					if (item->inline_align != in_alignment) {
						reshape = true;
						item->inline_align = in_alignment;
					}
				}
				if (in_mask_arg & UPDATE_WIDTH_UNIT) {
					if (item->width_unit != in_width_unit || item->height_unit != in_height_unit) {
						reshape = true;
						item->width_unit = in_width_unit;
						item->height_unit = in_height_unit;
					}
				}
				if (in_mask_arg & UPDATE_SIZE) {
					if (in_width_arg > 0) {
						item->rq_size.width = in_width_arg;
					}
					if (in_height_arg > 0) {
						item->rq_size.height = in_height_arg;
					}
				}
				if ((in_mask_arg & UPDATE_SIZE) || (in_mask_arg & UPDATE_REGION) || (in_mask_arg & UPDATE_TEXTURE)) {
					RETURN_IF(item->image.is_null());
					RETURN_IF(item->image->get_width() == 0);
					RETURN_IF(item->image->get_height() == 0);
					Size2 new_size = _get_image_size(item->image, item->rq_size.width, item->rq_size.height, item->region);
					if (item->size != new_size) {
						reshape = true;
						item->size = new_size;
					}
				}
			}
		}
		it = _get_next_item(it, true);
	}

	if (reshape) {
		main->first_invalid_line.store(0);
	}
	queue_redraw();
}

void RichTextLabel::push_dropcap(const String &in_string_arg, const Ref<Font> &in_font, int in_size_arg, const Rect2 &in_dropcap_margins, const Color &in_color, int in_ol_size, const Color &in_ol_color) {
	_stop_thread();
	MutexLock data_lock(data_mutex);

	RETURN_IF(current->type == ITEM_TABLE);
	RETURN_IF(in_string_arg.is_empty());
	RETURN_IF(in_font.is_null());
	RETURN_IF(in_size_arg <= 0);

	ItemDropcap *item = heap_new(ItemDropcap);
	item->owner = get_instance_id();
	item->text = in_string_arg.replace("\r\n", "\n");
	item->font = in_font;
	item->font_size = in_size_arg;
	item->color = in_color;
	item->ol_size = in_ol_size;
	item->ol_color = in_ol_color;
	item->dropcap_margins = in_dropcap_margins;
	in_font->connect_changed(member_callable(this, &RichTextLabel::_invalidate_fonts), CONNECT_REFERENCE_COUNTED);

	_add_item(item, false);
}

void RichTextLabel::_push_def_font_var(DefaultFont in_def_font, const Ref<Font> &in_font, int in_size_arg) {
	_stop_thread();
	MutexLock data_lock(data_mutex);

	RETURN_IF(current->type == ITEM_TABLE);
	ItemFont *item = heap_new(ItemFont);
	item->owner = get_instance_id();
	item->def_font = in_def_font;
	item->variation = true;
	item->font = in_font;
	item->font_size = in_size_arg;
	item->def_size = (in_size_arg <= 0);
	in_font->connect_changed(member_callable(this, &RichTextLabel::_invalidate_fonts), CONNECT_REFERENCE_COUNTED);

	_add_item(item, true);
}

void RichTextLabel::_push_def_font(DefaultFont in_def_font) {
	_stop_thread();
	MutexLock data_lock(data_mutex);

	RETURN_IF(current->type == ITEM_TABLE);
	ItemFont *item = heap_new(ItemFont);
	item->owner = get_instance_id();
	item->def_font = in_def_font;
	item->def_size = true;
	_add_item(item, true);
}

void RichTextLabel::push_font(const Ref<Font> &in_font, int in_size_arg) {
	_stop_thread();
	MutexLock data_lock(data_mutex);

	RETURN_IF(current->type == ITEM_TABLE);
	RETURN_IF(in_font.is_null());
	ItemFont *item = heap_new(ItemFont);
	item->owner = get_instance_id();
	item->font = in_font;
	item->font_size = in_size_arg;
	in_font->connect_changed(member_callable(this, &RichTextLabel::_invalidate_fonts), CONNECT_REFERENCE_COUNTED);

	_add_item(item, true);
}

void RichTextLabel::_invalidate_fonts() {
	_stop_thread();
	main->first_invalid_font_line.store(0); // Invalidate all lines.
	_invalidate_accessibility();
	queue_accessibility_update();
	queue_redraw();
}

void RichTextLabel::push_normal() {
	RETURN_IF(theme_cache.normal_font.is_null());

	_push_def_font(RTL_NORMAL_FONT);
}

void RichTextLabel::push_bold() {
	RETURN_IF(theme_cache.bold_font.is_null());

	ItemFont *item_font = _find_font(current);
	_push_def_font((item_font && item_font->def_font == RTL_ITALICS_FONT) ? RTL_BOLD_ITALICS_FONT : RTL_BOLD_FONT);
}

void RichTextLabel::push_bold_italics() {
	RETURN_IF(theme_cache.bold_italics_font.is_null());

	_push_def_font(RTL_BOLD_ITALICS_FONT);
}

void RichTextLabel::push_italics() {
	RETURN_IF(theme_cache.italics_font.is_null());

	ItemFont *item_font = _find_font(current);
	_push_def_font((item_font && item_font->def_font == RTL_BOLD_FONT) ? RTL_BOLD_ITALICS_FONT : RTL_ITALICS_FONT);
}

void RichTextLabel::push_mono() {
	RETURN_IF(theme_cache.mono_font.is_null());

	_push_def_font(RTL_MONO_FONT);
}

void RichTextLabel::push_font_size(int in_font_size) {
	_stop_thread();
	MutexLock data_lock(data_mutex);

	RETURN_IF(current->type == ITEM_TABLE);
	ItemFontSize *item = heap_new(ItemFontSize);
	item->font_size = in_font_size;
	_add_item(item, true);
}

void RichTextLabel::push_outline_size(int in_ol_size) {
	_stop_thread();
	MutexLock data_lock(data_mutex);

	RETURN_IF(current->type == ITEM_TABLE);
	ItemOutlineSize *item = heap_new(ItemOutlineSize);
	item->outline_size = in_ol_size;
	_add_item(item, true);
}

void RichTextLabel::push_color(const Color &in_color) {
	_stop_thread();
	MutexLock data_lock(data_mutex);

	RETURN_IF(current->type == ITEM_TABLE);
	ItemColor *item = heap_new(ItemColor);
	item->color = in_color;
	_add_item(item, true);
}

void RichTextLabel::push_outline_color(const Color &in_color) {
	_stop_thread();
	MutexLock data_lock(data_mutex);

	RETURN_IF(current->type == ITEM_TABLE);
	ItemOutlineColor *item = heap_new(ItemOutlineColor);
	item->color = in_color;
	_add_item(item, true);
}

void RichTextLabel::push_underline(const Color &in_color) {
	_stop_thread();
	MutexLock data_lock(data_mutex);

	RETURN_IF(current->type == ITEM_TABLE);
	ItemUnderline *item = heap_new(ItemUnderline);
	item->color = in_color;

	_add_item(item, true);
}

void RichTextLabel::push_strikethrough(const Color &in_color) {
	_stop_thread();
	MutexLock data_lock(data_mutex);

	RETURN_IF(current->type == ITEM_TABLE);
	ItemStrikethrough *item = heap_new(ItemStrikethrough);
	item->color = in_color;

	_add_item(item, true);
}

void RichTextLabel::push_paragraph(HorizontalAlignment in_alignment, Control::TextDirection in_direction, const String &in_language, TextSystem::StructuredTextParser in_st_parser, BitField<TextSystem::JustificationFlag> in_jst_flags, const PackedFloat32Array &in_tab_stops) {
	_stop_thread();
	MutexLock data_lock(data_mutex);

	RETURN_IF(current->type == ITEM_TABLE);

	ItemParagraph *item = heap_new(ItemParagraph);
	item->alignment = in_alignment;
	item->direction = in_direction;
	item->language = in_language;
	item->st_parser = in_st_parser;
	item->jst_flags = in_jst_flags;
	item->tab_stops = in_tab_stops;
	_add_item(item, true, true);
}

void RichTextLabel::push_indent(int in_level) {
	_stop_thread();
	MutexLock data_lock(data_mutex);

	RETURN_IF(current->type == ITEM_TABLE);
	RETURN_IF(in_level < 0);

	ItemIndent *item = heap_new(ItemIndent);
	item->level = in_level;
	_add_item(item, true, true);
}

void RichTextLabel::push_list(int in_level, ListType in_list_arg, bool in_capitalize, const String &in_bullet) {
	_stop_thread();
	MutexLock data_lock(data_mutex);

	RETURN_IF(current->type == ITEM_TABLE);
	RETURN_IF(in_level < 0);

	ItemList *item = heap_new(ItemList);
	item->list_type = in_list_arg;
	item->level = in_level;
	item->capitalize = in_capitalize;
	item->bullet = in_bullet;
	_add_item(item, true, true);
}

void RichTextLabel::push_meta(const Variant &in_meta, MetaUnderline in_underline_mode, const String &in_tooltip) {
	_stop_thread();
	MutexLock data_lock(data_mutex);

	RETURN_IF(current->type == ITEM_TABLE);
	ItemMeta *item = heap_new(ItemMeta);
	item->meta = in_meta;
	item->underline = in_underline_mode;
	item->tooltip = in_tooltip;
	_add_item(item, true);
}

void RichTextLabel::push_language(const String &in_language) {
	_stop_thread();
	MutexLock data_lock(data_mutex);

	RETURN_IF(current->type == ITEM_TABLE);
	ItemLanguage *item = heap_new(ItemLanguage);
	item->language = in_language;
	_add_item(item, true);
}

void RichTextLabel::push_hint(const String &in_string_arg) {
	_stop_thread();
	MutexLock data_lock(data_mutex);

	RETURN_IF(current->type == ITEM_TABLE);
	ItemHint *item = heap_new(ItemHint);
	item->description = in_string_arg;
	_add_item(item, true);
}

void RichTextLabel::push_table(int in_columns, InlineAlignment in_alignment, int in_align_to_row, const String &in_alt_text) {
	_stop_thread();
	MutexLock data_lock(data_mutex);

	RETURN_IF(current->type == ITEM_TABLE);
	RETURN_IF(in_columns < 1);
	RETURN_IF(in_columns > 65536);
	ItemTable *item = heap_new(ItemTable);
	item->rid = items.make_rid(item);
	item->name = in_alt_text;
	item->columns.resize(in_columns);
	item->total_width = 0;
	item->inline_align = in_alignment;
	item->align_to_row = in_align_to_row;
	for (int i = 0; i < (int)item->columns.size(); i++) {
		item->columns[i].expand = false;
		item->columns[i].shrink = true;
		item->columns[i].expand_ratio = 1;
	}
	_add_item(item, true, false);
}

void RichTextLabel::push_fade(int in_start_index, int in_length_arg) {
	_stop_thread();
	MutexLock data_lock(data_mutex);

	RETURN_IF(current->type == ITEM_TABLE);
	ItemFade *item = heap_new(ItemFade);
	item->starting_index = in_start_index;
	item->length = in_length_arg;
	_add_item(item, true);
}

void RichTextLabel::push_shake(int in_strength = 10, float in_rate = 24.0f, bool in_connected = true) {
	_stop_thread();
	MutexLock data_lock(data_mutex);

	RETURN_IF(current->type == ITEM_TABLE);
	ItemShake *item = heap_new(ItemShake);
	item->strength = in_strength;
	item->rate = in_rate;
	item->connected = in_connected;
	_add_item(item, true);
}

void RichTextLabel::push_wave(float in_frequency = 1.0f, float in_amplitude = 10.0f, bool in_connected = true) {
	_stop_thread();
	MutexLock data_lock(data_mutex);

	RETURN_IF(current->type == ITEM_TABLE);
	ItemWave *item = heap_new(ItemWave);
	item->frequency = in_frequency;
	item->amplitude = in_amplitude;
	item->connected = in_connected;
	_add_item(item, true);
}

void RichTextLabel::push_tornado(float in_frequency = 1.0f, float in_radius = 10.0f, bool in_connected = true) {
	_stop_thread();
	MutexLock data_lock(data_mutex);

	RETURN_IF(current->type == ITEM_TABLE);
	ItemTornado *item = heap_new(ItemTornado);
	item->frequency = in_frequency;
	item->radius = in_radius;
	item->connected = in_connected;
	_add_item(item, true);
}

void RichTextLabel::push_rainbow(float in_saturation, float in_value, float in_frequency, float in_speed) {
	_stop_thread();
	MutexLock data_lock(data_mutex);

	RETURN_IF(current->type == ITEM_TABLE);
	ItemRainbow *item = heap_new(ItemRainbow);
	item->speed = in_speed;
	item->frequency = in_frequency;
	item->saturation = in_saturation;
	item->value = in_value;
	_add_item(item, true);
}

void RichTextLabel::push_pulse(const Color &in_color, float in_frequency, float in_ease) {
	_stop_thread();
	MutexLock data_lock(data_mutex);

	RETURN_IF(current->type == ITEM_TABLE);
	ItemPulse *item = heap_new(ItemPulse);
	item->color = in_color;
	item->frequency = in_frequency;
	item->ease = in_ease;
	_add_item(item, true);
}

void RichTextLabel::push_bgcolor(const Color &in_color) {
	_stop_thread();
	MutexLock data_lock(data_mutex);

	RETURN_IF(current->type == ITEM_TABLE);
	ItemBGColor *item = heap_new(ItemBGColor);
	item->color = in_color;
	_add_item(item, true);
}

void RichTextLabel::push_fgcolor(const Color &in_color) {
	_stop_thread();
	MutexLock data_lock(data_mutex);

	RETURN_IF(current->type == ITEM_TABLE);
	ItemFGColor *item = heap_new(ItemFGColor);
	item->color = in_color;
	_add_item(item, true);
}

void RichTextLabel::push_customfx(Ref<RichTextEffect> in_custom_effect, Dictionary in_environment) {
	_stop_thread();
	MutexLock data_lock(data_mutex);

	RETURN_IF(current->type == ITEM_TABLE);
	ItemCustomFX *item = heap_new(ItemCustomFX);
	item->custom_effect = in_custom_effect;
	item->char_fx_transform->environment = in_environment;
	_add_item(item, true);

	set_internal_frame_enabled(true);
}

void RichTextLabel::push_context() {
	_stop_thread();
	MutexLock data_lock(data_mutex);

	RETURN_IF(current->type == ITEM_TABLE);
	ItemContext *item = heap_new(ItemContext);
	_add_item(item, true);
}

void RichTextLabel::set_table_column_expand(int in_column, bool in_expand, int in_ratio, bool in_shrink) {
	_stop_thread();
	MutexLock data_lock(data_mutex);

	RETURN_IF(current->type != ITEM_TABLE);

	ItemTable *table = static_cast<ItemTable *>(current);
	RETURN_IF_BAD_INDEX(in_column, (int)table->columns.size());
	table->columns[in_column].expand = in_expand;
	table->columns[in_column].shrink = in_shrink;
	table->columns[in_column].expand_ratio = in_ratio;
}

void RichTextLabel::set_table_column_name(int in_column, const String &in_name_arg) {
	_stop_thread();
	MutexLock data_lock(data_mutex);

	RETURN_IF(current->type != ITEM_TABLE);

	ItemTable *table = static_cast<ItemTable *>(current);
	RETURN_IF_BAD_INDEX(in_column, (int)table->columns.size());
	table->columns[in_column].name = in_name_arg;
}

void RichTextLabel::set_cell_row_background_color(const Color &in_odd_row_bg, const Color &in_even_row_bg) {
	_stop_thread();
	MutexLock data_lock(data_mutex);

	RETURN_IF(current->type != ITEM_FRAME);

	ItemFrame *cell = static_cast<ItemFrame *>(current);
	RETURN_IF(!cell->cell);
	cell->odd_row_bg = in_odd_row_bg;
	cell->even_row_bg = in_even_row_bg;
}

void RichTextLabel::set_cell_border_color(const Color &in_color) {
	_stop_thread();
	MutexLock data_lock(data_mutex);

	RETURN_IF(current->type != ITEM_FRAME);

	ItemFrame *cell = static_cast<ItemFrame *>(current);
	RETURN_IF(!cell->cell);
	cell->border = in_color;
}

void RichTextLabel::set_cell_size_override(const Size2 &in_min_size, const Size2 &in_max_size) {
	_stop_thread();
	MutexLock data_lock(data_mutex);

	RETURN_IF(current->type != ITEM_FRAME);

	ItemFrame *cell = static_cast<ItemFrame *>(current);
	RETURN_IF(!cell->cell);
	cell->min_size_over = in_min_size;
	cell->max_size_over = in_max_size;
}

void RichTextLabel::set_cell_padding(const Rect2 &in_padding_arg) {
	_stop_thread();
	MutexLock data_lock(data_mutex);

	RETURN_IF(current->type != ITEM_FRAME);

	ItemFrame *cell = static_cast<ItemFrame *>(current);
	RETURN_IF(!cell->cell);
	cell->padding = in_padding_arg;
}

void RichTextLabel::push_cell() {
	_stop_thread();
	MutexLock data_lock(data_mutex);

	RETURN_IF(current->type != ITEM_TABLE);

	ItemFrame *item = heap_new(ItemFrame);
	item->cell = true;
	item->parent_frame = current_frame;
	_add_item(item, true);
	current_frame = item;
	// A cell is a frame of its own, so it starts with one empty paragraph to shape.
	item->lines.resize(1);
	item->first_invalid_line.store(0);
	queue_accessibility_update();
}

int RichTextLabel::get_current_table_column() const {
	RETURN_VALUE_IF(current->type != ITEM_TABLE, -1);

	ItemTable *table = static_cast<ItemTable *>(current);
	return table->subitems.size() % table->columns.size();
}

void RichTextLabel::set_tab_size(int in_spaces) {
	if (tab_size == in_spaces) {
		return;
	}
	_stop_thread();
	tab_size = in_spaces;
	// Tab stops move glyphs without changing which glyphs there are, so a resize pass is enough.
	main->first_resized_line.store(0);
	_invalidate_accessibility();
	queue_accessibility_update();
	queue_redraw();
}

void RichTextLabel::set_fit_content(bool in_enabled) {
	if (in_enabled == fit_content) {
		return;
	}

	fit_content = in_enabled;
	update_minimum_size();
}

void RichTextLabel::set_resize_font_to_fit(bool in_enabled) {
	if (resize_font_to_fit == in_enabled) {
		return;
	}
	resize_font_to_fit = in_enabled;
	if (!in_enabled) {
		current_fitted_font_size = 0;
	}
	_stop_thread();
	_reshape_all();
	update_minimum_size();
}

// The bounds of the fitted size moved, so every paragraph is fitted again.
void RichTextLabel::_refit_fonts() {
	if (!resize_font_to_fit) {
		return;
	}
	main->first_invalid_line.store(0);
	main->first_resized_line.store(0);
	main->first_invalid_font_line.store(0);
	queue_redraw();
}

void RichTextLabel::set_minimum_font_size(int in_size_arg) {
	if (minimum_font_size != in_size_arg) {
		minimum_font_size = in_size_arg;
		_refit_fonts();
	}
}

void RichTextLabel::set_maximum_font_size(int in_size_arg) {
	if (maximum_font_size != in_size_arg) {
		maximum_font_size = in_size_arg;
		_refit_fonts();
	}
}

void RichTextLabel::set_meta_underline(bool in_underline) {
	if (underline_meta == in_underline) {
		return;
	}

	underline_meta = in_underline;
	queue_redraw();
}

void RichTextLabel::set_hint_underline(bool in_underline) {
	underline_hint = in_underline;
	queue_redraw();
}

void RichTextLabel::set_offset(int in_pixel) {
	vscroll->set_value(in_pixel);
	queue_accessibility_update();
}

void RichTextLabel::set_scroll_active(bool in_active) {
	if (scroll_active == in_active) {
		return;
	}

	scroll_active = in_active;
	vscroll->set_drag_node_enabled(in_active);
	vscroll->set_visible(in_active);
	_apply_translation(); // without this, RichLabelText is not updated in the editor/game.
	queue_redraw();
}

void RichTextLabel::set_scroll_follow(bool in_follow) {
	scroll_follow = in_follow;
	// A view that is at the end already, or not shown yet, starts out following.
	const bool at_end = !vscroll->is_visible_in_stage() || vscroll->get_value() > (vscroll->get_max() - vscroll->get_page() - 1);
	if (at_end) {
		scroll_following = true;
	}
}

// Scrolls so that the last revealed character stays in view.
void RichTextLabel::_update_follow_vc() {
	if (!scroll_follow_visible_characters) {
		return;
	}
	const int total = get_total_character_count();
	const int last_shown = (visible_characters < 0 ? total : MIN(visible_characters, total)) - 1;
	const int next_line = get_character_line(last_shown) + 1;
	if (next_line < get_line_count()) {
		follow_vc_pos = get_line_offset(next_line) - _get_text_rect().size.y;
	} else {
		follow_vc_pos = vscroll->get_max();
	}
	vscroll->scroll_to(follow_vc_pos);
}

void RichTextLabel::set_scroll_follow_visible_characters(bool in_follow) {
	if (scroll_follow_visible_characters != in_follow) {
		scroll_follow_visible_characters = in_follow;
		_update_follow_vc();
	}
}

void RichTextLabel::scroll_to_selection() {
	float line_offset = get_selection_line_offset();
	if (line_offset != -1.0) {
		vscroll->set_value(line_offset);
		queue_accessibility_update();
	}
}

void RichTextLabel::scroll_to_paragraph(int in_paragraph) {
	_validate_line_caches();

	double target = 0;
	if (in_paragraph > 0) {
		// A paragraph that is not shaped yet has no offset, so the end is the closest place.
		target = in_paragraph < main->first_invalid_line.load() ? double(main->lines[in_paragraph].offset.y) : vscroll->get_max();
	}
	vscroll->set_value(target);
	queue_accessibility_update();
}

int RichTextLabel::get_visible_paragraph_count() const {
	if (!is_visible()) {
		return 0;
	}

	const_cast<RichTextLabel *>(this)->_validate_line_caches();
	return visible_paragraph_count;
}

float RichTextLabel::get_paragraph_offset(int in_paragraph) {
	_validate_line_caches();

	const bool shaped = in_paragraph >= 0 && in_paragraph < main->first_invalid_line.load();
	return shaped ? float(main->lines[in_paragraph].offset.y) : 0;
}

int RichTextLabel::get_line_count() const {
	int count = 0;
	_visit_shaped_lines([&count](const Line &in_line) { count += in_line.text_buf->get_line_count(); });
	return count;
}

int RichTextLabel::get_visible_line_count() const {
	if (!is_visible()) {
		return 0;
	}
	const_cast<RichTextLabel *>(this)->_validate_line_caches();

	return visible_line_count;
}

void RichTextLabel::set_selection_enabled(bool in_enabled) {
	if (selection.enabled == in_enabled) {
		return;
	}
	selection.enabled = in_enabled;
	if (!in_enabled && selection.active) {
		deselect();
	}
	// Text that cannot be selected takes focus only for a screen reader.
	set_focus_mode(in_enabled ? FOCUS_ALL : FOCUS_ACCESSIBILITY);
	queue_accessibility_update();
}

void RichTextLabel::set_deselect_on_focus_loss_enabled(const bool in_enabled) {
	if (deselect_on_focus_loss_enabled == in_enabled) {
		return;
	}

	deselect_on_focus_loss_enabled = in_enabled;
	if (in_enabled && selection.active && !has_focus()) {
		deselect();
	}
}

// A bare label in the look of the text, to follow the pointer while dragging.
Label *RichTextLabel::_make_drag_preview(const String &in_dragged) const {
	Label *preview = heap_new(Label);
	preview->set_text(in_dragged);
	preview->set_focus_mode(FOCUS_ACCESSIBILITY);
	preview->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED); // Text is already translated.
	preview->add_theme_style_override(CoreStringName(normal), heap_new(StyleBoxEmpty())); // Ensure that the label has no margins inherited from the theme.
	preview->add_theme_font_override(SCENE_NAME(font), theme_cache.normal_font);
	preview->add_theme_font_size_override(SCENE_NAME(font_size), theme_cache.normal_font_size);
	preview->add_theme_color_override(SCENE_NAME(font_color), theme_cache.default_color);
	preview->add_theme_color_override(CACHED_NAME("font_outline_color"), theme_cache.font_outline_color);
	preview->add_theme_constant_override(CACHED_NAME("outline_size"), theme_cache.outline_size);
	return preview;
}

Variant RichTextLabel::get_drag_data(const Point2 &in_point) {
	Variant drag_data = Control::get_drag_data(in_point);
	if (drag_data != Variant() || !selection.drag_attempt || !selection.enabled) {
		return drag_data;
	}
	const String dragged = get_selected_text();
	set_drag_preview(_make_drag_preview(dragged));
	return dragged;
}

// A place in a frame as one number, so that two places can be compared.
int RichTextLabel::_get_char_position(const ItemFrame *in_frame, int in_line, int in_char) {
	return in_frame->lines[in_line].char_offset + in_char;
}

bool RichTextLabel::_is_click_inside_selection() const {
	if (!selection.active || !selection.enabled || !selection.click_frame || !selection.from_frame || !selection.to_frame) {
		return false;
	}
	const int click = _get_char_position(selection.click_frame, selection.click_line, selection.click_char);
	return click >= _get_char_position(selection.from_frame, selection.from_line, selection.from_char) &&
			click <= _get_char_position(selection.to_frame, selection.to_line, selection.to_char);
}

// Context menu.
PopupMenu *RichTextLabel::get_menu() const {
	if (!menu) {
		const_cast<RichTextLabel *>(this)->_generate_context_menu();
	}
	return menu;
}

bool RichTextLabel::is_menu_visible() const {
	return menu && menu->is_visible();
}

void RichTextLabel::deselect() {
	selection.active = false;
	queue_accessibility_update();
	queue_redraw();
}

int RichTextLabel::get_selection_from() const {
	const bool readable = selection.active && selection.enabled;
	return readable ? _get_char_position(selection.from_frame, selection.from_line, selection.from_char) : -1;
}

int RichTextLabel::get_selection_to() const {
	const bool readable = selection.active && selection.enabled;
	// `to_char` is one past the last selected character.
	return readable ? _get_char_position(selection.to_frame, selection.to_line, selection.to_char) - 1 : -1;
}

void RichTextLabel::set_text(const String &in_bbcode) {
	// Setting an empty string again must still drop what push calls added.
	if (!in_bbcode.is_empty() && text == in_bbcode) {
		return;
	}
	stack_externally_modified = false;
	text = in_bbcode;
	_reload_text();
}

// Builds the document again from `text`.
void RichTextLabel::_reload_text() {
	if (text.is_empty()) {
		clear();
	} else {
		_apply_translation();
	}
}

void RichTextLabel::_apply_translation() {
	if (text.is_empty()) {
		return;
	}

	// The calls below push tags, which must not count as edits by the caller.
	internal_stack_editing = true;
	const String translated = atr(text);
	if (use_bbcode) {
		parse_bbcode(translated);
	} else {
		clear();
		add_text(translated);
	}
	internal_stack_editing = false;
}

void RichTextLabel::set_use_bbcode(bool in_enable) {
	if (use_bbcode == in_enable) {
		return;
	}
	use_bbcode = in_enable;
	notify_property_list_changed();

	if (!stack_externally_modified) {
		_apply_translation();
	}
}

// Text that came from `text` is built again so that tags pick up a new default.
// Text built with push calls cannot be, so its lines are shaped again instead.
void RichTextLabel::_reparse_or_reshape() {
	if (!stack_externally_modified) {
		_apply_translation();
		return;
	}
	main->first_invalid_line.store(0);
	_validate_line_caches();
}

// Every paragraph is shaped again, from the document as it is.
void RichTextLabel::_reshape_all() {
	main->first_invalid_line.store(0);
	_validate_line_caches();
	queue_redraw();
}

void RichTextLabel::set_text_direction(Control::TextDirection in_text_direction) {
	RETURN_IF((int)in_text_direction < -1 || (int)in_text_direction > 3);
	_stop_thread();

	if (text_direction == in_text_direction) {
		return;
	}
	text_direction = in_text_direction;
	if (stack_externally_modified) {
		_invalidate_accessibility();
	}
	_reparse_or_reshape();
	queue_redraw();
}

void RichTextLabel::set_horizontal_alignment(HorizontalAlignment in_alignment) {
	RETURN_IF_BAD_INDEX((int)in_alignment, 4);
	_stop_thread();

	if (default_alignment == in_alignment) {
		return;
	}
	default_alignment = in_alignment;
	_reparse_or_reshape();
	queue_redraw();
}

void RichTextLabel::set_vertical_alignment(VerticalAlignment in_alignment) {
	RETURN_IF_BAD_INDEX((int)in_alignment, 4);

	// Only the place where drawing starts depends on this.
	if (vertical_alignment != in_alignment) {
		vertical_alignment = in_alignment;
		queue_redraw();
	}
}

void RichTextLabel::set_justification_flags(BitField<TextSystem::JustificationFlag> in_flags_arg) {
	_stop_thread();

	if (default_jst_flags == in_flags_arg) {
		return;
	}
	default_jst_flags = in_flags_arg;
	_reparse_or_reshape();
	queue_redraw();
}

void RichTextLabel::set_tab_stops(const PackedFloat32Array &in_tab_stops) {
	_stop_thread();

	if (default_tab_stops == in_tab_stops) {
		return;
	}
	default_tab_stops = in_tab_stops;
	_reparse_or_reshape();
	queue_redraw();
}

void RichTextLabel::set_structured_text_bidi_override(TextSystem::StructuredTextParser in_parser) {
	if (st_parser == in_parser) {
		return;
	}
	_stop_thread();
	st_parser = in_parser;
	if (stack_externally_modified) {
		_invalidate_accessibility();
	}
	_reparse_or_reshape();
	queue_redraw();
}

void RichTextLabel::set_structured_text_bidi_override_options(const Array &in_args) {
	if (st_args == in_args) {
		return;
	}
	_stop_thread();
	st_args = Array(in_args);
	_invalidate_accessibility();
	_reshape_all();
}

void RichTextLabel::set_language(const String &in_language) {
	if (language == in_language) {
		return;
	}
	_stop_thread();
	language = in_language;
	if (stack_externally_modified) {
		_invalidate_accessibility();
	}
	_reparse_or_reshape();
	queue_redraw();
}

void RichTextLabel::set_autowrap_mode(TextSystem::AutowrapMode in_mode) {
	if (autowrap_mode == in_mode) {
		return;
	}
	_stop_thread();
	autowrap_mode = in_mode;
	_invalidate_accessibility();
	_reshape_all();
	update_minimum_size();
}

void RichTextLabel::set_autowrap_trim_flags(BitField<TextSystem::LineBreakFlag> in_flags_arg) {
	// Only the trim bits belong to this property. The mode sets the others.
	const BitField<TextSystem::LineBreakFlag> trim = in_flags_arg & TextSystem::BREAK_TRIM_MASK;
	if (autowrap_flags_trim == trim) {
		return;
	}
	_stop_thread();
	autowrap_flags_trim = trim;
	_reshape_all();
	update_minimum_size();
}

void RichTextLabel::set_effects(const Array &in_effects) {
	custom_effects = Array(in_effects);
	reload_effects();
}

void RichTextLabel::install_effect(const Variant effect) {
	const Ref<RichTextEffect> rteffect = effect;
	RETURN_IF_MSG(rteffect.is_null(), "Invalid RichTextEffect resource.");
	custom_effects.push_back(effect);
	reload_effects();
}

void RichTextLabel::reload_effects() {
	if (!stack_externally_modified && use_bbcode) {
		internal_stack_editing = true;
		parse_bbcode(atr(text));
		internal_stack_editing = false;
	}
}

int RichTextLabel::get_content_width() const {
	int widest = 0;
	_visit_shaped_lines([&widest](const Line &in_line) { widest = MAX(widest, in_line.offset.x + in_line.text_buf->get_size().x); });
	return widest;
}

// The access a BBCode path needs. A path with no known scheme is a plain file path.
static RichTextLabel::ResourceAccessFlag _get_rtl_path_access(const String &in_path) {
	if (in_path.begins_with("res://") || in_path.begins_with("uid://") || in_path.is_relative_path()) {
		return RichTextLabel::RESOURCE_ACCESS_RESOURCES;
	}
	if (in_path.begins_with("user://")) {
		return RichTextLabel::RESOURCE_ACCESS_USERDATA;
	}
	if (in_path.begins_with("pipe://")) {
		return RichTextLabel::RESOURCE_ACCESS_PIPE;
	}
	if (in_path.is_network_share_path()) {
		return RichTextLabel::RESOURCE_ACCESS_NETWORK;
	}
	return RichTextLabel::RESOURCE_ACCESS_FILESYSTEM;
}

bool RichTextLabel::_validate_resource_path(const String &in_path) const {
	return access_flags.has_flag(_get_rtl_path_access(in_path));
}

void RichTextLabel::set_resource_access_flags(BitField<RichTextLabel::ResourceAccessFlag> in_flags_arg) {
	if (in_flags_arg == access_flags) {
		return;
	}
	access_flags = in_flags_arg;

	// Paths that were refused, or allowed, are looked at again.
	if (!stack_externally_modified) {
		_reload_text();
	}
}

void RichTextLabel::_maximum_size_changed() {
	if (!fit_content || autowrap_mode == TextSystem::AUTOWRAP_OFF) {
		return;
	}

	_stop_thread();
	main->first_resized_line.store(0); // Invalidate all lines.
	_invalidate_accessibility();
	_validate_line_caches();
	queue_redraw();
	update_minimum_size();
}

void RichTextLabel::register_members() {
	ClassRegistry::bind_method(D_METHOD("get_parsed_text"), &RichTextLabel::get_parsed_text);
	ClassRegistry::bind_method(D_METHOD("add_text", "text"), &RichTextLabel::add_text);
	ClassRegistry::bind_method(D_METHOD("set_text", "text"), &RichTextLabel::set_text);
	ClassRegistry::bind_method(D_METHOD("add_hr", "width", "height", "color", "alignment", "width_in_percent", "height_in_percent"), &RichTextLabel::add_hr, DEFVAL(90), DEFVAL(2), DEFVAL(Color(1, 1, 1, 1)), DEFVAL(HORIZONTAL_ALIGNMENT_CENTER), DEFVAL(true), DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("add_image", "image", "width", "height", "color", "inline_align", "region", "key", "pad", "tooltip", "width_unit", "height_unit", "alt_text"), &RichTextLabel::add_image, DEFVAL(0), DEFVAL(0), DEFVAL(Color(1.0, 1.0, 1.0)), DEFVAL(INLINE_ALIGNMENT_CENTER), DEFVAL(Rect2()), DEFVAL(Variant()), DEFVAL(false), DEFVAL(String()), DEFVAL(IMAGE_UNIT_PIXEL), DEFVAL(IMAGE_UNIT_PIXEL), DEFVAL(String()));
	ClassRegistry::bind_method(D_METHOD("update_image", "key", "mask", "image", "width", "height", "color", "inline_align", "region", "pad", "tooltip", "width_unit", "height_unit"), &RichTextLabel::update_image, DEFVAL(0), DEFVAL(0), DEFVAL(Color(1.0, 1.0, 1.0)), DEFVAL(INLINE_ALIGNMENT_CENTER), DEFVAL(Rect2()), DEFVAL(false), DEFVAL(String()), DEFVAL(IMAGE_UNIT_PIXEL), DEFVAL(IMAGE_UNIT_PIXEL));
	ClassRegistry::bind_method(D_METHOD("newline"), &RichTextLabel::add_newline);
	ClassRegistry::bind_method(D_METHOD("remove_paragraph", "paragraph", "no_invalidate"), &RichTextLabel::remove_paragraph, DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("invalidate_paragraph", "paragraph"), &RichTextLabel::invalidate_paragraph);
	ClassRegistry::bind_method(D_METHOD("push_font", "font", "font_size"), &RichTextLabel::push_font, DEFVAL(0));
	ClassRegistry::bind_method(D_METHOD("push_font_size", "font_size"), &RichTextLabel::push_font_size);
	ClassRegistry::bind_method(D_METHOD("push_normal"), &RichTextLabel::push_normal);
	ClassRegistry::bind_method(D_METHOD("push_bold"), &RichTextLabel::push_bold);
	ClassRegistry::bind_method(D_METHOD("push_bold_italics"), &RichTextLabel::push_bold_italics);
	ClassRegistry::bind_method(D_METHOD("push_italics"), &RichTextLabel::push_italics);
	ClassRegistry::bind_method(D_METHOD("push_mono"), &RichTextLabel::push_mono);
	ClassRegistry::bind_method(D_METHOD("push_color", "color"), &RichTextLabel::push_color);
	ClassRegistry::bind_method(D_METHOD("push_outline_size", "outline_size"), &RichTextLabel::push_outline_size);
	ClassRegistry::bind_method(D_METHOD("push_outline_color", "color"), &RichTextLabel::push_outline_color);
	ClassRegistry::bind_method(D_METHOD("push_paragraph", "alignment", "base_direction", "language", "st_parser", "justification_flags", "tab_stops"), &RichTextLabel::push_paragraph, DEFVAL(TextSystem::DIRECTION_AUTO), DEFVAL(""), DEFVAL(TextSystem::STRUCTURED_TEXT_DEFAULT), DEFVAL(TextSystem::JUSTIFICATION_WORD_BOUND | TextSystem::JUSTIFICATION_KASHIDA | TextSystem::JUSTIFICATION_SKIP_LAST_LINE | TextSystem::JUSTIFICATION_DO_NOT_SKIP_SINGLE_LINE), DEFVAL(PackedFloat32Array()));
	ClassRegistry::bind_method(D_METHOD("push_indent", "level"), &RichTextLabel::push_indent);
	ClassRegistry::bind_method(D_METHOD("push_list", "level", "type", "capitalize", "bullet"), &RichTextLabel::push_list, DEFVAL(String::utf8("•")));
	ClassRegistry::bind_method(D_METHOD("push_meta", "data", "underline_mode", "tooltip"), &RichTextLabel::push_meta, DEFVAL(META_UNDERLINE_ALWAYS), DEFVAL(String()));
	ClassRegistry::bind_method(D_METHOD("push_hint", "description"), &RichTextLabel::push_hint);
	ClassRegistry::bind_method(D_METHOD("push_language", "language"), &RichTextLabel::push_language);
	ClassRegistry::bind_method(D_METHOD("push_underline", "color"), &RichTextLabel::push_underline, DEFVAL(Color(0, 0, 0, 0)));
	ClassRegistry::bind_method(D_METHOD("push_strikethrough", "color"), &RichTextLabel::push_strikethrough, DEFVAL(Color(0, 0, 0, 0)));
	ClassRegistry::bind_method(D_METHOD("push_table", "columns", "inline_align", "align_to_row", "name"), &RichTextLabel::push_table, DEFVAL(INLINE_ALIGNMENT_TOP), DEFVAL(-1), DEFVAL(String()));
	ClassRegistry::bind_method(D_METHOD("push_dropcap", "string", "font", "size", "dropcap_margins", "color", "outline_size", "outline_color"), &RichTextLabel::push_dropcap, DEFVAL(Rect2()), DEFVAL(Color(1, 1, 1)), DEFVAL(0), DEFVAL(Color(0, 0, 0, 0)));
	ClassRegistry::bind_method(D_METHOD("set_table_column_expand", "column", "expand", "ratio", "shrink"), &RichTextLabel::set_table_column_expand, DEFVAL(1), DEFVAL(true));
	ClassRegistry::bind_method(D_METHOD("set_table_column_name", "column", "name"), &RichTextLabel::set_table_column_name);
	ClassRegistry::bind_method(D_METHOD("set_cell_row_background_color", "odd_row_bg", "even_row_bg"), &RichTextLabel::set_cell_row_background_color);
	ClassRegistry::bind_method(D_METHOD("set_cell_border_color", "color"), &RichTextLabel::set_cell_border_color);
	ClassRegistry::bind_method(D_METHOD("set_cell_size_override", "min_size", "max_size"), &RichTextLabel::set_cell_size_override);
	ClassRegistry::bind_method(D_METHOD("set_cell_padding", "padding"), &RichTextLabel::set_cell_padding);
	ClassRegistry::bind_method(D_METHOD("push_cell"), &RichTextLabel::push_cell);
	ClassRegistry::bind_method(D_METHOD("push_fgcolor", "fgcolor"), &RichTextLabel::push_fgcolor);
	ClassRegistry::bind_method(D_METHOD("push_bgcolor", "bgcolor"), &RichTextLabel::push_bgcolor);
	ClassRegistry::bind_method(D_METHOD("push_customfx", "effect", "env"), &RichTextLabel::push_customfx);
	ClassRegistry::bind_method(D_METHOD("push_context"), &RichTextLabel::push_context);
	ClassRegistry::bind_method(D_METHOD("pop_context"), &RichTextLabel::pop_context);
	ClassRegistry::bind_method(D_METHOD("pop"), &RichTextLabel::pop);
	ClassRegistry::bind_method(D_METHOD("pop_all"), &RichTextLabel::pop_all);

	ClassRegistry::bind_method(D_METHOD("clear"), &RichTextLabel::clear);

	ClassRegistry::bind_method(D_METHOD("set_structured_text_bidi_override", "parser"), &RichTextLabel::set_structured_text_bidi_override);
	ClassRegistry::bind_method(D_METHOD("get_structured_text_bidi_override"), &RichTextLabel::get_structured_text_bidi_override);
	ClassRegistry::bind_method(D_METHOD("set_structured_text_bidi_override_options", "args"), &RichTextLabel::set_structured_text_bidi_override_options);
	ClassRegistry::bind_method(D_METHOD("get_structured_text_bidi_override_options"), &RichTextLabel::get_structured_text_bidi_override_options);
	ClassRegistry::bind_method(D_METHOD("set_text_direction", "direction"), &RichTextLabel::set_text_direction);
	ClassRegistry::bind_method(D_METHOD("get_text_direction"), &RichTextLabel::get_text_direction);
	ClassRegistry::bind_method(D_METHOD("set_language", "language"), &RichTextLabel::set_language);
	ClassRegistry::bind_method(D_METHOD("get_language"), &RichTextLabel::get_language);

	ClassRegistry::bind_method(D_METHOD("set_horizontal_alignment", "alignment"), &RichTextLabel::set_horizontal_alignment);
	ClassRegistry::bind_method(D_METHOD("get_horizontal_alignment"), &RichTextLabel::get_horizontal_alignment);
	ClassRegistry::bind_method(D_METHOD("set_vertical_alignment", "alignment"), &RichTextLabel::set_vertical_alignment);
	ClassRegistry::bind_method(D_METHOD("get_vertical_alignment"), &RichTextLabel::get_vertical_alignment);
	ClassRegistry::bind_method(D_METHOD("set_justification_flags", "justification_flags"), &RichTextLabel::set_justification_flags);
	ClassRegistry::bind_method(D_METHOD("get_justification_flags"), &RichTextLabel::get_justification_flags);
	ClassRegistry::bind_method(D_METHOD("set_tab_stops", "tab_stops"), &RichTextLabel::set_tab_stops);
	ClassRegistry::bind_method(D_METHOD("get_tab_stops"), &RichTextLabel::get_tab_stops);

	ClassRegistry::bind_method(D_METHOD("set_autowrap_mode", "autowrap_mode"), &RichTextLabel::set_autowrap_mode);
	ClassRegistry::bind_method(D_METHOD("get_autowrap_mode"), &RichTextLabel::get_autowrap_mode);

	ClassRegistry::bind_method(D_METHOD("set_autowrap_trim_flags", "autowrap_trim_flags"), &RichTextLabel::set_autowrap_trim_flags);
	ClassRegistry::bind_method(D_METHOD("get_autowrap_trim_flags"), &RichTextLabel::get_autowrap_trim_flags);

	ClassRegistry::bind_method(D_METHOD("set_meta_underline", "enable"), &RichTextLabel::set_meta_underline);
	ClassRegistry::bind_method(D_METHOD("is_meta_underlined"), &RichTextLabel::is_meta_underlined);

	ClassRegistry::bind_method(D_METHOD("set_hint_underline", "enable"), &RichTextLabel::set_hint_underline);
	ClassRegistry::bind_method(D_METHOD("is_hint_underlined"), &RichTextLabel::is_hint_underlined);

	ClassRegistry::bind_method(D_METHOD("set_scroll_active", "active"), &RichTextLabel::set_scroll_active);
	ClassRegistry::bind_method(D_METHOD("is_scroll_active"), &RichTextLabel::is_scroll_active);

	ClassRegistry::bind_method(D_METHOD("set_scroll_follow_visible_characters", "follow"), &RichTextLabel::set_scroll_follow_visible_characters);
	ClassRegistry::bind_method(D_METHOD("is_scroll_following_visible_characters"), &RichTextLabel::is_scroll_following_visible_characters);

	ClassRegistry::bind_method(D_METHOD("set_scroll_follow", "follow"), &RichTextLabel::set_scroll_follow);
	ClassRegistry::bind_method(D_METHOD("is_scroll_following"), &RichTextLabel::is_scroll_following);

	ClassRegistry::bind_method(D_METHOD("get_v_scroll_bar"), &RichTextLabel::get_v_scroll_bar);

	ClassRegistry::bind_method(D_METHOD("scroll_to_line", "line"), &RichTextLabel::scroll_to_line);
	ClassRegistry::bind_method(D_METHOD("scroll_to_paragraph", "paragraph"), &RichTextLabel::scroll_to_paragraph);
	ClassRegistry::bind_method(D_METHOD("scroll_to_selection"), &RichTextLabel::scroll_to_selection);

	ClassRegistry::bind_method(D_METHOD("set_tab_size", "spaces"), &RichTextLabel::set_tab_size);
	ClassRegistry::bind_method(D_METHOD("get_tab_size"), &RichTextLabel::get_tab_size);

	ClassRegistry::bind_method(D_METHOD("set_fit_content", "enabled"), &RichTextLabel::set_fit_content);
	ClassRegistry::bind_method(D_METHOD("is_fit_content_enabled"), &RichTextLabel::is_fit_content_enabled);

	ClassRegistry::bind_method(D_METHOD("set_resize_font_to_fit", "enabled"), &RichTextLabel::set_resize_font_to_fit);
	ClassRegistry::bind_method(D_METHOD("is_resize_font_to_fit_enabled"), &RichTextLabel::is_resize_font_to_fit_enabled);

	ClassRegistry::bind_method(D_METHOD("set_minimum_font_size", "size"), &RichTextLabel::set_minimum_font_size);
	ClassRegistry::bind_method(D_METHOD("get_minimum_font_size"), &RichTextLabel::get_minimum_font_size);

	ClassRegistry::bind_method(D_METHOD("set_maximum_font_size", "size"), &RichTextLabel::set_maximum_font_size);
	ClassRegistry::bind_method(D_METHOD("get_maximum_font_size"), &RichTextLabel::get_maximum_font_size);

	ClassRegistry::bind_method(D_METHOD("get_rendered_font_size"), &RichTextLabel::get_rendered_font_size);

	ClassRegistry::bind_method(D_METHOD("set_selection_enabled", "enabled"), &RichTextLabel::set_selection_enabled);
	ClassRegistry::bind_method(D_METHOD("is_selection_enabled"), &RichTextLabel::is_selection_enabled);

	ClassRegistry::bind_method(D_METHOD("set_context_menu_enabled", "enabled"), &RichTextLabel::set_context_menu_enabled);
	ClassRegistry::bind_method(D_METHOD("is_context_menu_enabled"), &RichTextLabel::is_context_menu_enabled);

	ClassRegistry::bind_method(D_METHOD("set_shortcut_keys_enabled", "enabled"), &RichTextLabel::set_shortcut_keys_enabled);
	ClassRegistry::bind_method(D_METHOD("is_shortcut_keys_enabled"), &RichTextLabel::is_shortcut_keys_enabled);

	ClassRegistry::bind_method(D_METHOD("set_deselect_on_focus_loss_enabled", "enable"), &RichTextLabel::set_deselect_on_focus_loss_enabled);
	ClassRegistry::bind_method(D_METHOD("is_deselect_on_focus_loss_enabled"), &RichTextLabel::is_deselect_on_focus_loss_enabled);

	ClassRegistry::bind_method(D_METHOD("set_drag_and_drop_selection_enabled", "enable"), &RichTextLabel::set_drag_and_drop_selection_enabled);
	ClassRegistry::bind_method(D_METHOD("is_drag_and_drop_selection_enabled"), &RichTextLabel::is_drag_and_drop_selection_enabled);

	ClassRegistry::bind_method(D_METHOD("get_selection_from"), &RichTextLabel::get_selection_from);
	ClassRegistry::bind_method(D_METHOD("get_selection_to"), &RichTextLabel::get_selection_to);
	ClassRegistry::bind_method(D_METHOD("get_selection_line_offset"), &RichTextLabel::get_selection_line_offset);

	ClassRegistry::bind_method(D_METHOD("select_all"), &RichTextLabel::select_all);
	ClassRegistry::bind_method(D_METHOD("get_selected_text"), &RichTextLabel::get_selected_text);
	ClassRegistry::bind_method(D_METHOD("deselect"), &RichTextLabel::deselect);

	ClassRegistry::bind_method(D_METHOD("parse_bbcode", "bbcode"), &RichTextLabel::parse_bbcode);
	ClassRegistry::bind_method(D_METHOD("append_text", "bbcode"), &RichTextLabel::append_text);

	ClassRegistry::bind_method(D_METHOD("get_text"), &RichTextLabel::get_text);

	ClassRegistry::bind_method(D_METHOD("is_finished"), &RichTextLabel::is_finished);

	ClassRegistry::bind_method(D_METHOD("set_threaded", "threaded"), &RichTextLabel::set_threaded);
	ClassRegistry::bind_method(D_METHOD("is_threaded"), &RichTextLabel::is_threaded);

	ClassRegistry::bind_method(D_METHOD("set_progress_bar_delay", "delay_ms"), &RichTextLabel::set_progress_bar_delay);
	ClassRegistry::bind_method(D_METHOD("get_progress_bar_delay"), &RichTextLabel::get_progress_bar_delay);

	ClassRegistry::bind_method(D_METHOD("set_visible_characters", "amount"), &RichTextLabel::set_visible_characters);
	ClassRegistry::bind_method(D_METHOD("get_visible_characters"), &RichTextLabel::get_visible_characters);

	ClassRegistry::bind_method(D_METHOD("get_visible_characters_behavior"), &RichTextLabel::get_visible_characters_behavior);
	ClassRegistry::bind_method(D_METHOD("set_visible_characters_behavior", "behavior"), &RichTextLabel::set_visible_characters_behavior);

	ClassRegistry::bind_method(D_METHOD("set_visible_ratio", "ratio"), &RichTextLabel::set_visible_ratio);
	ClassRegistry::bind_method(D_METHOD("get_visible_ratio"), &RichTextLabel::get_visible_ratio);

	ClassRegistry::bind_method(D_METHOD("get_character_line", "character"), &RichTextLabel::get_character_line);
	ClassRegistry::bind_method(D_METHOD("get_character_paragraph", "character"), &RichTextLabel::get_character_paragraph);
	ClassRegistry::bind_method(D_METHOD("get_total_character_count"), &RichTextLabel::get_total_character_count);

	ClassRegistry::bind_method(D_METHOD("set_use_bbcode", "enable"), &RichTextLabel::set_use_bbcode);
	ClassRegistry::bind_method(D_METHOD("is_using_bbcode"), &RichTextLabel::is_using_bbcode);

	ClassRegistry::bind_method(D_METHOD("get_line_count"), &RichTextLabel::get_line_count);
	ClassRegistry::bind_method(D_METHOD("get_line_range", "line"), &RichTextLabel::get_line_range);
	ClassRegistry::bind_method(D_METHOD("get_visible_line_count"), &RichTextLabel::get_visible_line_count);

	ClassRegistry::bind_method(D_METHOD("get_paragraph_count"), &RichTextLabel::get_paragraph_count);
	ClassRegistry::bind_method(D_METHOD("get_visible_paragraph_count"), &RichTextLabel::get_visible_paragraph_count);

	ClassRegistry::bind_method(D_METHOD("get_content_height"), &RichTextLabel::get_content_height);
	ClassRegistry::bind_method(D_METHOD("get_content_width"), &RichTextLabel::get_content_width);

	ClassRegistry::bind_method(D_METHOD("get_line_height", "line"), &RichTextLabel::get_line_height);
	ClassRegistry::bind_method(D_METHOD("get_line_width", "line"), &RichTextLabel::get_line_width);

	ClassRegistry::bind_method(D_METHOD("get_visible_content_rect"), &RichTextLabel::get_visible_content_rect);

	ClassRegistry::bind_method(D_METHOD("get_line_offset", "line"), &RichTextLabel::get_line_offset);
	ClassRegistry::bind_method(D_METHOD("get_paragraph_offset", "paragraph"), &RichTextLabel::get_paragraph_offset);

	ClassRegistry::bind_method(D_METHOD("parse_expressions_for_values", "expressions"), &RichTextLabel::parse_expressions_for_values);

	ClassRegistry::bind_method(D_METHOD("set_effects", "effects"), &RichTextLabel::set_effects);
	ClassRegistry::bind_method(D_METHOD("get_effects"), &RichTextLabel::get_effects);
	ClassRegistry::bind_method(D_METHOD("install_effect", "effect"), &RichTextLabel::install_effect);
	ClassRegistry::bind_method(D_METHOD("reload_effects"), &RichTextLabel::reload_effects);

	ClassRegistry::bind_method(D_METHOD("get_menu"), &RichTextLabel::get_menu);
	ClassRegistry::bind_method(D_METHOD("is_menu_visible"), &RichTextLabel::is_menu_visible);
	ClassRegistry::bind_method(D_METHOD("menu_option", "option"), &RichTextLabel::menu_option);

	ClassRegistry::bind_method(D_METHOD("get_resource_access_flags"), &RichTextLabel::get_resource_access_flags);
	ClassRegistry::bind_method(D_METHOD("set_resource_access_flags", "flags"), &RichTextLabel::set_resource_access_flags);

	// Note: set "bbcode_enabled" first, to avoid unnecessary "text" resets.
	ADD_PROPERTY(PropertyInfo(Variant::INT, "resource_access_flags", PROPERTY_HINT_FLAGS, "Resources:1,User Data:2,File System:4,Named Pipes:8,Network Shares:16"), "set_resource_access_flags", "get_resource_access_flags");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "bbcode_enabled"), "set_use_bbcode", "is_using_bbcode");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "text", PROPERTY_HINT_MULTILINE_TEXT), "set_text", "get_text");

	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "fit_content"), "set_fit_content", "is_fit_content_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "scroll_active"), "set_scroll_active", "is_scroll_active");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "scroll_following"), "set_scroll_follow", "is_scroll_following");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "scroll_following_visible_characters"), "set_scroll_follow_visible_characters", "is_scroll_following_visible_characters");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "autowrap_mode", PROPERTY_HINT_ENUM, "Off,Arbitrary,Word,Word (Smart)"), "set_autowrap_mode", "get_autowrap_mode");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "autowrap_trim_flags", PROPERTY_HINT_FLAGS, vformat("Trim Spaces After Break:%d,Trim Spaces Before Break:%d", TextSystem::BREAK_TRIM_START_EDGE_SPACES, TextSystem::BREAK_TRIM_END_EDGE_SPACES)), "set_autowrap_trim_flags", "get_autowrap_trim_flags");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "tab_size", PROPERTY_HINT_RANGE, "0,24,1"), "set_tab_size", "get_tab_size");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "context_menu_enabled"), "set_context_menu_enabled", "is_context_menu_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "shortcut_keys_enabled"), "set_shortcut_keys_enabled", "is_shortcut_keys_enabled");

	ADD_PROPERTY(PropertyInfo(Variant::INT, "horizontal_alignment", PROPERTY_HINT_ENUM, "Left,Center,Right,Fill"), "set_horizontal_alignment", "get_horizontal_alignment");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "vertical_alignment", PROPERTY_HINT_ENUM, "Top,Center,Bottom,Fill"), "set_vertical_alignment", "get_vertical_alignment");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "justification_flags", PROPERTY_HINT_FLAGS, "Kashida Justification:1,Word Justification:2,Justify Only After Last Tab:8,Skip Last Line:32,Skip Last Line With Visible Characters:64,Do Not Skip Single Line:128"), "set_justification_flags", "get_justification_flags");
	ADD_PROPERTY(PropertyInfo(Variant::PACKED_FLOAT32_ARRAY, "tab_stops"), "set_tab_stops", "get_tab_stops");

	ADD_GROUP("Markup", "");
	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "custom_effects", PROPERTY_HINT_ARRAY_TYPE, MAKE_RESOURCE_TYPE_HINT("RichTextEffect"), (PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_SCRIPT_VARIABLE)), "set_effects", "get_effects");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "meta_underlined"), "set_meta_underline", "is_meta_underlined");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "hint_underlined"), "set_hint_underline", "is_hint_underlined");

	ADD_GROUP("Threading", "");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "threaded"), "set_threaded", "is_threaded");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "progress_bar_delay", PROPERTY_HINT_NONE, "suffix:ms"), "set_progress_bar_delay", "get_progress_bar_delay");

	ADD_GROUP("Text Selection", "");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "selection_enabled", PROPERTY_HINT_GROUP_ENABLE), "set_selection_enabled", "is_selection_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "deselect_on_focus_loss_enabled"), "set_deselect_on_focus_loss_enabled", "is_deselect_on_focus_loss_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "drag_and_drop_selection_enabled"), "set_drag_and_drop_selection_enabled", "is_drag_and_drop_selection_enabled");

	ADD_GROUP("Resize Font to Fit", "");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "resize_font_to_fit", PROPERTY_HINT_GROUP_ENABLE), "set_resize_font_to_fit", "is_resize_font_to_fit_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "minimum_font_size", PROPERTY_HINT_RANGE, "1,256,1,or_greater"), "set_minimum_font_size", "get_minimum_font_size");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "maximum_font_size", PROPERTY_HINT_RANGE, "1,256,1,or_greater"), "set_maximum_font_size", "get_maximum_font_size");

	ADD_GROUP("Displayed Text", "");
	// Note: "visible_characters" and "visible_ratio" should be set after "text" to be correctly applied.
	ADD_PROPERTY(PropertyInfo(Variant::INT, "visible_characters", PROPERTY_HINT_RANGE, "-1,128000,1"), "set_visible_characters", "get_visible_characters");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "visible_characters_behavior", PROPERTY_HINT_ENUM, "Characters Before Shaping,Characters After Shaping,Glyphs (Layout Direction),Glyphs (Left-to-Right),Glyphs (Right-to-Left)"), "set_visible_characters_behavior", "get_visible_characters_behavior");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "visible_ratio", PROPERTY_HINT_RANGE, "0,1,0.001"), "set_visible_ratio", "get_visible_ratio");

	ADD_GROUP("BiDi", "");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "text_direction", PROPERTY_HINT_ENUM, "Auto,Left-to-Right,Right-to-Left,Inherited"), "set_text_direction", "get_text_direction");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "language", PROPERTY_HINT_LOCALE_ID, ""), "set_language", "get_language");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "structured_text_bidi_override", PROPERTY_HINT_ENUM, "Default,URI,File,Email,List,None,Custom"), "set_structured_text_bidi_override", "get_structured_text_bidi_override");
	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "structured_text_bidi_override_options"), "set_structured_text_bidi_override_options", "get_structured_text_bidi_override_options");

	ADD_SIGNAL(MethodInfo("meta_clicked", PropertyInfo(Variant::NIL, "meta", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NIL_IS_VARIANT)));
	ADD_SIGNAL(MethodInfo("meta_hover_started", PropertyInfo(Variant::NIL, "meta", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NIL_IS_VARIANT)));
	ADD_SIGNAL(MethodInfo("meta_hover_ended", PropertyInfo(Variant::NIL, "meta", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NIL_IS_VARIANT)));

	ADD_SIGNAL(MethodInfo("finished"));

	BIND_ENUM_VALUE(LIST_NUMBERS);
	BIND_ENUM_VALUE(LIST_LETTERS);
	BIND_ENUM_VALUE(LIST_ROMAN);
	BIND_ENUM_VALUE(LIST_DOTS);

	BIND_ENUM_VALUE(MENU_COPY);
	BIND_ENUM_VALUE(MENU_SELECT_ALL);
	BIND_ENUM_VALUE(MENU_MAX);

	BIND_ENUM_VALUE(META_UNDERLINE_NEVER);
	BIND_ENUM_VALUE(META_UNDERLINE_ALWAYS);
	BIND_ENUM_VALUE(META_UNDERLINE_ON_HOVER);

	BIND_FLAG_VALUE(UPDATE_TEXTURE);
	BIND_FLAG_VALUE(UPDATE_SIZE);
	BIND_FLAG_VALUE(UPDATE_COLOR);
	BIND_FLAG_VALUE(UPDATE_ALIGNMENT);
	BIND_FLAG_VALUE(UPDATE_REGION);
	BIND_FLAG_VALUE(UPDATE_PAD);
	BIND_FLAG_VALUE(UPDATE_TOOLTIP);
	BIND_FLAG_VALUE(UPDATE_WIDTH_UNIT);

	BIND_FLAG_VALUE(RESOURCE_ACCESS_RESOURCES);
	BIND_FLAG_VALUE(RESOURCE_ACCESS_USERDATA);
	BIND_FLAG_VALUE(RESOURCE_ACCESS_FILESYSTEM);
	BIND_FLAG_VALUE(RESOURCE_ACCESS_PIPE);
	BIND_FLAG_VALUE(RESOURCE_ACCESS_NETWORK);

	BIND_ENUM_VALUE(IMAGE_UNIT_PIXEL);
	BIND_ENUM_VALUE(IMAGE_UNIT_PERCENT);
	BIND_ENUM_VALUE(IMAGE_UNIT_EM);

	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_STYLEBOX, RichTextLabel, normal_style, "normal");
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_STYLEBOX, RichTextLabel, focus_style, "focus");
	BIND_THEME_ITEM_EXT(Theme::DATA_TYPE_STYLEBOX, RichTextLabel, progress_bg_style, "background", "ProgressBar");
	BIND_THEME_ITEM_EXT(Theme::DATA_TYPE_STYLEBOX, RichTextLabel, progress_fg_style, "fill", "ProgressBar");

	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_ICON, RichTextLabel, horizontal_rule, "horizontal_rule");

	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, RichTextLabel, line_separation);
	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, RichTextLabel, paragraph_separation);

	BIND_THEME_ITEM(Theme::DATA_TYPE_FONT, RichTextLabel, normal_font);
	BIND_THEME_ITEM(Theme::DATA_TYPE_FONT_SIZE, RichTextLabel, normal_font_size);

	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, RichTextLabel, default_color);
	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, RichTextLabel, font_selected_color);
	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, RichTextLabel, selection_color);
	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, RichTextLabel, font_outline_color);
	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, RichTextLabel, font_shadow_color);
	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, RichTextLabel, shadow_outline_size);
	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, RichTextLabel, shadow_offset_x);
	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, RichTextLabel, shadow_offset_y);
	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, RichTextLabel, outline_size);

	BIND_THEME_ITEM(Theme::DATA_TYPE_FONT, RichTextLabel, bold_font);
	BIND_THEME_ITEM(Theme::DATA_TYPE_FONT_SIZE, RichTextLabel, bold_font_size);
	BIND_THEME_ITEM(Theme::DATA_TYPE_FONT, RichTextLabel, bold_italics_font);
	BIND_THEME_ITEM(Theme::DATA_TYPE_FONT_SIZE, RichTextLabel, bold_italics_font_size);
	BIND_THEME_ITEM(Theme::DATA_TYPE_FONT, RichTextLabel, italics_font);
	BIND_THEME_ITEM(Theme::DATA_TYPE_FONT_SIZE, RichTextLabel, italics_font_size);
	BIND_THEME_ITEM(Theme::DATA_TYPE_FONT, RichTextLabel, mono_font);
	BIND_THEME_ITEM(Theme::DATA_TYPE_FONT_SIZE, RichTextLabel, mono_font_size);

	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, RichTextLabel, text_highlight_h_padding);
	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, RichTextLabel, text_highlight_v_padding);

	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, RichTextLabel, underline_alpha);
	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, RichTextLabel, strikethrough_alpha);

	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, RichTextLabel, table_h_separation);
	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, RichTextLabel, table_v_separation);
	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, RichTextLabel, table_odd_row_bg);
	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, RichTextLabel, table_even_row_bg);
	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, RichTextLabel, table_border);

	ADD_CLASS_DEPENDENCY("PopupMenu");
	ADD_CLASS_DEPENDENCY("RegEx");
}

void RichTextLabel::set_visible_characters_behavior(TextSystem::VisibleCharactersBehavior in_behavior) {
	if (visible_chars_behavior == in_behavior) {
		return;
	}
	_stop_thread();
	visible_chars_behavior = in_behavior;
	_invalidate_accessibility();
	_reshape_all();
}

int RichTextLabel::get_total_glyph_count() const {
	const_cast<RichTextLabel *>(this)->_validate_line_caches();

	int total = 0;
	for (Item *item = main; item; item = _get_next_item(item, true)) {
		if (item->type != ITEM_FRAME) {
			continue;
		}
		for (const Line &line : static_cast<ItemFrame *>(item)->lines) {
			MutexLock lock(line.text_buf->get_mutex());
			total += TS->shaped_text_get_glyph_count(line.text_buf->get_rid());
		}
	}
	return total;
}

// Context menu.
void RichTextLabel::_generate_context_menu() {
	menu = heap_new(PopupMenu);
	add_child(menu, false, INTERNAL_MODE_FRONT);
	menu->connect(SCENE_NAME(id_pressed), member_callable(this, &RichTextLabel::menu_option));

	menu->add_item(ETR("Copy"), MENU_COPY);
	menu->add_item(ETR("Select All"), MENU_SELECT_ALL);
}

void RichTextLabel::_update_context_menu_item(MenuItems in_item, const StringName &in_action) {
	const int index = menu->get_item_index(in_item);
	if (index < 0) {
		return;
	}
	menu->set_item_accelerator(index, shortcut_keys_enabled ? get_action_menu_accelerator(in_action) : Key::NONE);
	menu->set_item_disabled(index, !selection.enabled);
}

void RichTextLabel::_update_context_menu() {
	if (!menu) {
		_generate_context_menu();
	}
	_update_context_menu_item(MENU_COPY, "ui_copy");
	_update_context_menu_item(MENU_SELECT_ALL, "ui_text_select_all");
}

void RichTextLabel::menu_option(int in_option) {
	switch (in_option) {
		case MENU_COPY: {
			// With nothing selected, copy takes the whole text.
			const String selected = get_selected_text();
			const String copied = selected.is_empty() ? get_parsed_text() : selected;
			if (!copied.is_empty()) {
				DisplaySystem::get_singleton()->clipboard_set(copied);
			}
		} break;
		case MENU_SELECT_ALL: {
			select_all();
		} break;
	}
}

Ref<RichTextEffect> RichTextLabel::_get_custom_effect_by_code(String in_bbcode_identifier) {
	// The array comes from scripts, so entries that are not effects are passed over.
	for (const Variant &entry : custom_effects) {
		const Ref<RichTextEffect> effect = entry;
		if (effect.is_valid() && effect->get_bbcode() == in_bbcode_identifier) {
			return effect;
		}
	}
	return Ref<RichTextEffect>();
}
