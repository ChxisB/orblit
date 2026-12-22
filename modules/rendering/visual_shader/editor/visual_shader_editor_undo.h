/**************************************************************************/
/*  visual_shader_editor_undo.h                                           */

#pragma once

#include "../shader_graph.h"
#include "../visual_shader.h"

#include "core/object/object.h"
#include "editor/editor_undo_redo_manager.h"
#include "scene/ui/graph_edit.h"

// Undo steps that keep the shader graph and the graph view in step. Both sides must always be
// changed together, and undo plays the steps backwards, so the order of the calls matters.
namespace VisualShaderEditorUndo {

// The graph editor names nodes by string, while the shader graph uses ids.
inline ShaderGraph::Connection link_of(const GraphEdit::Connection &in_link) {
	return { int(String(in_link.from_node).to_int()), in_link.from_port, int(String(in_link.to_node).to_int()), in_link.to_port };
}

inline void queue_view_refresh(EditorUndoRedoManager *in_history, Object *in_view, VisualShader::Type in_type, int in_node_id) {
	in_history->add_do_method(in_view, "update_node", in_type, in_node_id);
	in_history->add_undo_method(in_view, "update_node", in_type, in_node_id);
}

struct GraphTarget {
	EditorUndoRedoManager *history;
	Object *model; // The ShaderGraph that is edited.
	Object *view; // The VisualShaderGraphPlugin that shows it.
	VisualShader::Type type;

	// Do removes the link. Undo restores it with the given connect method.
	void unlink(const ShaderGraph::Connection &in_link, const char *in_undo_method) const {
		history->add_do_method(model, "disconnect_nodes", in_link.from_node, in_link.from_port, in_link.to_node, in_link.to_port);
		history->add_undo_method(model, in_undo_method, in_link.from_node, in_link.from_port, in_link.to_node, in_link.to_port);
		history->add_do_method(view, "disconnect_nodes", type, in_link.from_node, in_link.from_port, in_link.to_node, in_link.to_port);
		history->add_undo_method(view, "connect_nodes", type, in_link.from_node, in_link.from_port, in_link.to_node, in_link.to_port);
	}

	// Do adds the link with the given connect method. Undo removes it.
	void link(const ShaderGraph::Connection &in_link, const char *in_do_method) const {
		history->add_do_method(model, in_do_method, in_link.from_node, in_link.from_port, in_link.to_node, in_link.to_port);
		history->add_undo_method(model, "disconnect_nodes", in_link.from_node, in_link.from_port, in_link.to_node, in_link.to_port);
		history->add_do_method(view, "connect_nodes", type, in_link.from_node, in_link.from_port, in_link.to_node, in_link.to_port);
		history->add_undo_method(view, "disconnect_nodes", type, in_link.from_node, in_link.from_port, in_link.to_node, in_link.to_port);
	}

	void refresh_view(int in_node_id) const {
		queue_view_refresh(history, view, type, in_node_id);
	}
};

} // namespace VisualShaderEditorUndo
