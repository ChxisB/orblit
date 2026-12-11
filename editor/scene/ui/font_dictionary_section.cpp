/**************************************************************************/
/*  font_dictionary_section.cpp                                           */

#include "editor/scene/ui/font_dictionary_section.h"

#include "editor/scene/ui/font_config_rules.h"
#include "editor/settings/editor_settings.h"
#include "scene/ui/button.h"
#include "scene/ui/margin_container.h"
#include "scene/ui/popup_menu.h"

void FontDictionarySection::add_button(EditorProperty *in_owner, const Callable &in_on_pressed) {
	page_length = int(GET_EDITOR_SETTING("interface/inspector/max_array_dictionary_items_per_page"));

	button = heap_new(Button);
	button->set_toggle_mode(true);
	button->set_clip_text(true);
	button->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	button->set_accessibility_name(TTRC("Edit"));
	button->connect(SCENE_NAME(pressed), in_on_pressed);
	in_owner->add_child(button);
	in_owner->add_focusable(button);
}

void FontDictionarySection::set_title(const String &in_title) {
	button->set_text(in_title);
}

void FontDictionarySection::show_fold(bool in_unfolded) {
	if (button->is_pressed() != in_unfolded) {
		button->set_pressed(in_unfolded);
	}
}

void FontDictionarySection::apply_fold(EditorProperty *in_owner) {
	Object *edited = in_owner->get_edited_object();
	if (in_owner->get_edited_property_value().get_type() == Variant::NIL) {
		edited->set(in_owner->get_edited_property(), Dictionary());
	}
	edited->editor_set_section_unfold(in_owner->get_edited_property(), button->is_pressed());
}

void FontDictionarySection::_build_panel(EditorProperty *in_owner, const Callable &in_on_page) {
	panel = heap_new(MarginContainer);
	panel->set_theme_type_variation("MarginContainer4px");
	in_owner->add_child(panel);
	in_owner->set_bottom_editor(panel);

	VBoxContainer *column = heap_new(VBoxContainer);
	column->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	panel->add_child(column);

	rows = heap_new(VBoxContainer);
	rows->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	column->add_child(rows);

	paginator = heap_new(EditorPaginator);
	paginator->connect("page_changed", in_on_page);
	column->add_child(paginator);
}

void FontDictionarySection::begin_rows(EditorProperty *in_owner, int in_count, const Callable &in_on_page) {
	rebuilding = true;
	if (!panel) {
		_build_panel(in_owner, in_on_page);
	} else {
		// A row may be the sender of the signal that got here, so it cannot be freed yet.
		for (int i = rows->get_child_count() - 1; i >= 0; i--) {
			rows->get_child(i)->queue_destroy();
		}
	}

	const FontConfigRules::Page page = FontConfigRules::page_of(in_count, page_index, page_length);
	page_index = page.index;
	page_rows = page.rows;
	paginator->update(page.index, page.last);
	paginator->set_visible(page.last > 0);
}

void FontDictionarySection::add(Control *in_row) {
	rows->add_child(in_row);
}

void FontDictionarySection::add_removable(EditorProperty *in_row, const Ref<Texture2D> &in_icon, const Callable &in_on_remove, const Variant &in_key) {
	HBoxContainer *line = heap_new(HBoxContainer);
	rows->add_child(line);
	line->add_child(in_row);
	in_row->set_h_size_flags(Control::SIZE_EXPAND_FILL);

	Button *remove_button = heap_new(Button);
	remove_button->set_button_icon(in_icon);
	remove_button->set_accessibility_name(TTRC("Remove"));
	line->add_child(remove_button);
	remove_button->connect(SCENE_NAME(pressed), in_on_remove.bind(remove_button, in_key));
}

void FontDictionarySection::close(EditorProperty *in_owner) {
	if (!panel) {
		return;
	}
	in_owner->set_bottom_editor(nullptr);
	heap_delete(panel);
	panel = nullptr;
}

void setup_font_row(EditorProperty *in_row, const FontRow &in_text) {
	in_row->set_label(in_text.label);
	in_row->set_tooltip_text(in_text.tooltip);
	in_row->set_selectable(false);
	in_row->connect("property_changed", in_text.on_changed);
	in_row->connect("object_id_selected", in_text.on_object_selected);
}

void popup_menu_below(Control *in_owner, PopupMenu *in_menu) {
	const float height = in_owner->get_size().height * in_owner->get_global_transform().get_scale().y;
	in_menu->set_position(in_owner->get_screen_position() + Size2(0, height));
	in_menu->reset_size();
	in_menu->popup();
}
