/**************************************************************************/
/*  shader_text_editor.cpp                                                */

#include "shader_text_editor.h"

#include "core/config/project_settings.h"
#include "core/object/callable_mp.h"
#include "editor/docks/inspector_dock.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/file_system/editor_file_system.h"
#include "editor/script/script_editor_plugin.h"
#include "editor/script/syntax_highlighters.h"
#include "editor/settings/editor_settings.h"
#include "editor/shader/shader_text_preview.h"
#include "editor/themes/editor_scale.h"
#include "editor/widgets/code_snippet_tool.h"
#include "scene/resources/shader.h"
#include "scene/resources/style_box_flat.h"
#include "scene/ui/panel_container.h"
#include "scene/ui/popup_menu.h"
#include "scene/ui/rich_text_label.h"
#include "scene/ui/scroll_container.h"
#include "scene/ui/split_container.h"
#include "systems/rendering/rendering_system.h"
#include "systems/rendering/shader_preprocessor.h"
#include "systems/rendering/shader_types.h"

// Where a failed build points.
struct ShaderBuildError {
	String message;
	int line = 0; // In the edited file.
	int include_count = 0; // Nonzero when the fault is inside an include.
	String include_file;
	int include_line = 0;
};

namespace {

// The project warning settings last read. Every open editor shares them.
bool saved_warnings_enabled = false;
bool saved_treat_warning_as_errors = false;
HashMap<ShaderWarning::Code, bool> saved_warnings;
uint32_t saved_warning_flags = 0U;

// An include declares things for other shaders to use, so it cannot call them unused.
constexpr uint32_t UNUSED_IN_AN_INCLUDE = ShaderWarning::UNUSED_CONSTANT | ShaderWarning::UNUSED_FUNCTION |
		ShaderWarning::UNUSED_STRUCT | ShaderWarning::UNUSED_UNIFORM | ShaderWarning::UNUSED_VARYING;

// The preprocessor takes a plain function pointer, so the folder of the edited file waits here.
String complete_from_path;

struct ByLine {
	bool operator()(const ShaderWarning &a, const ShaderWarning &b) const { return a.get_line() < b.get_line(); }
};

// The text of a shader or a shader include.
String code_of(const Ref<Resource> &resource) {
	const Ref<Shader> shader = resource;
	if (shader.is_valid()) {
		return shader->get_code();
	}
	const Ref<ShaderInclude> include = resource;
	return include.is_valid() ? include->get_code() : String();
}

Shader::Mode mode_of(const String &shader_type) {
	const struct {
		const char *name;
		Shader::Mode mode;
	} modes[] = {
		{ "canvas_item", Shader::MODE_CANVAS_ITEM },
		{ "particles", Shader::MODE_PARTICLES },
		{ "sky", Shader::MODE_SKY },
		{ "fog", Shader::MODE_FOG },
		{ "texture_blit", Shader::MODE_TEXTURE_BLIT },
	};
	for (const auto &entry : modes) {
		if (shader_type == entry.name) {
			return entry.mode;
		}
	}
	return Shader::MODE_SPATIAL;
}

ShaderLanguage::DataType global_uniform_type(const StringName &name) {
	const RenderingSystemEnums::GlobalShaderParameterType type = RS::get_singleton()->global_shader_parameter_get_type(name);
	return (ShaderLanguage::DataType)RS::global_shader_uniform_type_get_shader_datatype(type);
}

// What the compiler needs to know about the file. A null shader means an include.
ShaderLanguage::ShaderCompileInfo compile_info(const Ref<Shader> &shader) {
	ShaderLanguage::ShaderCompileInfo info;
	info.global_shader_uniform_type_func = global_uniform_type;
	if (shader.is_null()) {
		info.is_include = true;
		return info;
	}
	const RenderingSystemEnums::ShaderMode mode = RenderingSystemEnums::ShaderMode(shader->get_mode());
	info.functions = ShaderTypes::get_singleton()->get_functions(mode);
	info.render_modes = ShaderTypes::get_singleton()->get_modes(mode);
	info.stencil_modes = ShaderTypes::get_singleton()->get_stencil_modes(mode);
	info.shader_types = ShaderTypes::get_singleton()->get_types();
	return info;
}

void add_include_paths(EditorFileSystemDirectory *directory, List<EditorLanguage::CompletionOption> *options) {
	if (!directory) {
		return;
	}
	for (int i = 0; i < directory->get_file_count(); i++) {
		if (directory->get_file_type(i) == CACHED_NAME("ShaderInclude")) {
			// Includes beside the edited file, or below it, are written as relative paths.
			const String path = directory->get_file_path(i).trim_prefix(complete_from_path);
			options->push_back(EditorLanguage::CompletionOption(path, EditorLanguage::CompletionKind::FILE_PATH));
		}
	}
	for (int i = 0; i < directory->get_subdir_count(); i++) {
		add_include_paths(directory->get_subdir(i), options);
	}
}

void complete_include_paths(List<EditorLanguage::CompletionOption> *options) {
	add_include_paths(EditorFileSystem::get_singleton()->get_filesystem(), options);
}

void clear_line_marks(CodeEdit *text_editor) {
	for (int i = 0; i < text_editor->get_line_count(); i++) {
		text_editor->set_line_background_color(i, Color(0, 0, 0, 0));
	}
}

// Grays out the lines of this file that the preprocessor left out.
void dim_disabled_branches(CodeEdit *text_editor, const List<ShaderPreprocessor::Region> &regions, const String &file) {
	const Ref<GDShaderSyntaxHighlighter> highlighter = text_editor->get_syntax_highlighter();
	if (highlighter.is_null()) {
		return;
	}
	highlighter->clear_disabled_branch_regions();
	for (const ShaderPreprocessor::Region &region : regions) {
		if (!region.enabled && file == region.file) {
			highlighter->add_disabled_branch_region(Point2i(region.from_line, region.to_line));
		}
	}
	highlighter->emit_changed();
}

// The first position is in the edited file, and the last is where the fault is.
ShaderBuildError preprocessor_error(const List<ShaderPreprocessor::FilePosition> &positions, const String &message) {
	ShaderBuildError error;
	error.message = message;
	error.line = positions.front()->get().line;
	if (positions.size() > 1) {
		error.include_count = positions.size() - 1;
		error.include_file = positions.back()->get().file.get_file();
		error.include_line = positions.back()->get().line;
	}
	return error;
}

ShaderBuildError compiler_error(ShaderLanguage &language) {
	ShaderBuildError error;
	error.message = language.get_error_text();
	const Vector<ShaderLanguage::FilePosition> positions = language.get_include_positions();
	if (positions.size() > 1) {
		error.line = positions[0].line;
		error.include_count = positions.size() - 1;
		error.include_file = positions[error.include_count].file;
		error.include_line = positions[error.include_count].line;
	} else {
		error.line = language.get_error_line();
	}
	return error;
}

} // namespace

