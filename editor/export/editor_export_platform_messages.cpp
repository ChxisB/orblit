/**************************************************************************/
/*  editor_export_platform_messages.cpp                                   */

#include "core/string/translation.h"
#include "editor/editor_string_names.h"
#include "editor/export/editor_export.h"
#include "editor/export/editor_export_platform.h"
#include "editor/themes/editor_scale.h"
#include "scene/resources/texture.h"
#include "scene/ui/rich_text_label.h"

namespace {

struct ExportLogRow {
	Ref<Texture2D> icon;
	Color color;
	String line;
};

void append_log_icon(RichTextLabel *in_log, const Ref<Texture2D> &in_icon) {
	const real_t side = 16 * EDSCALE;
	in_log->add_image(in_icon, side, side, Color(1.0, 1.0, 1.0), INLINE_ALIGNMENT_CENTER);
}

// The heading ends with how the export went, as an icon and a word.
void append_export_verdict(RichTextLabel *in_log, Error in_err, EditorExportPlatform::ExportMessageType in_worst) {
	StringName icon = CACHED_NAME("StatusSuccess");
	String verdict = TTR("Completed successfully.");
	if (in_err != OK || in_worst >= EditorExportPlatform::EXPORT_MESSAGE_ERROR) {
		icon = CACHED_NAME("StatusError");
		verdict = TTR("Failed.");
	} else if (in_worst >= EditorExportPlatform::EXPORT_MESSAGE_WARNING) {
		icon = CACHED_NAME("StatusWarning");
		verdict = TTR("Completed with warnings.");
	}
	append_log_icon(in_log, in_log->get_editor_theme_icon(icon));
	in_log->add_text(" ");
	in_log->add_text(verdict);
}

// Plain information is dimmed. Warnings and errors get their theme color and an icon.
ExportLogRow export_log_row(const RichTextLabel *in_log, const EditorExportPlatform::ExportMessage &in_message) {
	ExportLogRow row;
	row.line = vformat("[%s]: %s", in_message.category, in_message.text);
	row.color = in_log->get_theme_color(SCENE_NAME(font_color), CACHED_NAME("Label"));
	switch (in_message.msg_type) {
		case EditorExportPlatform::EXPORT_MESSAGE_INFO: {
			row.color = in_log->get_theme_color(SCENE_NAME(font_color), EditorStringName(Editor)) * Color(1, 1, 1, 0.6);
		} break;
		case EditorExportPlatform::EXPORT_MESSAGE_WARNING: {
			row.icon = in_log->get_editor_theme_icon(CACHED_NAME("Warning"));
			row.color = in_log->get_theme_color(CACHED_NAME("warning_color"), EditorStringName(Editor));
		} break;
		case EditorExportPlatform::EXPORT_MESSAGE_ERROR: {
			row.icon = in_log->get_editor_theme_icon(CACHED_NAME("Error"));
			row.color = in_log->get_theme_color(CACHED_NAME("error_color"), EditorStringName(Editor));
		} break;
		default:
			break;
	}
	return row;
}

void append_message_table(RichTextLabel *in_log, const Vector<EditorExportPlatform::ExportMessage> &in_messages) {
	in_log->push_table(2);
	// Only the text column stretches. The first one is as wide as an icon.
	in_log->set_table_column_expand(0, false);
	in_log->set_table_column_expand(1, true);
	for (const EditorExportPlatform::ExportMessage &message : in_messages) {
		const ExportLogRow row = export_log_row(in_log, message);

		in_log->push_cell();
		in_log->add_text("\t");
		if (row.icon.is_valid()) {
			in_log->add_image(row.icon);
		}
		in_log->pop();

		in_log->push_cell();
		in_log->push_color(row.color);
		in_log->add_text(row.line);
		in_log->pop();
		in_log->pop();
	}
	in_log->pop();
	in_log->add_newline();
}

} // namespace

void EditorExportPlatform::clear_messages() {
	messages.clear();
}

void EditorExportPlatform::add_message(ExportMessageType in_type_arg, const String &in_category, const String &in_message) {
	ExportMessage msg;
	msg.msg_type = in_type_arg;
	msg.category = in_category;
	msg.text = in_message;
	messages.push_back(msg);

	// The command line has no message window, so everything is printed too.
	const String line = vformat("%s: %s", in_category, in_message);
	switch (in_type_arg) {
		case EXPORT_MESSAGE_INFO: {
			print_line(line);
		} break;
		case EXPORT_MESSAGE_WARNING: {
			PRINT_WARNING(line);
		} break;
		case EXPORT_MESSAGE_ERROR: {
			PRINT_ERROR(line);
		} break;
		default:
			break;
	}
}

int EditorExportPlatform::get_message_count() const {
	return messages.size();
}

EditorExportPlatform::ExportMessage EditorExportPlatform::get_message(int in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, messages.size(), ExportMessage());
	return messages[in_index];
}

EditorExportPlatform::ExportMessageType EditorExportPlatform::_get_message_type(int in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, messages.size(), EXPORT_MESSAGE_NONE);
	return messages[in_index].msg_type;
}

String EditorExportPlatform::_get_message_category(int in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, messages.size(), String());
	return messages[in_index].category;
}

String EditorExportPlatform::_get_message_text(int in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, messages.size(), String());
	return messages[in_index].text;
}

EditorExportPlatform::ExportMessageType EditorExportPlatform::get_worst_message_type() const {
	ExportMessageType worst_type = EXPORT_MESSAGE_NONE;
	for (const ExportMessage &message : messages) {
		worst_type = MAX(worst_type, message.msg_type);
	}
	return worst_type;
}

bool EditorExportPlatform::fill_log_messages(RichTextLabel *in_log, Error in_err) {
	const int count = get_message_count();

	in_log->add_text(TTR("Project export for platform:") + " ");
	append_log_icon(in_log, get_logo());
	in_log->add_text(" ");
	in_log->add_text(get_name());
	in_log->add_text(" - ");
	append_export_verdict(in_log, in_err, get_worst_message_type());
	in_log->add_newline();

	Vector<ExportMessage> rows;
	for (int i = 0; i < count; i++) {
		rows.push_back(get_message(i));
	}
	// A failure that reported nothing still has to say something.
	if (rows.is_empty() && in_err != OK) {
		rows.push_back({ EXPORT_MESSAGE_ERROR, TTR("Unknown Error"), vformat(TTR("Export failed with error code %d."), in_err) });
	}
	if (!rows.is_empty()) {
		append_message_table(in_log, rows);
	}
	in_log->add_newline();

	return count > 0 || in_err != OK;
}
