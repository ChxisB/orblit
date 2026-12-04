/**************************************************************************/
/*  rich_text_label.cpp                                                   */

#include "rich_text_label.h"

#include "core/input/input_map.h"
#include "core/math/math_defs.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "core/os/keyboard.h"
#include "scene/resources/atlas_texture.h"
#include "scene/resources/text_paragraph.h"
#include "scene/resources/texture.h"
#include "scene/theme/theme_db.h"
#include "scene/ui/label.h"
#include "scene/ui/popup_menu.h"
#include "scene/ui/rich_text_effect.h"
#include "scene/ui/scroll_bar.h"
#include "systems/display/accessibility_system.h"
#include "systems/display/display_system.h"

RichTextLabel::ItemDropcap::~ItemDropcap() {
	if (font.is_valid()) {
		RichTextLabel *owner_rtl = ObjectRegistry::get_instance<RichTextLabel>(owner);
		if (owner_rtl) {
			font->disconnect_changed(member_callable(owner_rtl, &RichTextLabel::_invalidate_fonts));
		}
	}
}

RichTextLabel::ItemImage::~ItemImage() {
	if (image.is_valid()) {
		RichTextLabel *owner_rtl = ObjectRegistry::get_instance<RichTextLabel>(owner);
		if (owner_rtl) {
			if (owner_rtl->hr_list.has(rid)) {
				owner_rtl->hr_list.erase((rid));
			}
			image->disconnect_changed(member_callable(owner_rtl, &RichTextLabel::_texture_changed));
		}
	}
}

RichTextLabel::ItemFont::~ItemFont() {
	if (font.is_valid()) {
		RichTextLabel *owner_rtl = ObjectRegistry::get_instance<RichTextLabel>(owner);
		if (owner_rtl) {
			font->disconnect_changed(member_callable(owner_rtl, &RichTextLabel::_invalidate_fonts));
		}
	}
}

RichTextLabel::ItemCustomFX::ItemCustomFX() {
	type = ITEM_CUSTOMFX;
	char_fx_transform.instantiate();
}

RichTextLabel::ItemCustomFX::~ItemCustomFX() {
	_clear_children();

	char_fx_transform.unref();
	custom_effect.unref();
}

RichTextLabel::Line::~Line() {
	if (accessibility_line_element.is_valid()) {
		AccessibilitySystem::get_singleton()->free_element(accessibility_line_element);
		accessibility_line_element = RID();
		accessibility_text_element = RID();
	}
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
	int wrap_width = in_text_rect.get_size().width;
	float combined_maximum_width = get_combined_maximum_size().x;
	if (autowrap_mode != TextSystem::AUTOWRAP_OFF && combined_maximum_width > 0.0) {
		int maximum_width = int(combined_maximum_width - theme_cache.normal_style->get_minimum_size().width);
		if (maximum_width <= 0) {
			maximum_width = 1;
		}
		wrap_width = MIN(wrap_width, maximum_width);
		wrap_width = MAX(wrap_width, 1);
	}
	return wrap_width;
}

RichTextLabel::Item *RichTextLabel::_get_item_at_pos(RichTextLabel::Item *in_item_from, RichTextLabel::Item *in_item_to, int in_position) {
	int offset = 0;
	for (Item *it = in_item_from; it && it != in_item_to; it = _get_next_item(it)) {
		switch (it->type) {
			case ITEM_TEXT: {
				ItemText *t = static_cast<ItemText *>(it);
				offset += t->text.length();
				if (offset > in_position) {
					return it;
				}
			} break;
			case ITEM_NEWLINE: {
				offset += 1;
				if (offset == in_position) {
					return it;
				}
			} break;
			case ITEM_IMAGE: {
				offset += 1;
				if (offset > in_position) {
					return it;
				}
			} break;
			case ITEM_TABLE: {
				ItemTable *table = static_cast<ItemTable *>(it);
				offset += table->char_count;
			} break;
			default:
				break;
		}
	}
	return in_item_from;
}

int RichTextLabel::_find_first_line(int in_from, int in_to, int in_vofs) const {
	int l = in_from;
	int r = in_to;
	while (l < r) {
		int m = Math::floor(double(l + r) / 2.0);
		MutexLock lock(main->lines[m].text_buf->get_mutex());
		int ofs = _calculate_line_vertical_offset(main->lines[m]);
		if (ofs < in_vofs) {
			l = m + 1;
		} else {
			r = m;
		}
	}
	return MIN(l, (int)main->lines.size() - 1);
}