void ShaderTextEditor::EditMenusShTE::_update_breakpoint_list() {
	EditMenusCEB::_update_breakpoint_list();
	const struct {
		const char *shortcut;
		int option;
	} entries[] = {
		{ "shader_text_editor/goto_previous_shader_preview", DEBUG_GOTO_PREV_BREAKPOINT },
		{ "shader_text_editor/goto_next_shader_preview", DEBUG_GOTO_NEXT_BREAKPOINT },
		{ "shader_text_editor/remove_all_shader_previews", DEBUG_REMOVE_ALL_BREAKPOINTS },
		{ "shader_text_editor/toggle_shader_preview", DEBUG_TOGGLE_BREAKPOINT },
	};
	// Each one moves to the top, so the menu lists them in reverse.
	for (const auto &entry : entries) {
		breakpoints_menu->add_shortcut(ED_GET_SHORTCUT(entry.shortcut), entry.option);
		breakpoints_menu->set_item_index(-1, 0);
	}
}

void ShaderTextEditor::_notification(int what) {
	switch (what) {
		case NOTIFICATION_THEME_CHANGED: {
			_update_theme();
		} break;
		case NOTIFICATION_VISIBILITY_CHANGED: {
			if (is_visible_in_stage() && preview_timer->is_inside_stage()) {
				preview_timer->start();
			}
		} break;
		case NOTIFICATION_RESIZED: {
			preview_timer->start();
		} break;
	}
}

