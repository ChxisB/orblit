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

void set_columns(Tree *p_tree, const Vector<String> &p_titles) {
	p_tree->set_hide_root(true);
	p_tree->set_hide_folding(true);
	p_tree->set_columns(p_titles.size());
	p_tree->set_column_titles_visible(true);
	for (int i = 0; i < p_titles.size(); i++) {
		p_tree->set_column_title(i, p_titles[i]);
		p_tree->set_column_expand(i, i == 0);
		p_tree->set_column_clip_content(i, true);
		p_tree->set_column_custom_minimum_width(i, (i == 0 ? 120 : 80) * EDSCALE);
	}
}

TreeItem *add_row(Tree *p_tree, const Vector<String> &p_cells) {
	TreeItem *row = p_tree->create_item(p_tree->get_root());
	for (int i = 0; i < p_cells.size(); i++) {
		row->set_text(i, p_cells[i]);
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

void SwarmDebuggerPanel::_fill_tables(const Array &p_tables) {
	tables->clear();
	tables->create_item();
	for (const Variant &entry : p_tables) {
		const Array table = entry;
		ERR_CONTINUE(table.size() != 2);
		add_row(tables, { String(table[0]), String::num_int64(table[1]) });
	}
}

void SwarmDebuggerPanel::_fill_systems(const Array &p_systems) {
	systems->clear();
	systems->create_item();
	for (const Variant &entry : p_systems) {
		const Array system = entry;
		ERR_CONTINUE(system.size() != 4);
		const int phase = system[1];
		ERR_CONTINUE(phase < 0 || phase >= 4);
		add_row(systems, { String(system[0]), RTR(PHASE_NAMES[phase]), bool(system[2]) ? RTR("Parallel") : RTR("Alone"), vformat("%d us", int64_t(system[3])) });
	}
}

void SwarmDebuggerPanel::set_snapshot(const Array &p_snapshot) {
	if (p_snapshot.size() != 4) {
		summary->set_text(TTR("The running game has no Swarm world."));
		_fill_tables(Array());
		_fill_systems(Array());
		return;
	}
	summary->set_text(vformat(TTR("%d motes. Parallel systems are %s."), int64_t(p_snapshot[0]), bool(p_snapshot[1]) ? TTR("on") : TTR("off")));
	_fill_tables(p_snapshot[2]);
	_fill_systems(p_snapshot[3]);
}

void SwarmDebuggerPanel::started() {
	set_snapshot(Array());
	refresh_timer->start();
}

void SwarmDebuggerPanel::stopped() {
	refresh_timer->stop();
}

SwarmDebuggerPanel::SwarmDebuggerPanel(const Callable &p_request_snapshot) :
		request_snapshot(p_request_snapshot) {
	summary = memnew(Label);
	add_child(summary);

	HSplitContainer *split = memnew(HSplitContainer);
	split->set_v_size_flags(SIZE_EXPAND_FILL);
	add_child(split);

	tables = memnew(Tree);
	tables->set_h_size_flags(SIZE_EXPAND_FILL);
	set_columns(tables, { TTR("Components"), TTR("Motes") });
	split->add_child(tables);

	systems = memnew(Tree);
	systems->set_h_size_flags(SIZE_EXPAND_FILL);
	set_columns(systems, { TTR("System"), TTR("Phase"), TTR("Mode"), TTR("Last run") });
	split->add_child(systems);

	refresh_timer = memnew(Timer);
	refresh_timer->set_wait_time(1.0);
	refresh_timer->connect("timeout", callable_mp(this, &SwarmDebuggerPanel::_tick));
	add_child(refresh_timer);

	set_snapshot(Array());
}
