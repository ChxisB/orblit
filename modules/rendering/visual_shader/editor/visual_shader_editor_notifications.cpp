/**************************************************************************/
/*  visual_shader_editor_notifications.cpp                                */

#include "visual_shader_editor_plugin.h"

#include "editor/editor_string_names.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "scene/resources/syntax_highlighter.h"
#include "scene/ui/code_edit.h"
#include "scene/ui/graph_edit.h"
#include "scene/ui/line_edit.h"
#include "scene/ui/menu_button.h"
#include "scene/ui/tree.h"
#include "scene/ui/view_panner.h"
#include "systems/rendering/shader_language.h"

void VisualShaderEditor::_apply_panning_settings() {
	const ViewPanner::ControlScheme scheme = ViewPanner::ControlScheme(int(GET_EDITOR_SETTING("editors/panning/sub_editors_panning_scheme")));
	graph->get_panner()->setup(scheme, ED_GET_SHORTCUT("canvas_item_editor/pan_view"), bool(GET_EDITOR_SETTING("editors/panning/simple_panning")));
	graph->set_warped_panning(GET_EDITOR_SETTING("editors/panning/warped_mouse_panning"));
}

void VisualShaderEditor::_apply_code_preview_theme() {
	const Color error_color = get_theme_color(CACHED_NAME("error_color"), EditorStringName(Editor));
	varying_error_label->add_theme_color_override(SCENE_NAME(font_color), error_color);

	const Color keyword_color = GET_EDITOR_SETTING("text_editor/theme/highlighting/keyword_color");
	const Color flow_color = GET_EDITOR_SETTING("text_editor/theme/highlighting/control_flow_keyword_color");
	for (const String &word : keyword_list) {
		syntax_highlighter->add_keyword_color(word, ShaderLanguage::is_control_flow_keyword(word) ? flow_color : keyword_color);
	}

	preview_text->begin_bulk_theme_override();
	preview_text->add_theme_font_override(SCENE_NAME(font), get_theme_font(CACHED_NAME("expression"), EditorStringName(EditorFonts)));
	preview_text->add_theme_font_size_override(SCENE_NAME(font_size), get_theme_font_size(CACHED_NAME("expression_size"), EditorStringName(EditorFonts)));
	preview_text->add_theme_color_override(SCENE_NAME(font_color), GET_EDITOR_SETTING("text_editor/theme/highlighting/text_color"));
	preview_text->end_bulk_theme_override();

	syntax_highlighter->set_number_color(GET_EDITOR_SETTING("text_editor/theme/highlighting/number_color"));
	syntax_highlighter->set_symbol_color(GET_EDITOR_SETTING("text_editor/theme/highlighting/symbol_color"));
	syntax_highlighter->set_function_color(GET_EDITOR_SETTING("text_editor/theme/highlighting/function_color"));
	syntax_highlighter->set_member_variable_color(GET_EDITOR_SETTING("text_editor/theme/highlighting/member_variable_color"));

	// The highlighter and the code editor know the same two comment styles.
	struct CommentStyle {
		const char *open;
		const char *close;
		bool ends_at_line_break;
	};
	static const CommentStyle comment_styles[] = { { "/*", "*/", false }, { "//", "", true } };
	const Color comment_color = GET_EDITOR_SETTING("text_editor/theme/highlighting/comment_color");
	syntax_highlighter->clear_color_regions();
	preview_text->clear_comment_delimiters();
	for (const CommentStyle &style : comment_styles) {
		syntax_highlighter->add_color_region(style.open, style.close, comment_color, style.ends_at_line_break);
		preview_text->add_comment_delimiter(style.open, style.close, style.ends_at_line_break);
	}

	error_panel->add_theme_style_override(SCENE_NAME(panel), get_theme_stylebox(SCENE_NAME(panel), CACHED_NAME("Panel")));
	error_label->begin_bulk_theme_override();
	error_label->add_theme_font_override(SCENE_NAME(font), get_theme_font(CACHED_NAME("status_source"), EditorStringName(EditorFonts)));
	error_label->add_theme_font_size_override(SCENE_NAME(font_size), get_theme_font_size(CACHED_NAME("status_source_size"), EditorStringName(EditorFonts)));
	error_label->add_theme_color_override(SCENE_NAME(font_color), error_color);
	error_label->end_bulk_theme_override();
}

void VisualShaderEditor::_notification(int in_what) {
	switch (in_what) {
		case EditorSettings::NOTIFICATION_EDITOR_SETTINGS_CHANGED: {
			EditorSettings *settings = EditorSettings::get_singleton();
			if (settings->check_changed_settings_in_group("editors/panning")) {
				_apply_panning_settings();
			}
			if (settings->check_changed_settings_in_group("editors/visual_editors")) {
				graph->set_minimap_opacity(GET_EDITOR_SETTING("editors/visual_editors/minimap_opacity"));
				graph->set_grid_pattern(GraphEdit::GridPattern(int(GET_EDITOR_SETTING("editors/visual_editors/grid_pattern"))));
				graph->set_connection_lines_curvature(GET_EDITOR_SETTING("editors/visual_editors/lines_curvature"));
				_update_graph();
			}
		} break;

		case NOTIFICATION_ENTER_STAGE: {
			_set_member_categories_collapsed(true);
			_apply_panning_settings();
		} break;

		case NOTIFICATION_THEME_CHANGED: {
			highend_label->add_theme_color_override(SCENE_NAME(font_color), get_theme_color(CACHED_NAME("warning_color"), EditorStringName(Editor)));
			param_filter->set_right_icon(Control::get_editor_theme_icon(CACHED_NAME("Search")));
			code_preview_button->set_button_icon(Control::get_editor_theme_icon(CACHED_NAME("Shader")));
			shader_preview_button->set_button_icon(Control::get_editor_theme_icon(CACHED_NAME("SubViewport")));
			exit_group_button->set_button_icon(Control::get_editor_theme_icon(CACHED_NAME("MoveUp")));
			_apply_code_preview_theme();
			tools->set_button_icon(get_editor_theme_icon(CACHED_NAME("Tools")));
			preview_tools->set_button_icon(get_editor_theme_icon(CACHED_NAME("Tools")));

			cached_theme_base_scale = get_theme_default_base_scale();

			if (!is_visible_in_stage()) {
				theme_dirty = true; // The graph is rebuilt when the tab is shown.
			} else {
				_update_graph();
			}
			_update_options_menu();
		} break;

		case NOTIFICATION_VISIBILITY_CHANGED: {
			const bool needs_rebuild = theme_dirty && is_visible_in_stage();
			if (needs_rebuild) {
				theme_dirty = false;
				_update_graph();
			}
		} break;

		case NOTIFICATION_DRAG_BEGIN: {
			// Only a node dragged from the dialog may be dropped on the tree.
			const Dictionary dragged = get_viewport()->gui_get_drag_data();
			const bool accepts_drop = members->is_visible_in_stage() && dragged.has("id");
			if (accepts_drop) {
				members->set_drop_mode_flags(Tree::DROP_MODE_ON_ITEM);
			}
		} break;

		case NOTIFICATION_DRAG_END: {
			// The tree takes no drops once the drag is over.
			members->set_drop_mode_flags(0);
		} break;
	}
}

void VisualShaderEditor::_scroll_offset_changed(const Vector2 &in_scroll) {
	if (shader_fully_loaded) {
		panning_debounce_timer->start();
	}
}

void VisualShaderEditor::_node_changed(int in_id_arg) {
	if (is_visible_in_stage()) {
		_update_graph();
	}
}