void RichTextLabel::_update_theme_item_cache() {
	Control::_update_theme_item_cache();

	theme_cache.base_scale = get_theme_default_base_scale();
	use_selected_font_color = theme_cache.font_selected_color != Color(0, 0, 0, 0);
}

PackedStringArray RichTextLabel::get_accessibility_configuration_warnings() const {
	PackedStringArray warnings = Control::get_accessibility_configuration_warnings();

	Item *it = main;
	while (it) {
		if (it->type == ITEM_IMAGE) {
			ItemImage *img = static_cast<ItemImage *>(it);
			if (img && img->alt_text.strip_edges().is_empty()) {
				warnings.push_back(RTR("Image alternative text must not be empty."));
			}
		}
		it = _get_next_item(it, true);
	}

	return warnings;
}

void RichTextLabel::_accessibility_action_menu(const Variant &in_data_arg) {
	if (context_menu_enabled) {
		_popup_context_menu(get_screen_position());
	}
}

void RichTextLabel::_accessibility_scroll_down(const Variant &in_data_arg) {
	if ((uint8_t)in_data_arg == 0) {
		vscroll->set_value(vscroll->get_value() + vscroll->get_page() / 4);
	} else {
		vscroll->set_value(vscroll->get_value() + vscroll->get_page());
	}
}

void RichTextLabel::_accessibility_scroll_up(const Variant &in_data_arg) {
	if ((uint8_t)in_data_arg == 0) {
		vscroll->set_value(vscroll->get_value() - vscroll->get_page() / 4);
	} else {
		vscroll->set_value(vscroll->get_value() - vscroll->get_page());
	}
}

void RichTextLabel::_accessibility_scroll_set(const Variant &in_data_arg) {
	const Point2 &pos = in_data_arg;
	vscroll->set_value(pos.y);
}

