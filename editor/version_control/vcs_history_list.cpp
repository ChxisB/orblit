/**************************************************************************/
/*  vcs_history_list.cpp                                                  */

#include "vcs_history_list.h"

#include "editor/version_control/vcs_widgets.h"

VCSHistoryList::VCSHistoryList() {
	_build_heading();

	tree = heap_new(Tree);
	tree->set_custom_minimum_size(Size2(200, 160));
	tree->create_item();
	tree->set_hide_root(true);
	tree->set_select_mode(Tree::SELECT_ROW);
	// The first line of the message, then the author.
	tree->set_columns(2);
	tree->set_column_custom_minimum_width(0, 40);
	tree->set_column_custom_minimum_width(1, 20);
	tree->set_theme_type_variation("TreeSecondary");
	add_child(tree);
}

void VCSHistoryList::_build_heading() {
	HBoxContainer *heading = heap_new(HBoxContainer);
	add_child(heading);
	vcs_widgets::add_caption(heading, TTR("Commit List"));

	size_select = heap_new(OptionButton);
	size_select->set_tooltip_text(TTR("Commit list size"));
	for (const int size : { 10, 20, 30 }) {
		size_select->add_item(itos(size));
		size_select->set_item_metadata(-1, size);
	}
	heading->add_child(size_select);
}

int VCSHistoryList::page_size() const {
	return size_select->get_selected_metadata();
}

void VCSHistoryList::clear() {
	tree->get_root()->clear_children();
}

void VCSHistoryList::add_commit(const EditorVCSInterface::Commit &in_commit) {
	const String title = vcs_rules::summary_of(in_commit.msg);

	Dictionary details;
	details[CACHED_NAME("commit_id")] = in_commit.id;
	details[CACHED_NAME("commit_title")] = title;
	details[CACHED_NAME("commit_subtitle")] = vcs_rules::body_of(in_commit.msg);
	details[CACHED_NAME("commit_unix_timestamp")] = in_commit.unix_timestamp;
	details[CACHED_NAME("commit_author")] = in_commit.author;
	details[CACHED_NAME("commit_date_string")] = vcs_rules::date_string(in_commit.unix_timestamp, in_commit.offset_minutes);

	TreeItem *item = tree->create_item();
	item->set_text(0, title);
	item->set_text(1, in_commit.author.strip_edges());
	item->set_metadata(0, details);
}

Dictionary VCSHistoryList::_selected_details() const {
	return tree->get_selected()->get_metadata(0);
}

String VCSHistoryList::selected_title() const {
	return _selected_details()[CACHED_NAME("commit_title")];
}

vcs_rules::CommitHeader VCSHistoryList::selected_header() const {
	const Dictionary details = _selected_details();
	return {
		details[CACHED_NAME("commit_id")],
		details[CACHED_NAME("commit_author")],
		details[CACHED_NAME("commit_date_string")],
		details[CACHED_NAME("commit_subtitle")],
	};
}
