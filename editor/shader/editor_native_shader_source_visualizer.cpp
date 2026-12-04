/**************************************************************************/
/*  editor_native_shader_source_visualizer.cpp                            */

#include "editor_native_shader_source_visualizer.h"

#include "core/object/class_registry.h"
#include "editor/editor_string_names.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "scene/resources/syntax_highlighter.h"
#include "scene/ui/code_edit.h"
#include "scene/ui/tab_container.h"
#include "systems/rendering/rendering_system.h"
#include "systems/rendering/shader_language.h"

void EditorNativeShaderSourceVisualizer::_load_theme_settings() {
	syntax_highlighter->set_number_color(GET_EDITOR_SETTING("text_editor/theme/highlighting/number_color"));
	syntax_highlighter->set_symbol_color(GET_EDITOR_SETTING("text_editor/theme/highlighting/symbol_color"));
	syntax_highlighter->set_function_color(GET_EDITOR_SETTING("text_editor/theme/highlighting/function_color"));
	syntax_highlighter->set_member_variable_color(GET_EDITOR_SETTING("text_editor/theme/highlighting/member_variable_color"));

	syntax_highlighter->clear_keyword_colors();

	List<String> keywords;
	ShaderLanguage::get_keyword_list(&keywords);
	const Color keyword_color = GET_EDITOR_SETTING("text_editor/theme/highlighting/keyword_color");
	const Color control_flow_keyword_color = GET_EDITOR_SETTING("text_editor/theme/highlighting/control_flow_keyword_color");

	for (const String &keyword : keywords) {
		if (ShaderLanguage::is_control_flow_keyword(keyword)) {
			syntax_highlighter->add_keyword_color(keyword, control_flow_keyword_color);
		} else {
			syntax_highlighter->add_keyword_color(keyword, keyword_color);
		}
	}

	// Colorize comments.
	const Color comment_color = GET_EDITOR_SETTING("text_editor/theme/highlighting/comment_color");
	syntax_highlighter->clear_color_regions();
	syntax_highlighter->add_color_region("/*", "*/", comment_color, false);
	syntax_highlighter->add_color_region("//", "", comment_color, true);

	// Colorize preprocessor statements.
	const Color user_type_color = GET_EDITOR_SETTING("text_editor/theme/highlighting/user_type_color");
	syntax_highlighter->add_color_region("#", "", user_type_color, true);

	syntax_highlighter->set_uint_suffix_enabled(true);
}