void ShaderTextEditor::_update_theme() {
	// Breakpoints stand for previews here, so they get their own color and icon.
	CodeEdit *text_editor = code_editor->get_text_editor();
	text_editor->add_theme_color_override("breakpoint_color", EditorNode::get_singleton()->get_editor_theme()->get_color(SCENE_NAME(font_color), EditorStringName(Editor)));
	text_editor->add_theme_icon_override("breakpoint", get_editor_theme_icon(CACHED_NAME("GuiVisibilityVisible")));

	if (is_visible_in_stage()) {
		_load_theme_settings();
		if (warnings.size() > 0 && last_compile_result == OK) {
			warnings_panel->clear();
			_update_warning_panel();
		}
	}

	// The preview is as round as the code beside it.
	const Ref<StyleBoxFlat> text_style = get_theme_stylebox(CoreStringName(normal), "TextEdit");
	Ref<StyleBoxFlat> preview_style = heap_new(StyleBoxFlat);
	preview_style->set_bg_color(get_theme_color(CACHED_NAME("dark_color_1"), EditorStringName(Editor)));
	if (text_style.is_valid()) {
		preview_style->set_corner_radius_all(text_style->get_corner_radius(CORNER_TOP_LEFT));
	}
	preview_panel->add_theme_style_override(SCENE_NAME(panel), preview_style);

	update_params_btn->set_button_icon(get_editor_theme_icon(CACHED_NAME("Reload")));
	remove_all_btn->set_button_icon(get_editor_theme_icon(CACHED_NAME("Remove")));
}

// Also runs when an include changes, which can break or fix this shader.
void ShaderTextEditor::_shader_changed() {
	if (block_shader_changed) {
		return;
	}
	dependencies_changed = true;
	_validate_script();
	if (edited_res->is_built_in() && previous_name != get_document_name()) {
		previous_name = get_document_name();
		emit_signal(CACHED_NAME("name_changed"));
	}
}

void ShaderTextEditor::_redraw_preview_lines() {
	preview_line_layer->queue_redraw();
}

void ShaderTextEditor::_recompile_previews() {
	for (const KeyValue<int, TextShaderPreview *> &entry : previews) {
		entry.value->recompile(code_editor->get_text_editor()->get_text());
	}
}

void ShaderTextEditor::_update_parameters() {
	for (const KeyValue<int, TextShaderPreview *> &entry : previews) {
		entry.value->sync_shader_parameters();
	}
}

void ShaderTextEditor::_add_shader_preview(int line) {
	CodeEdit *text_editor = code_editor->get_text_editor();

	TextShaderPreview *preview = heap_new(TextShaderPreview);
	previews.insert(line, preview);
	if (last_compile_result != OK) {
		preview->show_shader_compile_error();
	} else {
		preview->set_shader_code(text_editor->get_text(), line, text_editor->is_in_comment(line) != -1);
	}

	preview->connect("goto_btn_pressed", member_callable(this, &ShaderTextEditor::goto_line_centered).bind(line, 0));
	preview->connect("remove_btn_pressed", member_callable(this, &ShaderTextEditor::_remove_shader_preview).bind(line));
	// Hovering brightens the band, which the line layer draws.
	const Callable redraw_callback = member_callable((CanvasItem *)preview_line_layer, &CanvasItem::queue_redraw);
	for (Control *control : { (Control *)preview->get_panel_container(), preview->get_hover_control() }) {
		control->connect(SCENE_NAME(mouse_entered), redraw_callback);
		control->connect(SCENE_NAME(mouse_exited), redraw_callback);
	}
	preview_vbox->add_child(preview);
}

