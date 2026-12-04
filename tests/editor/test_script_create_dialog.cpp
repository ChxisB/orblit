/**************************************************************************/
/*  test_script_create_dialog.cpp                                         */
/**************************************************************************/

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_script_create_dialog)

#ifdef TOOLS_ENABLED

#include "core/object/script_language.h"
#include "editor/script/script_create_dialog.h"
#include "editor/widgets/editor_file_dialog.h"

class TestScriptCreateDialogAccessor {
public:
	static OptionButton *languages(ScriptCreateDialog *in_dialog) { return in_dialog->language_menu; }
	static EditorFileDialog *file_browse(ScriptCreateDialog *in_dialog) { return in_dialog->file_browse; }
	static void browse(ScriptCreateDialog *in_dialog) { in_dialog->_browse_path(false, true); }
	static String validate(ScriptCreateDialog *in_dialog, const String &in_path) { return in_dialog->_validate_path(in_path, false); }
};

namespace TestScriptCreateDialog {

// The dialog stays out of the tree here, because entering it needs the editor's theme.
TEST_CASE("[Editor][ScriptCreateDialog] Browse and the path check do nothing when no language is chosen") {
	REQUIRE(ScriptSystem::get_language_count() > 0);

	ScriptCreateDialog *dialog = heap_new(ScriptCreateDialog);
	TestScriptCreateDialogAccessor::languages(dialog)->select(-1);

	MUTE_ERROR_PRINTING
	TestScriptCreateDialogAccessor::browse(dialog);
	const String why = TestScriptCreateDialogAccessor::validate(dialog, "res://new_script." + ScriptSystem::get_language(0)->get_extension());
	UNMUTE_ERROR_PRINTING

	CHECK(TestScriptCreateDialogAccessor::file_browse(dialog)->get_filters().is_empty());
	CHECK_FALSE(why.is_empty());

	heap_delete(dialog);
}

} // namespace TestScriptCreateDialog

#endif // TOOLS_ENABLED
