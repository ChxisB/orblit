/**************************************************************************/
/*  text_editor.h                                                         */

#pragma once

#include "editor/script/script_editor_base.h"

class TextEditor : public TextEditorBase {
	ORBLIT_CLASS(TextEditor, TextEditorBase);

	static ScriptEditorBase *create_editor(const Ref<Resource> &in_resource);

	static inline EditMenus *edit_menus = nullptr;

protected:
	class EditMenusTEB : public EditMenus {
		ORBLIT_CLASS(EditMenusTEB, EditMenus);

	public:
		virtual bool handles(ScriptEditorBase *in_seb) override { return Object::cast_to<TextEditor>(in_seb); }

		EditMenusTEB(DocumentEditorContainer *in_document_editor_container) : EditMenus(in_document_editor_container) {}
	};

	virtual void _validate_script() override;

private:
	static void _code_complete_text(void *in_ud, const String &in_code_arg, List<EditorLanguage::CompletionOption> *out_options, bool &out_force);

public:
	// Offers the C++ keywords and the words already in in_code_arg that start like the one at the caret.
	// in_code_arg holds the 0xFFFF sentinel at the caret, as CodeEdit::get_text_for_code_completion gives it.
	static void collect_cpp_completions(const String &in_code_arg, List<EditorLanguage::CompletionOption> *out_options);

	virtual void apply_code() override;

	virtual EditMenusBase *create_edit_menu(DocumentEditorContainer *in_document_editor_container) override { return heap_new(EditMenusTEB(in_document_editor_container)); }

	static void register_editor();

	TextEditor();
};
