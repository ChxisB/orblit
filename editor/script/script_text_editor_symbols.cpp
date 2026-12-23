/**************************************************************************/
/*  script_text_editor_symbols.cpp                                        */

#include "core/config/project_settings.h"
#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/io/json.h"
#include "core/io/resource_loader.h"
#include "core/object/class_registry.h"
#include "editor/debugger/editor_debugger_node.h"
#include "editor/doc/editor_help.h"
#include "editor/docks/filesystem_dock.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/script/script_editor_navigation_marker.h"
#include "editor/script/script_text_editor.h"
#include "editor/script/script_text_editor_rules.h"
#include "editor/settings/editor_settings.h"

namespace ScriptSymbolInfo {

using LookupType = EditorLanguage::LookupResult::Type;

// How a kind of class member is named in the help links and in the tooltip text.
struct MemberKind {
	LookupType type;
	const char *help_prefix;
	const char *doc_prefix;
};

static const MemberKind MEMBER_KINDS[] = {
	{ LookupType::CLASS_CONSTANT, "class_constant", "constant" },
	{ LookupType::CLASS_PROPERTY, "class_property", "property" },
	{ LookupType::CLASS_METHOD, "class_method", "method" },
	{ LookupType::CLASS_SIGNAL, "class_signal", "signal" },
	{ LookupType::CLASS_ENUM, "class_enum", "enum" },
	{ LookupType::CLASS_ANNOTATION, "class_annotation", "annotation" },
};

const MemberKind *find_member_kind(LookupType in_type) {
	for (const MemberKind &kind : MEMBER_KINDS) {
		if (kind.type == in_type) {
			return &kind;
		}
	}
	return nullptr;
}

bool class_declares(LookupType in_type, const StringName &in_class, const StringName &in_member) {
	switch (in_type) {
		case LookupType::CLASS_CONSTANT:
			return ClassRegistry::has_integer_constant(in_class, in_member, true);
		case LookupType::CLASS_PROPERTY:
			return ClassRegistry::has_property(in_class, in_member, true);
		case LookupType::CLASS_METHOD:
			return ClassRegistry::has_method(in_class, in_member, true);
		case LookupType::CLASS_SIGNAL:
			return ClassRegistry::has_signal(in_class, in_member, true);
		case LookupType::CLASS_ENUM:
			return ClassRegistry::has_enum(in_class, in_member, true);
		default:
			return false;
	}
}

// The docs list a member under the class that declares it, which may be a parent of the class the
// language reported. Annotations belong to the class as reported.
void settle_declaring_class(EditorLanguage::LookupResult &io_result) {
	if (io_result.type == LookupType::CLASS_ANNOTATION) {
		return;
	}
	StringName candidate = io_result.class_name;
	while (ClassRegistry::class_exists(candidate)) {
		if (class_declares(io_result.type, candidate, io_result.class_member)) {
			io_result.class_name = candidate;
			return;
		}
		candidate = ClassRegistry::get_parent_class(candidate);
	}
}

// The text that asks the help dock to open the page of a symbol. Empty when no page fits.
String help_link(EditorLanguage::LookupResult &io_result) {
	if (io_result.type == LookupType::CLASS) {
		return "class_name:" + io_result.class_name;
	}
	const MemberKind *kind = find_member_kind(io_result.type);
	if (!kind) {
		return String();
	}
	settle_declaring_class(io_result);
	return String(kind->help_prefix) + ":" + io_result.class_name + ":" + io_result.class_member;
}

String local_item_symbol(const EditorLanguage::LookupResult &in_result, const String &in_symbol) {
	Dictionary data;
	data["description"] = in_result.description;
	data["is_experimental"] = in_result.is_experimental;
	data["experimental_message"] = in_result.experimental_message;
	data["doc_type"] = in_result.doc_type;
	data["enumeration"] = in_result.enumeration;
	data["is_bitfield"] = in_result.is_bitfield;
	data["value"] = in_result.value;
	const String kind = in_result.type == LookupType::LOCAL_CONSTANT ? "local_constant" : "local_variable";
	return kind + "||" + in_symbol + "|" + JSON::stringify(data);
}

// The text that tells the tooltip which documentation to show.
String doc_symbol(EditorLanguage::LookupResult &io_result, const String &in_symbol) {
	if (io_result.type == LookupType::CLASS) {
		return "class|" + io_result.class_name + "|";
	}
	if (io_result.type == LookupType::LOCAL_CONSTANT || io_result.type == LookupType::LOCAL_VARIABLE) {
		return local_item_symbol(io_result, in_symbol);
	}
	const MemberKind *kind = find_member_kind(io_result.type);
	if (!kind) {
		return String();
	}
	settle_declaring_class(io_result);
	return String(kind->doc_prefix) + "|" + io_result.class_name + "|" + io_result.class_member;
}

struct TooltipRequest {
	String symbol;
	String prologue;
	String diagnostics;
	bool use_class_prefix = true;
	bool from_shortcut = false;