void RichTextLabel::_accessibility_focus_item(const Variant &in_data_arg, uint64_t in_item, bool in_line, bool in_foucs) {
	Item *it = reinterpret_cast<Item *>(in_item);
	if (in_foucs) {
		ItemFrame *f = nullptr;
		_find_frame(it, &f, nullptr);

		if (f && it) {
			keyboard_focus_frame = f;
			keyboard_focus_line = it->line;
			keyboard_focus_item = it;
			keyboard_focus_on_text = in_line;
		}
	} else {
		keyboard_focus_frame = nullptr;
		keyboard_focus_line = 0;
		keyboard_focus_item = nullptr;
		keyboard_focus_on_text = true;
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

	Item *it = main;
	while (it) {
		if (it->type == ITEM_FRAME) {
			ItemFrame *fr = static_cast<ItemFrame *>(it);
			for (size_t i = 0; i < fr->lines.size(); i++) {
				if (fr->lines[i].accessibility_line_element.is_valid()) {
					AccessibilitySystem::get_singleton()->free_element(fr->lines[i].accessibility_line_element);
				}
				fr->lines[i].accessibility_line_element = RID();
				fr->lines[i].accessibility_text_element = RID();
			}
		}
		it->accessibility_item_element = RID();
		it = _get_next_item(it, true);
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
	if (!scroll_visible) {
		vscroll->hide();
	}
	if (is_visible_in_stage()) {
		queue_accessibility_update();
		queue_redraw();
	}
}

void RichTextLabel::_stop_thread() {
	if (threaded) {
		stop_thread.store(true);
		wait_until_finished();
	}
}

int RichTextLabel::get_pending_paragraphs() const {
	int to_line = main->first_invalid_line.load();
	int lines = main->lines.size();

	return lines - to_line;
}

bool RichTextLabel::is_finished() const {
	const_cast<RichTextLabel *>(this)->_validate_line_caches();

	if (updating.load()) {
		return false;
	}
	return (main->first_invalid_line.load() == (int)main->lines.size() && main->first_resized_line.load() == (int)main->lines.size() && main->first_invalid_font_line.load() == (int)main->lines.size());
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

bool RichTextLabel::is_threaded() const {
	return threaded;
}

void RichTextLabel::set_progress_bar_delay(int in_delay_ms) {
	progress_delay = in_delay_ms;
}

int RichTextLabel::get_progress_bar_delay() const {
	return progress_delay;
}

void RichTextLabel::_texture_changed(RID in_item) {
	Item *it = items.get_or_null(in_item);
	if (it && it->type == ITEM_IMAGE) {
		ItemImage *img = reinterpret_cast<ItemImage *>(it);
		Size2 new_size = _get_image_size(img->image, img->rq_size.width, img->rq_size.height, img->region);
		if (img->size != new_size) {
			main->first_invalid_line.store(0);
			img->size = new_size;
		}
	}
	queue_redraw();
}

Size2 RichTextLabel::_get_image_size(const Ref<Texture2D> &in_image_arg, float in_width_arg, float in_height_arg, const Rect2 &in_region_arg) {
	Size2 ret;
	if (in_width_arg > 0) {
		// custom width
		ret.width = in_width_arg;
		if (in_height_arg > 0) {
			// custom height
			ret.height = in_height_arg;
		} else {
			// calculate height to keep aspect ratio
			if (in_region_arg.has_area()) {
				ret.height = in_region_arg.get_size().height * in_width_arg / in_region_arg.get_size().width;
			} else {
				ret.height = in_image_arg->get_height() * in_width_arg / in_image_arg->get_width();
			}
		}
	} else {
		if (in_height_arg > 0) {
			// custom height
			ret.height = in_height_arg;
			// calculate width to keep aspect ratio
			if (in_region_arg.has_area()) {
				ret.width = in_region_arg.get_size().width * in_height_arg / in_region_arg.get_size().height;
			} else {
				ret.width = in_image_arg->get_width() * in_height_arg / in_image_arg->get_height();
			}
		} else {
			if (in_region_arg.has_area()) {
				// if the image has a region, keep the region size
				ret = in_region_arg.get_size();
			} else {
				// keep original width and height
				ret = in_image_arg->get_size();
			}
		}
	}
	return ret;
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
	item->parent_frame = current_frame;
	_add_item(item, true);
	current_frame = item;
	item->cell = true;
	item->lines.resize(1);
	item->lines[0].from = nullptr;
	item->first_invalid_line.store(0); // parent frame last line ???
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
	main->first_resized_line.store(0);
	_invalidate_accessibility();
	queue_accessibility_update();
	queue_redraw();
}

int RichTextLabel::get_tab_size() const {
	return tab_size;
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
	main->first_invalid_line.store(0);
	_validate_line_caches();
	queue_redraw();
	update_minimum_size();
}

bool RichTextLabel::is_resize_font_to_fit_enabled() const {
	return resize_font_to_fit;
}

void RichTextLabel::set_minimum_font_size(int in_size_arg) {
	if (minimum_font_size == in_size_arg) {
		return;
	}
	minimum_font_size = in_size_arg;
	if (resize_font_to_fit) {
		main->first_invalid_line.store(0);
		main->first_resized_line.store(0);
		main->first_invalid_font_line.store(0);
		queue_redraw();
	}
}

int RichTextLabel::get_minimum_font_size() const {
	return minimum_font_size;
}

void RichTextLabel::set_maximum_font_size(int in_size_arg) {
	if (maximum_font_size == in_size_arg) {
		return;
	}

	maximum_font_size = in_size_arg;
	if (resize_font_to_fit) {
		main->first_invalid_line.store(0);
		main->first_resized_line.store(0);
		main->first_invalid_font_line.store(0);
		queue_redraw();
	}
}

int RichTextLabel::get_maximum_font_size() const {
	return maximum_font_size;
}

int RichTextLabel::get_rendered_font_size() const {
	return current_fitted_font_size;
}

bool RichTextLabel::is_fit_content_enabled() const {
	return fit_content;
}

void RichTextLabel::set_meta_underline(bool in_underline) {
	if (underline_meta == in_underline) {
		return;
	}

	underline_meta = in_underline;
	queue_redraw();
}

bool RichTextLabel::is_meta_underlined() const {
	return underline_meta;
}

void RichTextLabel::set_hint_underline(bool in_underline) {
	underline_hint = in_underline;
	queue_redraw();
}

bool RichTextLabel::is_hint_underlined() const {
	return underline_hint;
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

bool RichTextLabel::is_scroll_active() const {
	return scroll_active;
}

void RichTextLabel::set_scroll_follow(bool in_follow) {
	scroll_follow = in_follow;
	if (!vscroll->is_visible_in_stage() || vscroll->get_value() > (vscroll->get_max() - vscroll->get_page() - 1)) {
		scroll_following = true;
	}
}

bool RichTextLabel::is_scroll_following() const {
	return scroll_follow;
}

void RichTextLabel::_update_follow_vc() {
	if (!scroll_follow_visible_characters) {
		return;
	}
	int vc = (visible_characters < 0 ? get_total_character_count() : MIN(visible_characters, get_total_character_count())) - 1;
	int voff = get_character_line(vc) + 1;
	if (voff <= get_line_count() - 1) {
		follow_vc_pos = get_line_offset(voff) - _get_text_rect().size.y;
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

bool RichTextLabel::is_scroll_following_visible_characters() const {
	return scroll_follow_visible_characters;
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

	if (in_paragraph <= 0) {
		vscroll->set_value(0);
	} else if (in_paragraph >= main->first_invalid_line.load()) {
		vscroll->set_value(vscroll->get_max());
	} else {
		vscroll->set_value(main->lines[in_paragraph].offset.y);
	}
	queue_accessibility_update();
}

int RichTextLabel::get_paragraph_count() const {
	return main->lines.size();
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

	int to_line = main->first_invalid_line.load();
	if (0 <= in_paragraph && in_paragraph < to_line) {
		return main->lines[in_paragraph].offset.y;
	}
	return 0;
}

int RichTextLabel::get_line_count() const {
	const_cast<RichTextLabel *>(this)->_validate_line_caches();

	int line_count = 0;
	int to_line = main->first_invalid_line.load();
	for (int i = 0; i < to_line; i++) {
		MutexLock lock(main->lines[i].text_buf->get_mutex());
		line_count += main->lines[i].text_buf->get_line_count();
	}
	return line_count;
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
	if (!in_enabled) {
		if (selection.active) {
			deselect();
		}
		set_focus_mode(FOCUS_ACCESSIBILITY);
	} else {
		set_focus_mode(FOCUS_ALL);
	}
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

Variant RichTextLabel::get_drag_data(const Point2 &in_point) {
	Variant ret = Control::get_drag_data(in_point);
	if (ret != Variant()) {
		return ret;
	}

	if (selection.drag_attempt && selection.enabled) {
		String t = get_selected_text();
		Label *l = heap_new(Label);
		l->set_text(t);
		l->set_focus_mode(FOCUS_ACCESSIBILITY);
		l->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED); // Text is already translated.
		l->add_theme_font_override(SCENE_NAME(font), theme_cache.normal_font);
		l->add_theme_font_size_override(SCENE_NAME(font_size), theme_cache.normal_font_size);
		l->add_theme_constant_override(CACHED_NAME("outline_size"), theme_cache.outline_size);
		l->add_theme_color_override(SCENE_NAME(font_color), theme_cache.default_color);
		l->add_theme_color_override(CACHED_NAME("font_outline_color"), theme_cache.font_outline_color);
		l->add_theme_style_override(CoreStringName(normal), heap_new(StyleBoxEmpty())); // Ensure that the label has no margins inherited from the theme.
		set_drag_preview(l);
		return t;
	}

	return Variant();
}

bool RichTextLabel::_is_click_inside_selection() const {
	if (selection.active && selection.enabled && selection.click_frame && selection.from_frame && selection.to_frame) {
		const Line &l_click = selection.click_frame->lines[selection.click_line];
		const Line &l_from = selection.from_frame->lines[selection.from_line];
		const Line &l_to = selection.to_frame->lines[selection.to_line];
		return (l_click.char_offset + selection.click_char >= l_from.char_offset + selection.from_char) && (l_click.char_offset + selection.click_char <= l_to.char_offset + selection.to_char);
	} else {
		return false;
	}
}

void RichTextLabel::set_context_menu_enabled(bool in_enabled) {
	context_menu_enabled = in_enabled;
}

bool RichTextLabel::is_context_menu_enabled() const {
	return context_menu_enabled;
}

void RichTextLabel::set_shortcut_keys_enabled(bool in_enabled) {
	shortcut_keys_enabled = in_enabled;
}

bool RichTextLabel::is_shortcut_keys_enabled() const {
	return shortcut_keys_enabled;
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

bool RichTextLabel::is_selection_enabled() const {
	return selection.enabled;
}

bool RichTextLabel::is_deselect_on_focus_loss_enabled() const {
	return deselect_on_focus_loss_enabled;
}

void RichTextLabel::set_drag_and_drop_selection_enabled(const bool in_enabled) {
	drag_and_drop_selection_enabled = in_enabled;
}

bool RichTextLabel::is_drag_and_drop_selection_enabled() const {
	return drag_and_drop_selection_enabled;
}

int RichTextLabel::get_selection_from() const {
	if (!selection.active || !selection.enabled) {
		return -1;
	}

	return selection.from_frame->lines[selection.from_line].char_offset + selection.from_char;
}

int RichTextLabel::get_selection_to() const {
	if (!selection.active || !selection.enabled) {
		return -1;
	}

	return selection.to_frame->lines[selection.to_line].char_offset + selection.to_char - 1;
}

void RichTextLabel::set_text(const String &in_bbcode) {
	// Allow clearing the tag stack.
	if (!in_bbcode.is_empty() && text == in_bbcode) {
		return;
	}

	stack_externally_modified = false;

	text = in_bbcode;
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

	internal_stack_editing = true;

	String xl_text = atr(text);
	if (use_bbcode) {
		parse_bbcode(xl_text);
	} else { // Raw text.
		clear();
		add_text(xl_text);
	}

	internal_stack_editing = false;
}

String RichTextLabel::get_text() const {
	return text;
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

bool RichTextLabel::is_using_bbcode() const {
	return use_bbcode;
}

void RichTextLabel::set_text_direction(Control::TextDirection in_text_direction) {
	RETURN_IF((int)in_text_direction < -1 || (int)in_text_direction > 3);
	_stop_thread();

	if (text_direction != in_text_direction) {
		text_direction = in_text_direction;
		if (!stack_externally_modified) {
			_apply_translation();
		} else {
			main->first_invalid_line.store(0); // Invalidate all lines.
			_invalidate_accessibility();
			_validate_line_caches();
		}
		queue_redraw();
	}
}

Control::TextDirection RichTextLabel::get_text_direction() const {
	return text_direction;
}

void RichTextLabel::set_horizontal_alignment(HorizontalAlignment in_alignment) {
	RETURN_IF_BAD_INDEX((int)in_alignment, 4);
	_stop_thread();

	if (default_alignment != in_alignment) {
		default_alignment = in_alignment;
		if (!stack_externally_modified) {
			_apply_translation();
		} else {
			main->first_invalid_line.store(0); // Invalidate all lines.
			_validate_line_caches();
		}
		queue_redraw();
	}
}

HorizontalAlignment RichTextLabel::get_horizontal_alignment() const {
	return default_alignment;
}

void RichTextLabel::set_vertical_alignment(VerticalAlignment in_alignment) {
	RETURN_IF_BAD_INDEX((int)in_alignment, 4);

	if (vertical_alignment == in_alignment) {
		return;
	}

	vertical_alignment = in_alignment;
	queue_redraw();
}

VerticalAlignment RichTextLabel::get_vertical_alignment() const {
	return vertical_alignment;
}

void RichTextLabel::set_justification_flags(BitField<TextSystem::JustificationFlag> in_flags_arg) {
	_stop_thread();

	if (default_jst_flags != in_flags_arg) {
		default_jst_flags = in_flags_arg;
		if (!stack_externally_modified) {
			_apply_translation();
		} else {
			main->first_invalid_line.store(0); // Invalidate all lines.
			_validate_line_caches();
		}
		queue_redraw();
	}
}

BitField<TextSystem::JustificationFlag> RichTextLabel::get_justification_flags() const {
	return default_jst_flags;
}

void RichTextLabel::set_tab_stops(const PackedFloat32Array &in_tab_stops) {
	_stop_thread();

	if (default_tab_stops != in_tab_stops) {
		default_tab_stops = in_tab_stops;
		if (!stack_externally_modified) {
			_apply_translation();
		} else {
			main->first_invalid_line.store(0); // Invalidate all lines.
			_validate_line_caches();
		}
		queue_redraw();
	}
}

PackedFloat32Array RichTextLabel::get_tab_stops() const {
	return default_tab_stops;
}

void RichTextLabel::set_structured_text_bidi_override(TextSystem::StructuredTextParser in_parser) {
	if (st_parser != in_parser) {
		_stop_thread();

		st_parser = in_parser;
		if (!stack_externally_modified) {
			_apply_translation();
		} else {
			main->first_invalid_line.store(0); // Invalidate all lines.
			_invalidate_accessibility();
			_validate_line_caches();
		}
		queue_redraw();
	}
}

TextSystem::StructuredTextParser RichTextLabel::get_structured_text_bidi_override() const {
	return st_parser;
}

void RichTextLabel::set_structured_text_bidi_override_options(const Array &in_args) {
	if (st_args != in_args) {
		_stop_thread();

		st_args = Array(in_args);
		main->first_invalid_line.store(0); // Invalidate all lines.
		_invalidate_accessibility();
		_validate_line_caches();
		queue_redraw();
	}
}

Array RichTextLabel::get_structured_text_bidi_override_options() const {
	return Array(st_args);
}

void RichTextLabel::set_language(const String &in_language) {
	if (language != in_language) {
		_stop_thread();

		language = in_language;
		if (!stack_externally_modified) {
			_apply_translation();
		} else {
			main->first_invalid_line.store(0); // Invalidate all lines.
			_invalidate_accessibility();
			_validate_line_caches();
		}
		queue_redraw();
	}
}

String RichTextLabel::get_language() const {
	return language;
}

void RichTextLabel::set_autowrap_mode(TextSystem::AutowrapMode in_mode) {
	if (autowrap_mode != in_mode) {
		_stop_thread();

		autowrap_mode = in_mode;
		main->first_invalid_line = 0; // Invalidate all lines.
		_invalidate_accessibility();
		_validate_line_caches();
		queue_redraw();
		update_minimum_size();
	}
}

TextSystem::AutowrapMode RichTextLabel::get_autowrap_mode() const {
	return autowrap_mode;
}

void RichTextLabel::set_autowrap_trim_flags(BitField<TextSystem::LineBreakFlag> in_flags_arg) {
	if (autowrap_flags_trim != (in_flags_arg & TextSystem::BREAK_TRIM_MASK)) {
		_stop_thread();

		autowrap_flags_trim = in_flags_arg & TextSystem::BREAK_TRIM_MASK;
		main->first_invalid_line = 0; // Invalidate all lines.
		_validate_line_caches();
		queue_redraw();
		update_minimum_size();
	}
}

BitField<TextSystem::LineBreakFlag> RichTextLabel::get_autowrap_trim_flags() const {
	return autowrap_flags_trim;
}

float RichTextLabel::get_visible_ratio() const {
	return visible_ratio;
}

void RichTextLabel::set_effects(const Array &in_effects) {
	custom_effects = Array(in_effects);
	reload_effects();
}

Array RichTextLabel::get_effects() {
	return Array(custom_effects);
}

void RichTextLabel::install_effect(const Variant effect) {
	Ref<RichTextEffect> rteffect;
	rteffect = effect;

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

Rect2i RichTextLabel::get_visible_content_rect() const {
	return visible_rect;
}

int RichTextLabel::get_content_width() const {
	const_cast<RichTextLabel *>(this)->_validate_line_caches();

	int total_width = 0;
	int to_line = main->first_invalid_line.load();
	for (int i = 0; i < to_line; i++) {
		MutexLock lock(main->lines[i].text_buf->get_mutex());
		total_width = MAX(total_width, main->lines[i].offset.x + main->lines[i].text_buf->get_size().x);
	}
	return total_width;
}

bool RichTextLabel::_validate_resource_path(const String &in_path) const {
	if (in_path.begins_with("res://") || in_path.begins_with("uid://") || in_path.is_relative_path()) {
		return access_flags.has_flag(RichTextLabel::RESOURCE_ACCESS_RESOURCES);
	} else if (in_path.begins_with("user://")) {
		return access_flags.has_flag(RichTextLabel::RESOURCE_ACCESS_USERDATA);
	} else if (in_path.begins_with("pipe://")) {
		return access_flags.has_flag(RichTextLabel::RESOURCE_ACCESS_PIPE);
	} else if (in_path.is_network_share_path()) {
		return access_flags.has_flag(RichTextLabel::RESOURCE_ACCESS_NETWORK);
	} else {
		return access_flags.has_flag(RichTextLabel::RESOURCE_ACCESS_FILESYSTEM);
	}
}

BitField<RichTextLabel::ResourceAccessFlag> RichTextLabel::get_resource_access_flags() const {
	return access_flags;
}

void RichTextLabel::set_resource_access_flags(BitField<RichTextLabel::ResourceAccessFlag> in_flags_arg) {
	if (in_flags_arg == access_flags) {
		return;
	}
	access_flags = in_flags_arg;

	// Reload text.
	if (!stack_externally_modified) {
		if (text.is_empty()) {
			clear();
		} else {
			_apply_translation();
		}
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

TextSystem::VisibleCharactersBehavior RichTextLabel::get_visible_characters_behavior() const {
	return visible_chars_behavior;
}

void RichTextLabel::set_visible_characters_behavior(TextSystem::VisibleCharactersBehavior in_behavior) {
	if (visible_chars_behavior != in_behavior) {
		_stop_thread();

		visible_chars_behavior = in_behavior;
		main->first_invalid_line.store(0); // Invalidate all lines.
		_invalidate_accessibility();
		_validate_line_caches();
		queue_redraw();
	}
}

int RichTextLabel::get_visible_characters() const {
	return visible_characters;
}

int RichTextLabel::get_total_glyph_count() const {
	const_cast<RichTextLabel *>(this)->_validate_line_caches();

	int tg = 0;
	Item *it = main;
	while (it) {
		if (it->type == ITEM_FRAME) {
			ItemFrame *f = static_cast<ItemFrame *>(it);
			for (int i = 0; i < (int)f->lines.size(); i++) {
				MutexLock lock(f->lines[i].text_buf->get_mutex());
				tg += TS->shaped_text_get_glyph_count(f->lines[i].text_buf->get_rid());
			}
		}
		it = _get_next_item(it, true);
	}

	return tg;
}

// Context menu.
void RichTextLabel::_generate_context_menu() {
	menu = heap_new(PopupMenu);
	add_child(menu, false, INTERNAL_MODE_FRONT);
	menu->connect(SCENE_NAME(id_pressed), member_callable(this, &RichTextLabel::menu_option));

	menu->add_item(ETR("Copy"), MENU_COPY);
	menu->add_item(ETR("Select All"), MENU_SELECT_ALL);
}

void RichTextLabel::_update_context_menu() {
	if (!menu) {
		_generate_context_menu();
	}

	int idx = -1;

#define MENU_ITEM_ACTION_DISABLED(m_menu, m_id, m_action, m_disabled) \
	idx = m_menu->get_item_index(m_id); \
	if (idx >= 0) { \
		m_menu->set_item_accelerator(idx, shortcut_keys_enabled ? _get_menu_action_accelerator(m_action) : Key::NONE); \
		m_menu->set_item_disabled(idx, m_disabled); \
	}

	MENU_ITEM_ACTION_DISABLED(menu, MENU_COPY, "ui_copy", !selection.enabled)
	MENU_ITEM_ACTION_DISABLED(menu, MENU_SELECT_ALL, "ui_text_select_all", !selection.enabled)

#undef MENU_ITEM_ACTION_DISABLED
}

Key RichTextLabel::_get_menu_action_accelerator(const String &in_action_arg) {
	const List<Ref<InputEvent>> *events = InputMap::get_singleton()->action_get_events(in_action_arg);
	if (!events) {
		return Key::NONE;
	}

	// Use first event in the list for the accelerator.
	const List<Ref<InputEvent>>::Element *first_event = events->front();
	if (!first_event) {
		return Key::NONE;
	}

	const Ref<InputEventKey> event = first_event->get();
	if (event.is_null()) {
		return Key::NONE;
	}

	// Use physical keycode if non-zero
	if (event->get_physical_keycode() != Key::NONE) {
		return event->get_physical_keycode_with_modifiers();
	} else {
		return event->get_keycode_with_modifiers();
	}
}

void RichTextLabel::menu_option(int in_option) {
	switch (in_option) {
		case MENU_COPY: {
			String txt = get_selected_text();
			if (txt.is_empty()) {
				txt = get_parsed_text();
			}

			if (!txt.is_empty()) {
				DisplaySystem::get_singleton()->clipboard_set(txt);
			}
		} break;
		case MENU_SELECT_ALL: {
			select_all();
		} break;
	}
}

Ref<RichTextEffect> RichTextLabel::_get_custom_effect_by_code(String in_bbcode_identifier) {
	for (int i = 0; i < custom_effects.size(); i++) {
		Ref<RichTextEffect> effect = custom_effects[i];
		if (effect.is_null()) {
			continue;
		}

		if (effect->get_bbcode() == in_bbcode_identifier) {
			return effect;
		}
	}

	return Ref<RichTextEffect>();
}
