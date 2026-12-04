/**************************************************************************/
/*  vcs_change_style.cpp                                                  */

#include "vcs_change_style.h"

#include "editor/editor_string_names.h"

void VCSChangeStyle::_add(EditorVCSInterface::ChangeType in_change, const Look &in_look) {
	looks[in_change] = in_look;
}

VCSChangeStyle::VCSChangeStyle() {
	_add(EditorVCSInterface::CHANGE_TYPE_NEW, { TTR("New"), "success_color", "StatusSuccess" });
	_add(EditorVCSInterface::CHANGE_TYPE_MODIFIED, { TTR("Modified"), "warning_color", "StatusWarning" });
	_add(EditorVCSInterface::CHANGE_TYPE_RENAMED, { TTR("Renamed"), "warning_color", "StatusWarning" });
	_add(EditorVCSInterface::CHANGE_TYPE_DELETED, { TTR("Deleted"), "error_color", "StatusError" });
	_add(EditorVCSInterface::CHANGE_TYPE_TYPECHANGE, { TTR("Typechange"), "font_color", "StatusWarning" });
	_add(EditorVCSInterface::CHANGE_TYPE_UNMERGED, { TTR("Unmerged"), "warning_color", "StatusWarning" });
}

void VCSChangeStyle::apply_theme(const Ref<Theme> &in_theme) {
	for (KeyValue<EditorVCSInterface::ChangeType, Look> &entry : looks) {
		Look &look = entry.value;
		look.color = in_theme->get_color(look.color_name, EditorStringName(Editor));
		look.icon = in_theme->get_icon(look.icon_name, EditorStringName(EditorIcons));
	}
}

VCSChangeStyle::Look VCSChangeStyle::look_of(EditorVCSInterface::ChangeType in_change) const {
	const Look *look = looks.getptr(in_change);
	return look ? *look : Look();
}
