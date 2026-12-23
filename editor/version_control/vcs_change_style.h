/**************************************************************************/
/*  vcs_change_style.h                                                    */

#pragma once

#include "core/containers/hash_map.h"
#include "editor/version_control/editor_vcs_interface.h"
#include "scene/resources/texture.h"
#include "scene/resources/theme.h"

// The word, color and icon that show each kind of change in the file lists.
class VCSChangeStyle final {
public:
	struct Look {
		String label;
		StringName color_name;
		StringName icon_name;
		// Read from the editor theme, so empty until apply_theme() has run.
		Color color{};
		Ref<Texture> icon{};
	};

private:
	HashMap<EditorVCSInterface::ChangeType, Look> looks;

	void _add(EditorVCSInterface::ChangeType in_change, const Look &in_look);

public:
	void apply_theme(const Ref<Theme> &in_theme);
	[[nodiscard]] Look look_of(EditorVCSInterface::ChangeType in_change) const;

	VCSChangeStyle();
};
