/**************************************************************************/
/*  export_options_page.cpp                                               */

#include "export_options_page.h"

#include "core/object/callable_mp.h"
#include "editor/export/editor_export_platform.h"
#include "editor/export/export_dialog_host.h"
#include "editor/export/export_preset_header.h"
#include "editor/inspector/editor_inspector.h"
#include "scene/ui/line_edit.h"

ExportOptionsPage::ExportOptionsPage(ExportDialogHost *in_host, ExportPresetHeader *in_header) {
	host = in_host;
	header = in_header;
	set_name(TTRC("Options"));
	set_v_size_flags(Control::SIZE_EXPAND_FILL);

	filter_edit = heap_new(LineEdit);
	filter_edit->set_placeholder(TTRC("Filter Options"));
	filter_edit->set_accessibility_name(TTRC("Filter Options"));
	filter_edit->set_clear_button_enabled(true);
	filter_edit->set_virtual_keyboard_show_on_focus(false);
	filter_edit->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	filter_edit->connect(SCENE_NAME(text_changed), member_callable(this, &ExportOptionsPage::_filter_changed));
	add_child(filter_edit);

	inspector = heap_new(EditorInspector);
	inspector->set_mark_unsaved(false);
	inspector->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	inspector->set_use_doc_hints(true);
	inspector->register_text_enter(filter_edit);
	inspector->set_use_filter(true);
	add_child(inspector);
	inspector->connect("property_edited", member_callable(this, &ExportOptionsPage::_property_edited));
	inspector->edit(nullptr);
}

void ExportOptionsPage::_notification(int in_what) {
	if (in_what == NOTIFICATION_THEME_CHANGED) {
		filter_edit->set_right_icon(get_editor_theme_icon(CACHED_NAME("Search")));
	}
}

void ExportOptionsPage::show_preset(const Ref<EditorExportPreset> &in_preset) {
	if (inspector->get_edited_object() != in_preset.ptr()) {
		in_preset->update_value_overrides();
	}
	inspector->set_object_class(in_preset->get_platform()->get_class_name());
	inspector->edit(in_preset.ptr());
}

void ExportOptionsPage::clear() {
	inspector->edit(nullptr);
}

void ExportOptionsPage::apply_filter() {
	_filter_changed(filter_edit->get_text());
}

void ExportOptionsPage::focus_filter() {
	filter_edit->grab_focus();
	filter_edit->select_all();
	filter_edit->accept_event();
}

void ExportOptionsPage::_filter_changed(const String &in_filter) {
	const bool searching = !in_filter.is_empty();
	header->set_search_active(searching);

	const Ref<EditorExportPreset> current = host->find_current_preset();
	if (current.is_valid()) {
		current->set_options_search_active(searching);
	}
}

void ExportOptionsPage::_property_edited(const String &in_property) {
	host->reload_current_preset();
}
