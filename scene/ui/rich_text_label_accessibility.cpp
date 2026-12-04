/**************************************************************************/
/*  rich_text_label_accessibility.cpp                                     */

#include "core/object/callable_mp.h"
#include "scene/resources/text_paragraph.h"
#include "scene/ui/rich_text_label.h"
#include "systems/display/accessibility_system.h"
#include "systems/text/text_system.h"

/* Inline images and tables get no accessibility element of their own. The
 * paragraph element carries the text that is read out. */
void RichTextLabel::_accessibility_update_line(const RID &in_parent, const LinePlacement &in_place) {
	RETURN_IF_NULL(in_place.frame);
	RETURN_IF(in_place.line < 0 || in_place.line >= (int)in_place.frame->lines.size());

	Line &line = in_place.frame->lines[in_place.line];
	if (line.accessibility_line_element.is_valid()) {
		return;
	}
	AccessibilitySystem *access = AccessibilitySystem::get_singleton();
	line.accessibility_line_element = access->create_sub_element(in_parent, AccessibilitySystemEnums::AccessibilityRole::ROLE_CONTAINER);

	MutexLock lock(line.text_buf->get_mutex());
	const RID &line_element = line.accessibility_line_element;
	Rect2 bounds = Rect2(in_place.offset, Size2(in_place.width, line.text_buf->get_size().y + line.text_buf->get_line_count() * theme_cache.line_separation));
	access->update_set_bounds(line_element, bounds);
	ac_element_bounds_cache[line_element] = bounds;

	if (line.from == nullptr) {
		return;
	}
	const Ref<TextParagraph> &line_text = line.text_buf_disp.is_valid() ? line.text_buf_disp : line.text_buf;
	String spoken = TS->shaped_get_text(line_text->get_rid()).remove_char(0xfffc).strip_edges();
	if (line.dc_item) {
		spoken = static_cast<ItemDropcap *>(line.dc_item)->text + spoken;
	}
	if (spoken.is_empty()) {
		return;
	}

	line.accessibility_text_element = access->create_sub_element(line_element, AccessibilitySystemEnums::AccessibilityRole::ROLE_STATIC_TEXT);
	const RID &text_element = line.accessibility_text_element;
	access->update_set_value(text_element, spoken);
	bounds = Rect2(in_place.offset + Vector2(_get_line_origin_x(in_place.frame, line, in_place.width, line_text->get_width()), 0), line_text->get_size());
	access->update_set_bounds(text_element, bounds);
	ac_element_bounds_cache[text_element] = bounds;

	const uint64_t first_item = (uint64_t)line.from;
	access->update_add_action(text_element, AccessibilitySystemEnums::AccessibilityAction::ACTION_FOCUS, member_callable(this, &RichTextLabel::_accessibility_focus_item).bind(first_item, true, true));
	access->update_add_action(text_element, AccessibilitySystemEnums::AccessibilityAction::ACTION_BLUR, member_callable(this, &RichTextLabel::_accessibility_focus_item).bind(first_item, true, false));
	access->update_add_action(text_element, AccessibilitySystemEnums::AccessibilityAction::ACTION_SCROLL_INTO_VIEW, member_callable(this, &RichTextLabel::_accessibility_scroll_to_item).bind(first_item));
}
