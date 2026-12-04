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
	static OptionButton *languages(ScriptCreateDialog *p_dialog) { return p_dialog->language_menu; }
	static EditorFileDialog *file_browse(ScriptCreateDialog *p_dialog) { return p_dialog->file_browse; }
	static void browse(ScriptCreateDialog *p_dialog) { p_dialog->_browse_path(false, true); }
	static String validate(ScriptCreateDialog *p_dialog, const String &p_path) { return p_dialog->_validate_path(p_path, false); }
};

namespace TestScriptCreateDialog {

// The dialog stays out of the tree here, because entering it needs the editor's theme.
TEST_CASE("[Editor][ScriptCreateDialog] Browse and the path check do nothing when no language is chosen") {
	REQUIRE(ScriptSystem::get_language_count() > 0);

	ScriptCreateDialog *dialog = memnew(ScriptCreateDialog);
	TestScriptCreateDialogAccessor::languages(dialog)->select(-1);

	ERR_PRINT_OFF
	TestScriptCreateDialogAccessor::browse(dialog);
	const String why = TestScriptCreateDialogAccessor::validate(dialog, "res://new_script." + ScriptSystem::get_language(0)->get_extension());
	ERR_PRINT_ON

	CHECK(TestScriptCreateDialogAccessor::file_browse(dialog)->get_filters().is_empty());
	CHECK_FALSE(why.is_empty());

	memdelete(dialog);
}

} // namespace TestScriptCreateDialog

#endif // TOOLS_ENABLED
