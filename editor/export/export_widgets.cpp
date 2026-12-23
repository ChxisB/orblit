/**************************************************************************/
/*  export_widgets.cpp                                                    */

#include "export_widgets.h"

#include "scene/ui/box_container.h"
#include "scene/ui/check_button.h"
#include "scene/ui/label.h"
#include "scene/ui/line_edit.h"
#include "scene/ui/scroll_container.h"

namespace export_widgets {

Label *make_focusable_label() {
	Label *label = heap_new(Label);
	label->set_focus_mode(Control::FOCUS_ACCESSIBILITY);
	return label;
}

Label *make_header_label(const String &in_text) {
	Label *label = heap_new(Label(in_text));
	label->set_theme_type_variation("HeaderSmall");
	return label;
}

LineEdit *make_named_line_edit(const String &in_accessibility_name) {
	LineEdit *edit = heap_new(LineEdit);
	edit->set_accessibility_name(in_accessibility_name);
	return edit;
}

CheckButton *make_check_button(const String &in_text) {
	CheckButton *button = heap_new(CheckButton);
	button->set_text(in_text);
	return button;
}

VBoxContainer *add_scroll_column(ScrollContainer *in_page) {
	in_page->set_horizontal_scroll_mode(ScrollContainer::SCROLL_MODE_DISABLED);
	VBoxContainer *column = heap_new(VBoxContainer);
	column->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	in_page->add_child(column);
	return column;
}

} // namespace export_widgets
