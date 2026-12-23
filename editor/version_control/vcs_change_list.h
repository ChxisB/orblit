/**************************************************************************/
/*  vcs_change_list.h                                                     */

#pragma once

#include "editor/version_control/vcs_change_style.h"
#include "scene/ui/box_container.h"
#include "scene/ui/button.h"
#include "scene/ui/tree.h"

// A titled list of changed files. The title row holds buttons that act on the
// whole list, and each file row holds buttons that act on that file.
class VCSChangeList final : public VBoxContainer {
	ORBLIT_CLASS(VCSChangeList, VBoxContainer)

public:
	// Sent with the tree's "button_clicked" signal.
	enum RowButton {
		BUTTON_TYPE_OPEN = 0,
		BUTTON_TYPE_DISCARD = 1,
	};

private:
	struct HeaderButton {
		Button *button = nullptr;
		StringName icon_name;
	};

	struct RowAction {
		StringName icon_name;
		RowButton id = BUTTON_TYPE_OPEN;
		String tooltip;
	};

	HBoxContainer *header = nullptr;
	Tree *tree = nullptr;
	LocalVector<HeaderButton> header_buttons;
	LocalVector<RowAction> row_actions;

public:
	Button *add_header_button(const StringName &in_icon_name, const String &in_tooltip);
	void add_row_button(const StringName &in_icon_name, RowButton in_id, const String &in_tooltip);
	void refresh_icons();

	[[nodiscard]] Tree *files() const { return tree; }
	void clear_files();
	void add_file(const String &in_path, EditorVCSInterface::ChangeType in_change, const VCSChangeStyle &in_style);
	[[nodiscard]] bool is_empty() const;

	[[nodiscard]] static String path_of(const TreeItem *in_item);
	[[nodiscard]] static EditorVCSInterface::ChangeType change_of(const TreeItem *in_item);

	explicit VCSChangeList(const String &in_title);
};
