/**************************************************************************/
/*  swarm_debugger_panel.cpp                                              */

#include "swarm_debugger_panel.h"

#include "core/object/callable_mp.h"
#include "editor/themes/editor_scale.h"
#include "scene/stage/timer.h"
#include "scene/ui/label.h"
#include "scene/ui/split_container.h"
#include "scene/ui/tree.h"

namespace {

const char *PHASE_NAMES[] = { "Pre update", "Update", "Post update", "Physics" };

void set_columns(Tree *in_tree_arg, const Vector<String> &in_titles) {
	in_tree_arg->set_hide_root(true);
	in_tree_arg->set_hide_folding(true);
	in_tree_arg->set_columns(in_titles.size());
	in_tree_arg->set_column_titles_visible(true);
	for (int i = 0; i < in_titles.size(); i++) {
		in_tree_arg->set_column_title(i, in_titles[i]);
		in_tree_arg->set_column_expand(i, i == 0);
		in_tree_arg->set_column_clip_content(i, true);
		in_tree_arg->set_column_custom_minimum_width(i, (i == 0 ? 120 : 80) * EDSCALE);
	}
}

TreeItem *add_row(Tree *in_tree_arg, const Vector<String> &in_cells) {
	TreeItem *row = in_tree_arg->create_item(in_tree_arg->get_root());
	for (int i = 0; i < in_cells.size(); i++) {
		row->set_text(i, in_cells[i]);
		row->set_text_alignment(i, i > 0 ? HORIZONTAL_ALIGNMENT_RIGHT : HORIZONTAL_ALIGNMENT_LEFT);
	}
	return row;
}

} // namespace

void SwarmDebuggerPanel::_tick() {
	if (is_visible_in_stage()) {
		request_snapshot.call();
	}
}

void SwarmDebuggerPanel::_fill_tables(const Array &in_tables) {
	tables->clear();
	tables->create_item();
	for (const Variant &entry : in_tables) {
		const Array table = entry;
		CONTINUE_IF(table.size() != 2);
		add_row(tables, { String(table[0]), String::num_int64(table[1]) });
	}
}

void SwarmDebuggerPanel::_fill_systems(const Array &in_systems) {
	systems->clear();
	systems->create_item();
	for (const Variant &entry : in_systems) {
		const Array system = entry;
		CONTINUE_IF(system.size() != 4);
		const int phase = system[1];
		CONTINUE_IF(phase < 0 || phase >= 4);
		add_row(systems, { String(system[0]), RTR(PHASE_NAMES[phase]), bool(system[2]) ? RTR("Parallel") : RTR("Alone"), vformat("%d us", int64_t(system[3])) });
	}
}

void SwarmDebuggerPanel::set_snapshot(const Array &in_snapshot) {
	if (in_snapshot.size() != 4) {
		summary->set_text(TTR("The running game has no Swarm world."));
		_fill_tables(Array());
		_fill_systems(Array());
		return;
	}
	summary->set_text(vformat(TTR("%d motes. Parallel systems are %s."), int64_t(in_snapshot[0]), bool(in_snapshot[1]) ? TTR("on") : TTR("off")));
	_fill_tables(in_snapshot[2]);
	_fill_systems(in_snapshot[3]);
}

void SwarmDebuggerPanel::started() {
	set_snapshot(Array());
	refresh_timer->start();
}

void SwarmDebuggerPanel::stopped() {
	refresh_timer->stop();
}

SwarmDebuggerPanel::SwarmDebuggerPanel(const Callable &in_request_snapshot) :
		request_snapshot(in_request_snapshot) {
	summary = heap_new(Label);
	add_child(summary);

	HSplitContainer *split = heap_new(HSplitContainer);
	split->set_v_size_flags(SIZE_EXPAND_FILL);
	add_child(split);

	tables = heap_new(Tree);
	tables->set_h_size_flags(SIZE_EXPAND_FILL);
	set_columns(tables, { TTR("Components"), TTR("Motes") });
	split->add_child(tables);

	systems = heap_new(Tree);
	systems->set_h_size_flags(SIZE_EXPAND_FILL);
	set_columns(systems, { TTR("System"), TTR("Phase"), TTR("Mode"), TTR("Last run") });
	split->add_child(systems);

	refresh_timer = heap_new(Timer);
	refresh_timer->set_wait_time(1.0);
	refresh_timer->connect("timeout", member_callable(this, &SwarmDebuggerPanel::_tick));
	add_child(refresh_timer);

	set_snapshot(Array());
}
