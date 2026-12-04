/**************************************************************************/
/*  connect_call_options.cpp                                              */

#include "connect_call_options.h"

#include "core/object/callable_mp.h"
#include "editor/inspector/editor_inspector.h"
#include "editor/scene/connect_dialog_binds.h"
#include "editor/widgets/editor_variant_type_selectors.h"
#include "scene/ui/button.h"
#include "scene/ui/check_box.h"
#include "scene/ui/flow_container.h"
#include "scene/ui/spin_box.h"

void ConnectCallOptions::_add_bind() {
	cdbinds->add_default(type_list->get_selected_type());
}

void ConnectCallOptions::_remove_bind(const String &in_property) {
	const int idx = in_property.get_slicec('/', 1).to_int() - 1;

	RETURN_IF_BAD_INDEX(idx, cdbinds->params.size());
	cdbinds->params.remove_at(idx);
	cdbinds->notify_changed();
}

void ConnectCallOptions::edit_binds() {
	bind_editor->edit(cdbinds);
}

void ConnectCallOptions::load(const SignalConnectionData &in_connection, int in_signal_argument_count) {
	deferred->set_pressed(in_connection.flags & Object::CONNECT_DEFERRED);
	one_shot->set_pressed(in_connection.flags & Object::CONNECT_ONE_SHOT);
	append_source->set_pressed(in_connection.flags & Object::CONNECT_APPEND_SOURCE_OBJECT);

	unbind_count->set_max(in_signal_argument_count);
	unbind_count->set_value(in_connection.unbinds);

	cdbinds->params = in_connection.binds;
	cdbinds->notify_changed();
}

void ConnectCallOptions::set_target(Entity *in_target) {
	cdbinds->update_base_node_relative(in_target);
}

int ConnectCallOptions::get_unbinds() const {
	return int(unbind_count->get_value());
}

Vector<Variant> ConnectCallOptions::get_binds() const {
	return cdbinds->params;
}

uint32_t ConnectCallOptions::get_flags() const {
	uint32_t flags = 0;
	if (deferred->is_pressed()) {
		flags |= Object::CONNECT_DEFERRED;
	}
	if (one_shot->is_pressed()) {
		flags |= Object::CONNECT_ONE_SHOT;
	}
	if (!append_source->is_disabled() && append_source->is_pressed()) {
		flags |= Object::CONNECT_APPEND_SOURCE_OBJECT;
	}
	return flags;
}

static CheckBox *_add_flag(Control *in_parent, const String &in_text, const String &in_tooltip) {
	CheckBox *box = heap_new(CheckBox);
	box->set_text(in_text);
	box->set_tooltip_text(in_tooltip);
	in_parent->add_child(box);
	return box;
}

void ConnectCallOptions::_build_binds() {
	HBoxContainer *add_row = heap_new(HBoxContainer);

	type_list = heap_new(EditorVariantTypeOptionButton);
	type_list->set_accessibility_name(TTRC("Type"));
	type_list->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	type_list->populate({ Variant::NIL, Variant::OBJECT });
	add_row->add_child(type_list);

	Button *add_button = heap_new(Button);
	add_button->set_text(TTR("Add"));
	add_row->add_child(add_button);
	add_button->connect(SCENE_NAME(pressed), member_callable(this, &ConnectCallOptions::_add_bind));

	add_margin_child(TTR("Add Extra Call Argument:"), add_row);

	bind_editor = heap_new(EditorInspector);
	bind_editor->set_accessibility_name(TTRC("Extra Call Arguments:"));
	bind_editor->set_theme_type_variation("ScrollContainerSecondary");
	bind_editor->set_use_deletable_properties(true);
	bind_editor->connect("property_deleted", member_callable(this, &ConnectCallOptions::_remove_bind));
	add_margin_child(TTR("Extra Call Arguments:"), bind_editor, true);
}

void ConnectCallOptions::_build_flags() {
	FlowContainer *flow = heap_new(FlowContainer);
	add_child(flow);

	deferred = _add_flag(flow, TTR("Deferred"), TTR("Defers the signal, storing it in a queue and only firing it at idle time."));
	one_shot = _add_flag(flow, TTR("One Shot"), TTR("Disconnects the signal after its first emission."));
	append_source = _add_flag(flow, TTRC("Append Source"), TTRC("The source object is automatically sent when the signal is emitted."));
}

ConnectCallOptions::ConnectCallOptions() {
	cdbinds = heap_new(ConnectDialogBinds);

	_build_binds();

	unbind_count = heap_new(SpinBox);
	unbind_count->set_tooltip_text(TTR("Allows to drop arguments sent by signal emitter."));
	unbind_count->set_accessibility_name(TTRC("Unbind Signal Arguments:"));
	add_margin_child(TTR("Unbind Signal Arguments:"), unbind_count);

	_build_flags();
}

ConnectCallOptions::~ConnectCallOptions() {
	heap_delete(cdbinds);
}
