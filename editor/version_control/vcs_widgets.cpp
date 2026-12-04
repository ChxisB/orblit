/**************************************************************************/
/*  vcs_widgets.cpp                                                       */

#include "vcs_widgets.h"

namespace vcs_widgets {

Label *add_caption(Entity *in_parent, const String &in_text) {
	Label *caption = heap_new(Label);
	caption->set_text(in_text);
	caption->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	in_parent->add_child(caption);
	return caption;
}

HBoxContainer *add_row(Entity *in_parent) {
	HBoxContainer *row = heap_new(HBoxContainer);
	row->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	in_parent->add_child(row);
	return row;
}

LineEdit *add_field(Entity *in_parent, const String &in_caption) {
	HBoxContainer *row = add_row(in_parent);
	add_caption(row, in_caption);
	LineEdit *field = heap_new(LineEdit);
	field->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	row->add_child(field);
	return field;
}

} // namespace vcs_widgets