	bool has_content() const {
		return !symbol.is_empty() || !prologue.is_empty() || !diagnostics.is_empty();
	}
};

bool is_resource_symbol(const String &in_symbol) {
	return in_symbol.begins_with("res://") || in_symbol.begins_with("uid://");
}

void show_tooltip(Control *in_target, const TooltipRequest &in_request) {
	// The tooltip shows itself. The control that comes back only hides the standard tooltip.
	Control *orphan = EditorHelpBitTooltip::make_tooltip(in_target, in_request.symbol, in_request.prologue, in_request.use_class_prefix, in_request.from_shortcut, in_request.diagnostics);
	heap_delete(orphan);
}

template <typename Item>
ScriptTextRules::Span reported_span(const Item &in_item) {
	ScriptTextRules::Span span;
	span.start_line = in_item.start_line;
	span.start_column = in_item.start_column;
	span.end_line = in_item.end_line;
	span.end_column = in_item.end_column;
	return span;
}

// Script classes have no page in the help dock, only the classes of the engine do.
bool is_native_class_doc(const String &in_class_name) {
	DocTools *docs = EditorHelp::get_doc_data();
	return !in_class_name.is_empty() && docs->class_list.has(in_class_name) && !docs->class_list[in_class_name].is_script_doc;
}

String color_block(const Color &in_color, const PackedStringArray &in_lines) {
	return vformat("[color=%s]", in_color.to_html()) + String("\n").join(in_lines).replace("[", "[lb]") + "[/color]";
}

String debug_value_text(const String &in_symbol) {
	String value = EditorDebuggerNode::get_singleton()->get_var_value(in_symbol);
	if (value.is_empty()) {
		return value;
	}
	constexpr int DISPLAY_LIMIT = 1024;
	if (value.size() > DISPLAY_LIMIT) {
		value = value.left(DISPLAY_LIMIT) + "... " + TTR("(truncated)");
	}
	return TTR("Current value: ") + value.replace("[", "[lb]");
}

} // namespace ScriptSymbolInfo

String ScriptTextEditor::_get_absolute_path(const String &rel_path) {
	const String folder = edited_res->get_path().get_base_dir();
	return folder.path_join(rel_path).replace("///", "//").simplify_path();
}

void ScriptTextEditor::_goto_line(int in_line) {
	ScriptEditorNavigationMarker::get_singleton()->locate_begin();
	goto_line(in_line);
	ScriptEditorNavigationMarker::get_singleton()->locate_end();
}

void ScriptTextEditor::_code_complete_script(const String &in_code_arg, List<EditorLanguage::CompletionOption> *out_options, bool &out_force) {
	const Ref<Script> script = edited_res;
	String hint;
	const Error result = script->get_language()->get_editor_language()->complete_code(in_code_arg, script->get_path(), _scene_node_using_script(), out_options, out_force, hint);
	if (result == OK) {
		_edit()->set_code_hint(hint);
	}
}

// A symbol that is a file or a folder opens in the matching place of the editor.
static void open_path_symbol(const String &in_path) {
	if (DirAccess::dir_exists_absolute(in_path)) {
		FileSystemDock::get_singleton()->navigate_to_path(in_path);
	} else {
		EditorNode::get_singleton()->load_scene_or_resource(in_path);
	}
}

void ScriptTextEditor::_open_lookup_target(EditorLanguage::LookupResult &io_result) {
	if (ScriptSymbolInfo::is_native_class_doc(io_result.class_name)) {
		const String link = ScriptSymbolInfo::help_link(io_result);
		if (!link.is_empty()) {
			emit_signal(CACHED_NAME("go_to_help"), link);
		}
		return;
	}
	if (io_result.location < 0) {
		return;
	}
	if (io_result.script_path.is_empty()) {
		goto_line_centered(io_result.location - 1);
		return;
	}
	const Ref<Script> target = ResourceLoader::load(io_result.script_path);
	emit_signal(CACHED_NAME("request_open_script_at_line"), target, io_result.location - 1);
}

void ScriptTextEditor::_follow_symbol(const String &in_symbol, int in_row_arg, int in_column) {
	const Ref<Script> script = edited_res;
	EditorLanguage::LookupResult result;
	const String code = _edit()->get_text_with_cursor_char(in_row_arg, in_column);
	const Error lookup = script->get_language()->get_editor_language()->lookup_code(code, in_symbol, script->get_path(), _scene_node_using_script(), result);

	if (ScriptSystem::is_global_class(in_symbol)) {
		EditorNode::get_singleton()->load_resource(ScriptSystem::get_global_class_path(in_symbol));
		return;
	}
	if (in_symbol.is_resource_file() || in_symbol.begins_with("uid://")) {
		open_path_symbol(in_symbol);
		return;
	}
	if (lookup == OK) {
		goto_line_without_history(in_row_arg, in_column);
		_open_lookup_target(result);
		return;
	}
	ProjectSettings *settings = ProjectSettings::get_singleton();
	if (settings->has_autoload(in_symbol)) {
		const ProjectSettings::AutoloadInfo &autoload = settings->get_autoload(in_symbol);
		if (autoload.is_singleton) {
			EditorNode::get_singleton()->open_scene(autoload.path);
		}
		return;
	}
	// A relative path is what any other symbol would look like, so this check goes last.
	if (in_symbol.is_relative_path()) {
		const String path = _get_absolute_path(in_symbol);
		if (FileAccess::exists(path)) {
			EditorNode::get_singleton()->load_scene_or_resource(path);
		}
	}
}

