/**************************************************************************/
/*  entity_spatial_selection_walk.h                                       */

#pragma once

#include "editor/editor_data.h"
#include "editor/scene/spatial/entity_spatial_editor_viewport.h"

namespace EntitySelectionWalk {

// Visits the top level selected spatial nodes that have editor data.
template <typename Visit>
void for_each_selected_item(EditorSelection &in_selection, Visit &&in_visit) {
	for (Entity *node : in_selection.get_top_selected_node_list()) {
		Entity3D *spatial = Object::cast_to<Entity3D>(node);
		if (!spatial) {
			continue;
		}
		Entity3DEditorSelectedItem *item = in_selection.get_node_editor_data<Entity3DEditorSelectedItem>(spatial);
		if (item) {
			in_visit(*spatial, *item);
		}
	}
}

} //namespace EntitySelectionWalk