void ShaderTextEditor::_remove_shader_preview(int line) {
	set_breakpoint(line, false);
}

void ShaderTextEditor::_load_theme_settings() {
	CodeEdit *text_editor = code_editor->get_text_editor();
	const Color mark_color = GET_EDITOR_SETTING("text_editor/theme/highlighting/mark_color");
	if (mark_color != marked_line_color) {
		for (int i = 0; i < text_editor->get_line_count(); i++) {
			if (text_editor->get_line_background_color(i) == marked_line_color) {
				text_editor->set_line_background_color(i, mark_color);
			}
		}
		marked_line_color = mark_color;
	}

	text_editor->clear_comment_delimiters();
	text_editor->add_comment_delimiter("/*", "*/", false);
	text_editor->add_comment_delimiter("//", "", true);
	if (!text_editor->has_auto_brace_completion_open_key("/*")) {
		text_editor->add_auto_brace_completion_pair("/*", "*/");
	}
	text_editor->get_syntax_highlighter()->update_cache();
}

// A shader changes mode as soon as its shader_type line does, so completion matches it.
void ShaderTextEditor::_check_shader_mode() {
	const String text = code_editor->get_text_editor()->get_text();
	const Ref<Shader> shader = edited_res;
	if (shader.is_valid() && shader->get_mode() != mode_of(ShaderLanguage::get_shader_type(text))) {
		set_code_block_changed(text);
		_load_theme_settings();
	}
}

void ShaderTextEditor::_code_complete_script(const String &code, List<EditorLanguage::CompletionOption> *out_options, bool &out_force) {
	CodeEdit *text_editor = code_editor->get_text_editor();
	if (text_editor->is_in_comment(text_editor->get_caret_line(), text_editor->get_caret_column()) != -1) {
		return;
	}

	const String path = edited_res->get_path();
	complete_from_path = path.get_base_dir().trim_suffix("/") + "/";
	ShaderPreprocessor preprocessor;
	String preprocessed;
	List<EditorLanguage::CompletionOption> directive_options;
	List<EditorLanguage::CompletionOption> defines;
	preprocessor.preprocess_for_editor(code, path, preprocessed, nullptr, nullptr, nullptr, &directive_options, &defines, complete_include_paths);
	complete_from_path = String();

	// Inside a preprocessor line only its own options make sense.
	if (!directive_options.is_empty()) {
		for (const EditorLanguage::CompletionOption &option : directive_options) {
			out_options->push_back(option);
		}
		return;
	}

	const Ref<Shader> shader = edited_res;
	if (shader.is_valid()) {
		_check_shader_mode();
	}
	ShaderLanguage language;
	String call_hint;
	language.complete(preprocessed, compile_info(shader), out_options, call_hint);
	if (language.get_completion_type() == ShaderLanguage::COMPLETION_IDENTIFIER) {
		for (const EditorLanguage::CompletionOption &define : defines) {
			out_options->push_back(define);
		}
	}
	text_editor->set_code_hint(call_hint);
}

void ShaderTextEditor::_update_warning_panel() {
	if (saved_treat_warning_as_errors && !warnings.is_empty()) {
		const ShaderWarning &first = warnings.front()->get();
		const String message = (first.get_message() + " " + TTR("Warnings should be fixed to prevent errors.")).replace("[", "[lb]");
		code_editor->set_error(vformat(TTR("Error at line %d:"), first.get_line()) + " " + message);
		code_editor->set_error_pos(first.get_line() - 1, 0);
		code_editor->get_text_editor()->set_line_background_color(first.get_line() - 1, marked_line_color);
	}

	warnings_panel->push_table(2);
	for (const ShaderWarning &warning : warnings) {
		_add_warning_row(warning);
	}
	warnings_panel->pop(); // Table.
	code_editor->set_warning_count(warnings.size());
}