void ScriptTextEditor::_lookup_symbol(const String &in_symbol, int in_row_arg, int in_column) {
	ScriptEditorNavigationMarker::get_singleton()->locate_begin();
	_follow_symbol(in_symbol, in_row_arg, in_column);
	ScriptEditorNavigationMarker::get_singleton()->locate_end();
}

void ScriptTextEditor::_validate_symbol(const String &in_symbol) {
	const Ref<Script> script = edited_res;
	EditorLanguage::LookupResult result;
	const Error lookup = script->get_language()->get_editor_language()->lookup_code(_edit()->get_text_for_symbol_lookup(), in_symbol, script->get_path(), _scene_node_using_script(), result);

	ProjectSettings *settings = ProjectSettings::get_singleton();
	const bool is_singleton = settings->has_autoload(in_symbol) && settings->get_autoload(in_symbol).is_singleton;
	bool valid = lookup == OK || is_singleton || ScriptSystem::is_global_class(in_symbol) || in_symbol.is_resource_file() || in_symbol.begins_with("uid://");
	if (!valid && in_symbol.is_relative_path()) {
		valid = FileAccess::exists(_get_absolute_path(in_symbol));
	}
	_edit()->set_symbol_lookup_word_as_valid(valid);
}

String ScriptTextEditor::_diagnostics_text_at(int in_row_arg, int in_column) {
	PackedStringArray error_lines;
	for (const EditorLanguage::ScriptError &error : findings.errors) {
		if (ScriptTextRules::span_contains(in_row_arg + 1, in_column + 1, ScriptSymbolInfo::reported_span(error))) {
			error_lines.append(error.message);
		}
	}
	PackedStringArray warning_lines;
	for (const EditorLanguage::Warning &warning : findings.warnings) {
		if (ScriptTextRules::span_contains(in_row_arg + 1, in_column + 1, ScriptSymbolInfo::reported_span(warning))) {
			warning_lines.append(vformat("%s: %s", warning.string_code, warning.message));
		}
	}

	String text;
	if (!error_lines.is_empty()) {
		text += ScriptSymbolInfo::color_block(get_theme_color(CACHED_NAME("error_color"), EditorStringName(Editor)), error_lines);
	}
	if (!error_lines.is_empty() && !warning_lines.is_empty()) {
		text += "\n";
	}
	if (!warning_lines.is_empty()) {
		text += ScriptSymbolInfo::color_block(get_theme_color(CACHED_NAME("warning_color"), EditorStringName(Editor)), warning_lines);
	}
	return text;
}

String ScriptTextEditor::_doc_symbol_at(const String &in_symbol, int in_row_arg, int in_column) {
	const Ref<Script> script = edited_res;
	EditorLanguage::LookupResult result;
	const String code = _edit()->get_text_with_cursor_char(in_row_arg, in_column);
	const Error lookup = script->get_language()->get_editor_language()->lookup_code(code, in_symbol, script->get_path(), _scene_node_using_script(), result);
	if (lookup != OK) {
		return String();
	}
	return ScriptSymbolInfo::doc_symbol(result, in_symbol);
}

void ScriptTextEditor::_show_symbol_tooltip(const String &in_symbol, int in_row_arg, int in_column, bool in_shortcut) {
	const bool docs_enabled = GET_EDITOR_SETTING("text_editor/behavior/documentation/enable_tooltips").booleanize();
	const bool diagnostics_enabled = GET_EDITOR_SETTING("text_editor/behavior/diagnostics/enable_tooltips").booleanize();

	ScriptSymbolInfo::TooltipRequest request;
	request.from_shortcut = in_shortcut;
	if (diagnostics_enabled) {
		request.diagnostics = _diagnostics_text_at(in_row_arg, in_column);
	}

	if (docs_enabled && ScriptSymbolInfo::is_resource_symbol(in_symbol)) {
		request.symbol = "resource||" + in_symbol;
		request.use_class_prefix = false;
		request.from_shortcut = false;
	} else if (docs_enabled) {
		request.symbol = _doc_symbol_at(in_symbol, in_row_arg, in_column);
		// The debugger tab has a tooltip of its own for the case where documentation tooltips are off.
		request.prologue = ScriptSymbolInfo::debug_value_text(in_symbol);
	}

	// Without documentation tooltips only a diagnostic is worth showing.
	if (request.has_content()) {
		ScriptSymbolInfo::show_tooltip(_edit(), request);
	}
}
