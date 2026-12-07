/**************************************************************************/
/*  editor_crumb.cpp                                                      */

#include "editor_crumb.h"

#include "editor/themes/editor_scale.h"
#include "scene/ui/label.h"

// A long name would widen the crumb and push the switcher off the center. A trimmed label would
// shrink to nothing in a box, so the text is cut here and keeps its width.
static const int MAX_NAME_LENGTH = 28;

static String _elide(const String &in_name_arg) {
	return in_name_arg.length() > MAX_NAME_LENGTH ? in_name_arg.left(MAX_NAME_LENGTH - 1) + U"…" : in_name_arg;
}

static Label *_make_label(const char *in_variation) {
	Label *label = heap_new(Label);
	label->set_theme_type_variation(in_variation);
	// The labels fill the height of the row, so the text is centered in it.
	label->set_vertical_alignment(VERTICAL_ALIGNMENT_CENTER);
	return label;
}

void EditorCrumb::set_location(const String &in_project, const String &in_scene_file, bool in_unsaved) {
	project->set_text(_elide(in_project));
	scene->set_text(vformat("/ %s", _elide(in_scene_file)));
	scene->set_visible(!in_scene_file.is_empty());
	unsaved->set_visible(in_unsaved);
}

String EditorCrumb::get_text() const {
	return scene->is_visible() ? vformat("%s %s", project->get_text(), scene->get_text()) : project->get_text();
}

bool EditorCrumb::is_unsaved_shown() const {
	return unsaved->is_visible();
}

EditorCrumb::EditorCrumb() {
	add_theme_constant_override("separation", EDSCALE_RND(8));

	project = _make_label("CrumbProject");
	add_child(project);

	scene = _make_label("CrumbScene");
	scene->hide();
	add_child(scene);

	unsaved = _make_label("CrumbUnsaved");
	unsaved->set_text(U"•");
	unsaved->hide();
	add_child(unsaved);
}
