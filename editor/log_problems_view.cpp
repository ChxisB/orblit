/**************************************************************************/
/*  log_problems_view.cpp                                                 */
/**************************************************************************/

#include "editor/log_problems_view.h"

#include "editor/editor_string_names.h"
#include "editor/themes/editor_scale.h"
#include "editor/widgets/editor_board.h"
#include "scene/ui/button.h"
#include "scene/ui/label.h"
#include "scene/ui/panel_container.h"
#include "scene/ui/rich_text_label.h"
#include "scene/ui/scroll_container.h"
#include "scene/ui/texture_rect.h"

// Spacing runs on a grid of four.
static constexpr int GAP = 8;

namespace {

Label *make_label(const String &in_text, const StringName &in_variation) {
	Label *label = heap_new(Label);
	label->set_text(in_text);
	label->set_theme_type_variation(in_variation);
	label->set_autowrap_mode(TextSystem::AUTOWRAP_WORD_SMART);
	label->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	return label;
}

} // namespace

void LogProblemsView::_notification(int in_what) {
	if (in_what != NOTIFICATION_THEME_CHANGED) {
		return;
	}
	said->add_theme_font_override("normal_font", get_theme_font(CACHED_NAME("output_source"), EditorStringName(EditorFonts)));
	said->add_theme_font_size_override("normal_font_size", get_theme_font_size(CACHED_NAME("output_source_size"), EditorStringName(EditorFonts)));
	engine_line->set_button_icon(get_editor_theme_icon(CACHED_NAME("GuiTreeArrowRight")));
}

void LogProblemsView::_add_card(const LogProblem &in_problem) {
	PanelContainer *card = heap_new(PanelContainer);
	card->set_theme_type_variation("BoardCard");
	HBoxContainer *row = heap_new(HBoxContainer);
	row->add_theme_constant_override("separation", GAP * EDSCALE);
	card->add_child(row);

	TextureRect *icon = heap_new(TextureRect);
	icon->set_texture(get_editor_theme_icon(in_problem.warning ? CACHED_NAME("StatusWarning") : CACHED_NAME("StatusError")));
	icon->set_stretch_mode(TextureRect::STRETCH_KEEP_CENTERED);
	row->add_child(icon);

	VBoxContainer *words = heap_new(VBoxContainer);
	words->set_h_size_flags(SIZE_EXPAND_FILL);
	words->add_child(make_label(in_problem.title, "BoardCardTitle"));
	Label *detail = make_label(String(), "BoardNote");
	words->add_child(detail);
	details.push_back(detail);
	row->add_child(words);

	if (!in_problem.path.is_empty()) {
		Button *open = heap_new(Button);
		open->set_text(problem_function(in_problem.path).is_empty() ? TTRC("Open the Line") : TTRC("Open the Step"));
		open->set_theme_type_variation("LauncherOutlineButton");
		open->set_v_size_flags(SIZE_SHRINK_CENTER);
		open->connect(SCENE_NAME(pressed), open_place.bind(in_problem.path, in_problem.line));
		row->add_child(open);
	}
	cards->add_child(card);
}

void LogProblemsView::_show_details(const Vector<LogProblem> &in_problems) {
	for (int i = 0; i < in_problems.size(); i++) {
		const LogProblem &problem = in_problems[i];
		PackedStringArray parts;
		if (!problem.path.is_empty()) {
			parts.push_back(problem_place(problem) + ".");
		}
		if (problem.count > 1) {
			parts.push_back(vformat(TTR("Happened %d times."), problem.count));
		}
		details[i]->set_text(String(" ").join(parts));
		details[i]->set_visible(!parts.is_empty());
	}
}

void LogProblemsView::_show_said(const Vector<LogEntry> &in_said) {
	said->clear();
	const Color quiet = get_theme_color(SCENE_NAME(font_color), EditorStringName(Editor)) * Color(1, 1, 1, 0.6);
	for (const LogEntry &line : in_said) {
		said->push_color(quiet);
		said->add_text(line.clock + "  ");
		said->pop();
		if (line.count > 1) {
			said->add_text(vformat("(%d) ", line.count));
		}
		if (line.rich) {
			said->append_text(line.text);
			said->pop_all();
		} else {
			said->add_text(line.text);
		}
		said->add_newline();
	}
}

void LogProblemsView::_show_engine_line(int in_lines) {
	engine_line->set_visible(in_lines > 0);
	engine_line->set_text(vformat(TTRN("%d more message from the editor. See Everything.", "%d more messages from the editor. See Everything.", in_lines), in_lines));
}

void LogProblemsView::show_digest(const LogDigest &in_digest, bool in_some_hidden) {
	while (details.size() < in_digest.problems.size()) {
		_add_card(in_digest.problems[details.size()]);
	}
	_show_details(in_digest.problems);
	if (in_digest.said_revision != said_revision) {
		said_revision = in_digest.said_revision;
		_show_said(in_digest.said);
	}
	said_title->set_visible(!in_digest.said.is_empty());
	said->set_visible(!in_digest.said.is_empty());
	_show_engine_line(in_digest.engine_lines);

	const bool quiet = in_digest.problems.is_empty() && in_digest.said.is_empty();
	empty->set_title(in_some_hidden ? TTR("Nothing to show") : TTR("No problems"));
	empty->set_note(in_some_hidden ? TTR("Errors or warnings are hidden. Turn them on under the three dots.") : TTR("What your game prints shows up here."));
	empty->set_visible(quiet);
	scroll->set_visible(!quiet);
}

void LogProblemsView::reset() {
	while (cards->get_child_count() > 0) {
		Entity *card = cards->get_child(0);
		cards->remove_child(card);
		card->queue_destroy();
	}
	details.clear();
	said->clear();
	said_revision = 0;
}

void LogProblemsView::_build_list() {
	scroll = heap_new(ScrollContainer);
	scroll->set_v_size_flags(SIZE_EXPAND_FILL);
	scroll->set_horizontal_scroll_mode(ScrollContainer::SCROLL_MODE_DISABLED);
	add_child(scroll);

	VBoxContainer *list = heap_new(VBoxContainer);
	list->set_h_size_flags(SIZE_EXPAND_FILL);
	list->add_theme_constant_override("separation", GAP * EDSCALE);
	scroll->add_child(list);

	cards = heap_new(VBoxContainer);
	cards->add_theme_constant_override("separation", GAP * EDSCALE);
	list->add_child(cards);

	said_title = make_label(TTRC("Then your game said"), "BoardNote");
	list->add_child(said_title);

	said = heap_new(RichTextLabel);
	said->set_use_bbcode(true);
	said->set_fit_content(true);
	said->set_selection_enabled(true);
	said->set_context_menu_enabled(true);
	list->add_child(said);
}

LogProblemsView::LogProblemsView(const Callable &in_open_place) :
		open_place(in_open_place) {
	empty = heap_new(EditorEmptyState("StatusSuccess", TTRC("No problems"), TTRC("What your game prints shows up here.")));
	empty->set_v_size_flags(SIZE_EXPAND_FILL);
	add_child(empty);

	_build_list();

	engine_line = heap_new(Button);
	engine_line->set_theme_type_variation(SCENE_NAME(FlatButton));
	engine_line->set_text_alignment(HORIZONTAL_ALIGNMENT_LEFT);
	engine_line->set_clip_text(true);
	add_child(engine_line);
}
