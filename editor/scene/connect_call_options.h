/**************************************************************************/
/*  connect_call_options.h                                                */

#pragma once

#include "editor/scene/signal_connection_data.h"
#include "scene/ui/box_container.h"

class CheckBox;
class ConnectDialogBinds;
class EditorInspector;
class EditorVariantTypeOptionButton;
class Entity;
class SpinBox;

// The advanced half of the connect dialog: extra call arguments, unbinds and connection flags.
class ConnectCallOptions final : public VBoxContainer {
	ORBLIT_CLASS(ConnectCallOptions, VBoxContainer);

	ConnectDialogBinds *cdbinds = nullptr;
	EditorVariantTypeOptionButton *type_list = nullptr;
	EditorInspector *bind_editor = nullptr;
	SpinBox *unbind_count = nullptr;
	CheckBox *deferred = nullptr;
	CheckBox *one_shot = nullptr;
	CheckBox *append_source = nullptr;

	void _build_binds();
	void _build_flags();
	void _add_bind();
	void _remove_bind(const String &in_property);

public:
	void edit_binds();
	void load(const SignalConnectionData &in_connection, int in_signal_argument_count);
	void set_target(Entity *in_target);

	[[nodiscard]] int get_unbinds() const;
	[[nodiscard]] Vector<Variant> get_binds() const;
	[[nodiscard]] uint32_t get_flags() const;

	ConnectCallOptions();
	~ConnectCallOptions() override;
};