void ShaderTextEditor::_add_warning_row(const ShaderWarning &warning) {
	const int line = warning.get_line();

	warnings_panel->push_cell();
	warnings_panel->push_color(warnings_panel->get_theme_color(CACHED_NAME("warning_color"), EditorStringName(Editor)));
	if (line != -1) {
		warnings_panel->push_meta(line - 1); // Clicking the cell jumps to the line.
		warnings_panel->add_text(vformat(TTR("Line %d (%s):"), line, warning.get_name()));
		warnings_panel->pop(); // Meta.
	} else {
		warnings_panel->add_text(warning.get_name() + ":");
	}
	warnings_panel->pop(); // Color.
	warnings_panel->pop(); // Cell.

	warnings_panel->push_cell();
	warnings_panel->add_text(warning.get_message());
	warnings_panel->pop(); // Cell.
}

bool ShaderTextEditor::_edit_option(int option) {
	CodeEdit *text_editor = code_editor->get_text_editor();
	text_editor->apply_ime();

	if (option == EDIT_COMPLETE || option == EDIT_TOGGLE_COMMENT) {
		member_callable((Control *)text_editor, &Control::grab_focus).call_deferred(false);
	}
	switch (option) {
		case EDIT_TOGGLE_COMMENT: {
			if (edited_res.is_valid()) {
				code_editor->toggle_inline_comment("//");
			}
		} break;
		case EDIT_COMPLETE: {
			text_editor->request_code_completion();
		} break;
		default:
			CodeEditorBase::_edit_option(option);
	}
	return true;
}

void ShaderTextEditor::_validate_script() {
	apply_code();

	CodeEdit *text_editor = code_editor->get_text_editor();
	const Ref<Shader> shader = edited_res;
	const Ref<ShaderInclude> include = edited_res;
	if (shader.is_valid() || include.is_valid()) {
		text_editor->set_draw_breakpoints_gutter(shader.is_valid());
	}

	const String file = edited_res->get_path();
	ShaderPreprocessor preprocessor;
	String preprocessed;
	String error_text;
	List<ShaderPreprocessor::FilePosition> err_positions;
	List<ShaderPreprocessor::Region> regions;
	last_compile_result = preprocessor.preprocess_for_editor(text_editor->get_text(), file, preprocessed, &error_text, &err_positions, &regions);

	clear_line_marks(text_editor);
	dim_disabled_branches(text_editor, regions, file);
	code_editor->set_error("");
	code_editor->set_error_count(0);

	if (last_compile_result != OK) {
		RETURN_IF(err_positions.is_empty());
		_show_build_error(preprocessor_error(err_positions, error_text));
		code_editor->set_warning_count(0);
	} else {
		_compile(preprocessed);
	}

	validation_success = last_compile_result == OK;
	TextEditorBase::_validate_script();
}

void ShaderTextEditor::_compile(const String &code) {
	const Ref<Shader> shader = edited_res;
	ShaderLanguage language;
	language.enable_warning_checking(saved_warnings_enabled);
	language.set_warning_flags(shader.is_valid() ? saved_warning_flags : saved_warning_flags & ~UNUSED_IN_AN_INCLUDE);
	last_compile_result = language.compile(code, compile_info(shader));

	if (last_compile_result != OK) {
		_show_build_error(compiler_error(language));
	} else {
		for (const KeyValue<int, TextShaderPreview *> &entry : previews) {
			entry.value->set_shader_code(code, entry.key, code_editor->get_text_editor()->is_in_comment(entry.key) != -1);
		}
	}
	_report_warnings(language);
}

void ShaderTextEditor::_show_build_error(const ShaderBuildError &error) {
	const String heading = error.include_count > 0
			? vformat(TTR("Error at line %d in include %s:%d:"), error.line, error.include_file, error.include_line)
			: vformat(TTR("Error at line %d:"), error.line);
	code_editor->set_error_count(error.include_count);
	code_editor->set_error(heading + " " + error.message.replace("[", "[lb]"));
	code_editor->set_error_pos(error.line - 1, 0);
	code_editor->get_text_editor()->set_line_background_color(error.line - 1, marked_line_color);

	for (const KeyValue<int, TextShaderPreview *> &entry : previews) {
		entry.value->show_shader_compile_error();
	}
}

