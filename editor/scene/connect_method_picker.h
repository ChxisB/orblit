/**************************************************************************/
/*  connect_method_picker.h                                               */

#pragma once

#include "editor/scene/connection_rules.h"
#include "scene/ui/dialogs.h"

class CheckButton;
class ConnectDialog;
class Label;
class LineEdit;
class Tree;
class TreeItem;
class VBoxContainer;

// The popup that lists the methods of the target node a signal can be connected to.
class ConnectMethodPicker final : public AcceptDialog {
	ORBLIT_CLASS(ConnectMethodPicker, AcceptDialog);

	ConnectDialog *owner = nullptr;
	LineEdit *search = nullptr;
	Tree *tree = nullptr;
	Label *empty_label = nullptr;
	CheckButton *script_only = nullptr;
	CheckButton *compatible_only = nullptr;

	CheckButton *_add_toggle(VBoxContainer *in_parent, const String &in_text, const String &in_metadata_key);
	void _toggled(const CheckButton *in_toggle, const String &in_metadata_key);
	void _method_selected();

	[[nodiscard]] connection_rules::MethodFilter _make_filter() const;
	void _add_script_section(TreeItem *in_root, Entity *in_target, const connection_rules::MethodFilter &in_filter);
	void _add_class_sections(TreeItem *in_root, const StringName &in_class, const connection_rules::MethodFilter &in_filter);
	void _add_methods(TreeItem *in_section, const List<MethodInfo> &in_methods);

public:
	void open();
	void refresh();
	void clear_selection();
	void update_theme();

	explicit ConnectMethodPicker(ConnectDialog *in_owner);
};
