/**************************************************************************/
/*  graph_edit_arranger.h                                                 */

#pragma once

#include "core/containers/hash_map.h"
#include "core/containers/hash_set.h"
#include "core/object/ref_counted.h"

class GraphEdit;

class GraphEditArranger : public RefCounted {
	ORBLIT_SOFTCLASS(GraphEditArranger, RefCounted);

	enum SET_OPERATIONS {
		IS_EQUAL,
		IS_SUBSET,
		DIFFERENCE,
		UNION,
	};

	GraphEdit *graph_edit = nullptr;
	bool arranging_graph = false;

	int _set_operations(SET_OPERATIONS in_operation, HashSet<StringName> &out_u, const HashSet<StringName> &out_v);
	HashMap<int, Vector<StringName>> _layering(const HashSet<StringName> &out_selected_nodes, const HashMap<StringName, HashSet<StringName>> &out_upper_neighbours);
	Vector<StringName> _split(const Vector<StringName> &out_layer, const HashMap<StringName, Dictionary> &out_crossings);
	void _horizontal_alignment(Dictionary &out_root, Dictionary &out_align, const HashMap<int, Vector<StringName>> &out_layers_arg, const HashMap<StringName, HashSet<StringName>> &out_upper_neighbours, const HashSet<StringName> &out_selected_nodes);
	void _crossing_minimisation(HashMap<int, Vector<StringName>> &out_layers_arg, const HashMap<StringName, HashSet<StringName>> &out_upper_neighbours);
	void _calculate_inner_shifts(Dictionary &out_inner_shifts, const Dictionary &out_root, const Dictionary &out_node_names, const Dictionary &out_align, const HashSet<StringName> &out_block_heads, const HashMap<StringName, Pair<int, int>> &out_port_info);
	float _calculate_threshold(const StringName &in_v_arg, const StringName &in_w, const Dictionary &out_node_names, const HashMap<int, Vector<StringName>> &out_layers_arg, const Dictionary &out_root, const Dictionary &out_align, const Dictionary &out_inner_shift, real_t in_current_threshold, const HashMap<StringName, Vector2> &out_node_positions);
	void _place_block(const StringName &in_v_arg, float in_delta_arg, const HashMap<int, Vector<StringName>> &out_layers_arg, const Dictionary &out_root, const Dictionary &out_align, const Dictionary &out_node_name, const Dictionary &out_inner_shift, Dictionary &out_sink, Dictionary &out_shift, HashMap<StringName, Vector2> &out_node_positions);

public:
	void arrange_nodes();

	GraphEditArranger(GraphEdit *in_graph_edit) :
			graph_edit(in_graph_edit) {}
};
