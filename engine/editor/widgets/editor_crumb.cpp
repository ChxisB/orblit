/**************************************************************************/
/*  editor_crumb.cpp                                                      */

#include "editor_crumb.h"

#include "editor/themes/editor_scale.h"
#include "scene/ui/label.h"

static Label *_make_label(const char *p_variation) {
	Label *label = memnew(Label);
	label->set_theme_type_variation(p_variation);
	// A trimmed label has no minimum width, so the box would shrink it to nothing.
	label->set_vertical_alignment(VERTICAL_ALIGNMENT_CENTER);
	return label;
}

void EditorCrumb::set_location(const String &p_project, const String &p_scene_file, bool p_unsaved) {
	project->set_text(p_project);
	scene->set_text(vformat("/ %s", p_scene_file));
	scene->set_visible(!p_scene_file.is_empty());
	unsaved->set_visible(p_unsaved);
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
