/**************************************************************************/
/*  test_editor_code_file_dialog.cpp                                      */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_editor_code_file_dialog)

#ifdef TOOLS_ENABLED

#include "editor/script/code_file_dialog.h"

namespace TestEditorCodeFileDialog {

TEST_CASE("[Stage][Editor] A header starts with a guard and a source includes its header") {
	CHECK(CodeFileDialog::get_header_path("res://src/player.cpp") == "res://src/player.h");
	CHECK(CodeFileDialog::get_header_path("res://player.c") == "res://player.h");

	CHECK(CodeFileDialog::get_starter_text("res://player.h", true) == "#pragma once\n\n");
	CHECK(CodeFileDialog::get_starter_text("res://player.hpp", false) == "#pragma once\n\n");
	CHECK(CodeFileDialog::get_starter_text("res://src/player.cpp", true) == "#include \"player.h\"\n\n");
	CHECK(CodeFileDialog::get_starter_text("res://player.cpp", false).is_empty());
}

TEST_CASE("[Stage][Editor] The code file dialog names why a path cannot be created") {
	CHECK_FALSE(CodeFileDialog::check_path("", false).is_empty());
	CHECK_FALSE(CodeFileDialog::check_path("res://.cpp", false).is_empty());
	CHECK_FALSE(CodeFileDialog::check_path("res://bad:name.cpp", false).is_empty());
	CHECK_FALSE(CodeFileDialog::check_path("res://notes.txt", false).is_empty());
	CHECK_FALSE(CodeFileDialog::check_path("/outside/player.cpp", false).is_empty());

	CHECK(CodeFileDialog::check_path("res://code_file_dialog_test_missing.cpp", true).is_empty());
	CHECK(CodeFileDialog::check_path("res://code_file_dialog_test_missing.h", false).is_empty());
}

TEST_CASE("[Stage][Editor] The code file dialog opens on a folder") {
	CodeFileDialog *dialog = heap_new(CodeFileDialog);
	dialog->config("res://src");
	CHECK(dialog->get_ok_button() != nullptr);
	heap_delete(dialog);
}

} // namespace TestEditorCodeFileDialog

#endif // TOOLS_ENABLED