void EditorNativeShaderSourceVisualizer::_inspect_shader(RID in_shader) {
	if (versions) {
		heap_delete(versions);
		versions = nullptr;
	}

	RenderingSystemTypes::ShaderNativeSourceCode nsc = RS::get_singleton()->shader_get_native_source_code(in_shader);

	_load_theme_settings();

	versions = heap_new(TabContainer);
	versions->set_theme_type_variation("TabContainerInner");
	versions->set_tab_alignment(TabBar::ALIGNMENT_CENTER);
	versions->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	versions->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	for (int i = 0; i < nsc.versions.size(); i++) {
		TabContainer *vtab = heap_new(TabContainer);
		vtab->set_theme_type_variation("TabContainerInner");
		vtab->set_name("Version " + itos(i));
		vtab->set_tab_alignment(TabBar::ALIGNMENT_CENTER);
		vtab->set_v_size_flags(Control::SIZE_EXPAND_FILL);
		vtab->set_h_size_flags(Control::SIZE_EXPAND_FILL);
		versions->add_child(vtab);
		for (int j = 0; j < nsc.versions[i].stages.size(); j++) {
			CodeEdit *code_edit = heap_new(CodeEdit);
			code_edit->set_editable(false);
			code_edit->set_syntax_highlighter(syntax_highlighter);
			code_edit->add_theme_font_override(SCENE_NAME(font), get_theme_font("source", EditorStringName(EditorFonts)));
			code_edit->add_theme_font_size_override(SCENE_NAME(font_size), get_theme_font_size("source_size", EditorStringName(EditorFonts)));
			code_edit->add_theme_constant_override("line_spacing", GET_EDITOR_SETTING("text_editor/appearance/whitespace/line_spacing"));

			// Appearance: Caret
			code_edit->set_caret_type((TextEdit::CaretType)GET_EDITOR_SETTING("text_editor/appearance/caret/type").operator int());
			code_edit->set_caret_blink_enabled(GET_EDITOR_SETTING("text_editor/appearance/caret/caret_blink"));
			code_edit->set_caret_blink_interval(GET_EDITOR_SETTING("text_editor/appearance/caret/caret_blink_interval"));
			code_edit->set_highlight_current_line(GET_EDITOR_SETTING("text_editor/appearance/caret/highlight_current_line"));
			code_edit->set_highlight_all_occurrences(GET_EDITOR_SETTING("text_editor/appearance/caret/highlight_all_occurrences"));

			// Appearance: Gutters
			code_edit->set_draw_line_numbers(GET_EDITOR_SETTING("text_editor/appearance/gutters/show_line_numbers"));
			code_edit->set_line_numbers_zero_padded(GET_EDITOR_SETTING("text_editor/appearance/gutters/line_numbers_zero_padded"));

			// Appearance: Minimap
			code_edit->set_draw_minimap(GET_EDITOR_SETTING("text_editor/appearance/minimap/show_minimap"));
			code_edit->set_minimap_width((int)GET_EDITOR_SETTING("text_editor/appearance/minimap/minimap_width") * EDSCALE);

			// Appearance: Lines
			code_edit->set_line_folding_enabled(GET_EDITOR_SETTING("text_editor/appearance/lines/code_folding"));
			code_edit->set_draw_fold_gutter(GET_EDITOR_SETTING("text_editor/appearance/lines/code_folding"));
			code_edit->set_line_wrapping_mode((TextEdit::LineWrappingMode)GET_EDITOR_SETTING("text_editor/appearance/lines/word_wrap").operator int());
			code_edit->set_autowrap_mode((TextSystem::AutowrapMode)GET_EDITOR_SETTING("text_editor/appearance/lines/autowrap_mode").operator int());

			// Appearance: Whitespace
			code_edit->set_draw_tabs(GET_EDITOR_SETTING("text_editor/appearance/whitespace/draw_tabs"));
			code_edit->set_draw_spaces(GET_EDITOR_SETTING("text_editor/appearance/whitespace/draw_spaces"));
			code_edit->add_theme_constant_override("line_spacing", GET_EDITOR_SETTING("text_editor/appearance/whitespace/line_spacing"));

			// Behavior: Navigation
			code_edit->set_scroll_past_end_of_file_enabled(GET_EDITOR_SETTING("text_editor/behavior/navigation/scroll_past_end_of_file"));
			code_edit->set_smooth_scroll_enabled(GET_EDITOR_SETTING("text_editor/behavior/navigation/smooth_scrolling"));
			code_edit->set_v_scroll_speed(GET_EDITOR_SETTING("text_editor/behavior/navigation/v_scroll_speed"));
			code_edit->set_drag_and_drop_selection_enabled(GET_EDITOR_SETTING("text_editor/behavior/navigation/drag_and_drop_selection"));

			// Behavior: Indent
			code_edit->set_indent_size(GET_EDITOR_SETTING("text_editor/behavior/indent/size"));
			code_edit->set_auto_indent_enabled(GET_EDITOR_SETTING("text_editor/behavior/indent/auto_indent"));
			code_edit->set_indent_wrapped_lines(GET_EDITOR_SETTING("text_editor/behavior/indent/indent_wrapped_lines"));

			code_edit->set_name(nsc.versions[i].stages[j].name);
			code_edit->set_text(nsc.versions[i].stages[j].code);
			code_edit->set_v_size_flags(Control::SIZE_EXPAND_FILL);
			code_edit->set_h_size_flags(Control::SIZE_EXPAND_FILL);
			vtab->add_child(code_edit);
		}
	}
	add_child(versions);
	popup_centered_ratio();
}

void EditorNativeShaderSourceVisualizer::register_members() {
	ClassRegistry::bind_method("_inspect_shader", &EditorNativeShaderSourceVisualizer::_inspect_shader);
}

EditorNativeShaderSourceVisualizer::EditorNativeShaderSourceVisualizer() {
	syntax_highlighter.instantiate();

	add_to_group("_native_shader_source_visualizer");
	set_title(TTR("Native Shader Source Inspector"));
}