void ShaderTextEditor::_report_warnings(ShaderLanguage &language) {
	// The panel also holds text from a failed build, which has to go.
	if (warnings.size() > 0 || last_compile_result != OK) {
		warnings_panel->clear();
	}
	warnings.clear();
	for (List<ShaderWarning>::Element *E = language.get_warnings_ptr(); E; E = E->next()) {
		warnings.push_back(E->get());
	}
	if (warnings.size() > 0 && last_compile_result == OK) {
		warnings.sort_custom<ByLine>();
		_update_warning_panel();
	} else {
		code_editor->set_warning_count(0);
	}
}

void ShaderTextEditor::_update_warnings(bool validate) {
	const bool enabled = GET_PROJECT_SETTING("debug/shader_language/warnings/enable").booleanize();
	const bool as_errors = GET_PROJECT_SETTING("debug/shader_language/warnings/treat_warnings_as_errors").booleanize();
	bool changed = enabled != saved_warnings_enabled || as_errors != saved_treat_warning_as_errors;
	saved_warnings_enabled = enabled;
	saved_treat_warning_as_errors = as_errors;

	bool flags_changed = false;
	for (int i = 0; i < ShaderWarning::WARNING_MAX; i++) {
		const ShaderWarning::Code code = (ShaderWarning::Code)i;
		const bool value = GET_PROJECT_SETTING("debug/shader_language/warnings/" + ShaderWarning::get_name_from_code(code).to_lower());
		flags_changed = flags_changed || saved_warnings[code] != value;
		saved_warnings[code] = value;
	}
	if (flags_changed) {
		saved_warning_flags = (uint32_t)ShaderWarning::get_flags_from_codemap(saved_warnings);
		changed = true;
	}

	const Ref<Shader> shader = edited_res;
	if (validate && changed && code_editor && shader.is_valid()) {
		code_editor->validate_script();
	}
}

void ShaderTextEditor::set_edited_resource(const Ref<Resource> &resource) {
	if (resource.is_null() || edited_res == resource) {
		return;
	}
	const Callable on_changed = member_callable(this, &ShaderTextEditor::_shader_changed);
	if (edited_res.is_valid()) {
		edited_res->disconnect_changed(on_changed);
	}

	const Ref<Shader> shader = resource;
	const Ref<ShaderInclude> include = resource;
	if (shader.is_null() && include.is_null()) {
		return;
	}
	edited_res = resource;
	_load_theme_settings();

	CodeEdit *text_editor = code_editor->get_text_editor();
	text_editor->set_text(code_of(resource));
	text_editor->clear_undo_history();
	member_callable((TextEdit *)text_editor, &TextEdit::set_h_scroll).call_deferred(0);
	member_callable((TextEdit *)text_editor, &TextEdit::set_v_scroll).call_deferred(0);
	text_editor->tag_saved_version();

	_validate_script();
	code_editor->update_line_and_column();
	edited_res->connect_changed(on_changed);
}

void ShaderTextEditor::goto_line_centered(int line, int column) {
	TextEditorBase::goto_line_centered(line, column);
	if (TextShaderPreview *const *preview = previews.getptr(line)) {
		preview_sbox->ensure_control_visible(*preview);
	}
	preview_timer->start();
}

void ShaderTextEditor::set_code_block_changed(const String &code) {
	const Ref<Shader> shader = edited_res;
	const Ref<ShaderInclude> include = edited_res;
	// Setting the code emits "changed", which must not validate again from here.
	block_shader_changed = true;
	if (shader.is_valid()) {
		shader->set_code(code);
	} else if (include.is_valid()) {
		include->set_code(code);
	}
	block_shader_changed = false;
}

void ShaderTextEditor::apply_code() {
	const String text = code_editor->get_text_editor()->get_text();
	if (edited_res.is_valid() && (code_of(edited_res) != text || dependencies_changed)) {
		set_code_block_changed(text);
		edited_res->set_edited(true);
	}
	dependencies_changed = false;
	code_editor->get_text_editor()->get_syntax_highlighter()->update_cache();
}

ScriptEditorBase *ShaderTextEditor::create_editor(const Ref<Resource> &resource) {
	// The class name keeps VisualShader out, even in builds without the visual shader module.
	if (resource->is_class("Shader") || Object::cast_to<ShaderInclude>(*resource)) {
		return heap_new(ShaderTextEditor);
	}
	return nullptr;
}

void ShaderTextEditor::_breakpoint_toggled(int line) {
	// Removing lines can toggle many at once, so the rebuild waits for the end of the frame.
	if (!pending_update_shader_previews) {
		pending_update_shader_previews = true;
		member_callable(this, &ShaderTextEditor::_update_shader_previews).call_deferred();
	}
}

void ShaderTextEditor::_update_shader_previews() {
	pending_update_shader_previews = false;
	for (const KeyValue<int, TextShaderPreview *> &entry : previews) {
		entry.value->queue_destroy();
	}
	previews.clear();

	const CodeEdit *text_editor = code_editor->get_text_editor();
	for (int i = 0; i < text_editor->get_line_count(); i++) {
		if (text_editor->is_line_breakpointed(i)) {
			_add_shader_preview(i);
		}
	}

	preview_box->set_visible(!previews.is_empty());
	if (!previews.is_empty()) {
		preview_timer->start();
	}
}

void ShaderTextEditor::register_editor() {
	ED_SHORTCUT("shader_text_editor/toggle_shader_preview", TTRC("Toggle Shader Preview"), Key::F9);
	ED_SHORTCUT_OVERRIDE("shader_text_editor/toggle_shader_preview", "macos", KeyModifierMask::META | KeyModifierMask::SHIFT | Key::B);

	ED_SHORTCUT("shader_text_editor/remove_all_shader_previews", TTRC("Remove All Shader Previews"), KeyModifierMask::CMD_OR_CTRL | KeyModifierMask::SHIFT | Key::F9);
	// Control on macOS too, because Command+Comma opens Editor Settings.
	ED_SHORTCUT("shader_text_editor/goto_next_shader_preview", TTRC("Go to Next Shader Preview"), KeyModifierMask::CTRL | Key::PERIOD);
	ED_SHORTCUT("shader_text_editor/goto_previous_shader_preview", TTRC("Go to Previous Shader Preview"), KeyModifierMask::CTRL | Key::COMMA);

	ScriptEditor::register_create_script_editor_function(create_editor);
}

void ShaderTextEditor::_build_preview_column() {
	preview_box = heap_new(VBoxContainer);
	preview_box->hide();

	preview_panel = heap_new(PanelContainer);
	preview_panel->set_v_size_flags(SIZE_EXPAND_FILL);
	preview_box->add_child(preview_panel);

	preview_sbox = heap_new(ScrollContainer);
	preview_sbox->set_horizontal_scroll_mode(ScrollContainer::SCROLL_MODE_DISABLED);
	preview_sbox->set_vertical_scroll_mode(ScrollContainer::SCROLL_MODE_AUTO);
	preview_sbox->get_v_scroll_bar()->connect(SCENE_NAME(value_changed), member_callable(this, &ShaderTextEditor::_redraw_preview_lines).unbind(1), CONNECT_DEFERRED);
	preview_panel->add_child(preview_sbox);

	_build_preview_stack();
	_build_preview_toolbar();
}

void ShaderTextEditor::_build_preview_stack() {
	HSplitContainer *split = heap_new(HSplitContainer);
	split->set_v_size_flags(SIZE_EXPAND_FILL);
	split->set_h_size_flags(SIZE_EXPAND_FILL);
	split->set_dragger_visibility(SplitContainer::DRAGGER_HIDDEN_COLLAPSED);
	split->add_theme_constant_override("minimum_grab_thickness", 8 * EDSCALE);
	preview_sbox->add_child(split);

	preview_vbox = heap_new(VBoxContainer);
	preview_vbox->add_theme_constant_override("separation", 0);
	preview_vbox->connect(SCENE_NAME(sort_children), member_callable(this, &ShaderTextEditor::_redraw_preview_lines));
	split->add_child(preview_vbox);

	// Room for the preview buttons, which stick out past the previews.
	Control *extended_gutter = heap_new(Control);
	extended_gutter->set_custom_minimum_size(Size2(TextShaderPreview::BUTTON_SIZE * EDSCALE, 0));
	extended_gutter->set_h_size_flags(SIZE_EXPAND_FILL);
	extended_gutter->set_mouse_filter(Control::MOUSE_FILTER_IGNORE);
	split->add_child(extended_gutter);
}

void ShaderTextEditor::_build_preview_toolbar() {
	HBoxContainer *row = heap_new(HBoxContainer);
	row->set_custom_minimum_size(Size2(0, 24 * EDSCALE)); // As tall as the code editor's toolbar.
	preview_box->add_child(row);

	update_params_btn = heap_new(Button);
	update_params_btn->set_text(TTRC("Update Parameters"));
	update_params_btn->set_text_overrun_behavior(TextSystem::OVERRUN_TRIM_WORD);
	update_params_btn->set_h_size_flags(SIZE_EXPAND_FILL);
	update_params_btn->set_theme_type_variation("FlatMenuButton");
	update_params_btn->connect(SCENE_NAME(pressed), member_callable(this, &ShaderTextEditor::_update_parameters));
	update_params_btn->set_tooltip_text(TTRC("Update shader parameters in previews to match the values in the current ShaderMaterial inspector."));
	row->add_child(update_params_btn);

	remove_all_btn = heap_new(Button);
	remove_all_btn->set_theme_type_variation("FlatMenuButton");
	remove_all_btn->connect(SCENE_NAME(pressed), member_callable(this, &ShaderTextEditor::_edit_option).bind(DEBUG_REMOVE_ALL_BREAKPOINTS));
	remove_all_btn->set_tooltip_text(TTRC("Remove all line shader previews."));
	row->add_child(remove_all_btn);
}

ShaderTextEditor::ShaderTextEditor() {
	code_editor->get_snippet_tool()->set_group("shader");
	_update_warnings(false);
	ProjectSettings::get_singleton()->connect("settings_changed", member_callable(this, &ShaderTextEditor::_update_warnings).bind(true));

	CodeEdit *text_editor = code_editor->get_text_editor();
	const Callable redraw_callback = member_callable(this, &ShaderTextEditor::_redraw_preview_lines);
	text_editor->connect("_fold_line_updated", redraw_callback, CONNECT_DEFERRED);
	text_editor->connect(SCENE_NAME(theme_changed), redraw_callback, CONNECT_DEFERRED);
	text_editor->get_v_scroll_bar()->connect(SCENE_NAME(value_changed), redraw_callback.unbind(1), CONNECT_DEFERRED);
	text_editor->set_draw_executing_lines_gutter(false);

	_build_preview_column();
	preview_line_layer = heap_new(TextShaderPreviewLineLayer(previews, text_editor, preview_sbox));
	add_child(preview_line_layer);

	HSplitContainer *main_box = heap_new(HSplitContainer);
	main_box->set_h_size_flags(SIZE_EXPAND_FILL);
	main_box->set_v_size_flags(SIZE_EXPAND_FILL);
	main_box->add_theme_constant_override("separation", 0);
	main_box->connect("dragged", redraw_callback.unbind(1), CONNECT_DEFERRED);
	main_box->add_child(preview_box);
	main_box->add_child(code_editor);
	editor_box->add_child(main_box);
	editor_box->add_child(warnings_panel);

	// Containers settle a frame late, so the bands are redrawn just after.
	preview_timer = heap_new(Timer);
	preview_timer->set_one_shot(true);
	preview_timer->set_wait_time(0.001);
	preview_timer->connect("timeout", redraw_callback);
	add_child(preview_timer);

	InspectorDock::get_inspector_singleton()->connect(CACHED_NAME("edited_object_changed"), member_callable(this, &ShaderTextEditor::_recompile_previews));
}
