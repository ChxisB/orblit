/**************************************************************************/
/*  editor_help_search.h                                                  */

#pragma once

#include "core/containers/rb_set.h"
#include "core/doc_data.h"
#include "editor/plugins/editor_plugin.h"
#include "scene/ui/dialogs.h"
#include "scene/ui/option_button.h"
#include "scene/ui/tree.h"

class FilterLineEdit;

class EditorHelpSearch : public ConfirmationDialog {
	ORBLIT_CLASS(EditorHelpSearch, ConfirmationDialog);

	enum SearchFlags {
		SEARCH_CLASSES = 1 << 0,
		SEARCH_CONSTRUCTORS = 1 << 1,
		SEARCH_METHODS = 1 << 2,
		SEARCH_OPERATORS = 1 << 3,
		SEARCH_SIGNALS = 1 << 4,
		SEARCH_CONSTANTS = 1 << 5,
		SEARCH_PROPERTIES = 1 << 6,
		SEARCH_THEME_ITEMS = 1 << 7,
		SEARCH_ANNOTATIONS = 1 << 8,
		SEARCH_ALL = SEARCH_CLASSES | SEARCH_CONSTRUCTORS | SEARCH_METHODS | SEARCH_OPERATORS | SEARCH_SIGNALS | SEARCH_CONSTANTS | SEARCH_PROPERTIES | SEARCH_THEME_ITEMS | SEARCH_ANNOTATIONS,
		SEARCH_CASE_SENSITIVE = 1 << 29,
		SEARCH_SHOW_HIERARCHY = 1 << 30
	};

	FilterLineEdit *search_box = nullptr;
	Button *case_sensitive_button = nullptr;
	Button *hierarchy_button = nullptr;
	OptionButton *filter_combo = nullptr;
	Tree *results_tree = nullptr;
	bool old_search = false;
	String old_term;
	int old_search_flags = 0;

	class Runner;
	Ref<Runner> search;

	struct TreeCache {
		HashMap<String, TreeItem *> item_cache;

		void clear();

		~TreeCache() {
			clear();
		}
	} tree_cache;

	void _update_results();

	void _search_box_text_changed(const String &in_text);
	void _filter_combo_item_selected(int in_option);
	void _confirmed();

	bool _all_terms_in_name(const Vector<String> &in_terms, const String &in_name_arg) const;
	void _match_method_name_and_push_back(const String &in_term, const Vector<String> &in_terms, Vector<DocData::MethodDoc> &in_methods, const String &in_type_arg, const String &in_metatype, const String &in_class_name, Dictionary &out_result) const;
	void _match_const_name_and_push_back(const String &in_term, const Vector<String> &in_terms, Vector<DocData::ConstantDoc> &in_constants, const String &in_type_arg, const String &in_metatype, const String &in_class_name, Dictionary &out_result) const;
	void _match_property_name_and_push_back(const String &in_term, const Vector<String> &in_terms, Vector<DocData::PropertyDoc> &in_properties, const String &in_type_arg, const String &in_metatype, const String &in_class_name, Dictionary &out_result) const;
	void _match_theme_property_name_and_push_back(const String &in_term, const Vector<String> &in_terms, Vector<DocData::ThemeItemDoc> &in_properties, const String &in_type_arg, const String &in_metatype, const String &in_class_name, Dictionary &out_result) const;

	Dictionary _native_search_cb(const String &in_search_string, int in_result_limit);
	void _native_action_cb(const String &in_item_string);

protected:
	void _notification(int in_what);
	static void register_members();

public:
	void popup_dialog();
	void popup_dialog(const String &in_term);

	EditorHelpSearch();
};

class EditorHelpSearch::Runner : public RefCounted {
	enum Phase {
		PHASE_MATCH_CLASSES_INIT,
		PHASE_MATCH_CLASSES,
		PHASE_CLASS_ITEMS_INIT,
		PHASE_CLASS_ITEMS,
		PHASE_MEMBER_ITEMS_INIT,
		PHASE_MEMBER_ITEMS,
		PHASE_SELECT_MATCH,
		PHASE_MAX
	};
	int phase = 0;

	template <typename T>
	struct MemberMatch {
		const T *doc = nullptr;
		bool name = false;
		String keyword;

		MemberMatch() {}
		MemberMatch(const T *in_doc) :
				doc(in_doc) {}
	};

	struct ClassMatch {
		const DocData::ClassDoc *doc = nullptr;
		bool name = false;
		String keyword;
		LocalVector<MemberMatch<DocData::MethodDoc>> constructors;
		LocalVector<MemberMatch<DocData::MethodDoc>> methods;
		LocalVector<MemberMatch<DocData::MethodDoc>> operators;
		LocalVector<MemberMatch<DocData::MethodDoc>> signals;
		LocalVector<MemberMatch<DocData::ConstantDoc>> constants;
		LocalVector<MemberMatch<DocData::PropertyDoc>> properties;
		LocalVector<MemberMatch<DocData::ThemeItemDoc>> theme_properties;
		LocalVector<MemberMatch<DocData::MethodDoc>> annotations;

		bool required() {
			return name || !keyword.is_empty() || !constructors.is_empty() || !methods.is_empty() || !operators.is_empty() || !signals.is_empty() || !constants.is_empty() || !properties.is_empty() || !theme_properties.is_empty() || !annotations.is_empty();
		}
	};

	Control *ui_service = nullptr;
	Tree *results_tree = nullptr;
	TreeCache *tree_cache = nullptr;
	String term;
	Vector<String> terms;
	int search_flags;

	Color disabled_color;

	HashMap<String, DocData::ClassDoc>::Iterator iterator_doc;
	LocalVector<RBSet<String, NaturalNoCaseComparator>::Element *> iterator_stack;
	HashMap<String, ClassMatch> matches;
	HashMap<String, ClassMatch>::Iterator iterator_match;
	LocalVector<Pair<DocData::ClassDoc *, String>> matched_classes;
	TreeItem *root_item = nullptr;
	HashMap<String, TreeItem *> class_items;
	TreeItem *matched_item = nullptr;
	float match_highest_score = 0;

	bool _is_class_disabled_by_feature_profile(const StringName &in_class);

	void _populate_cache();
	bool _find_or_create_item(TreeItem *in_parent, const String &in_item_meta, TreeItem *&out_item);

	bool _fill();
	bool _phase_fill_classes_init();
	bool _phase_fill_classes();
	bool _phase_fill_member_items_init();
	bool _phase_fill_member_items();

	bool _slice();
	bool _phase_match_classes_init();
	bool _phase_match_classes();
	bool _phase_class_items_init();
	bool _phase_class_items();
	bool _phase_member_items_init();
	bool _phase_member_items();
	bool _phase_select_match();

	String _build_method_tooltip(const DocData::ClassDoc *in_class_doc, const DocData::MethodDoc *in_doc) const;
	String _build_keywords_tooltip(const String &in_keywords) const;

	void _match_method_name_and_push_back(Vector<DocData::MethodDoc> &in_methods, LocalVector<MemberMatch<DocData::MethodDoc>> *out_match_methods);
	bool _all_terms_in_name(const String &in_name_arg) const;
	String _match_keywords_in_all_terms(const String &in_keywords) const;
	bool _match_string(const String &in_term, const String &in_string_arg) const;
	String _match_keywords(const String &in_term, const String &in_keywords) const;
	void _match_item(TreeItem *in_item, const String &in_text, bool in_is_keywords = false);
	TreeItem *_create_class_hierarchy(const ClassMatch &in_match);
	TreeItem *_create_class_hierarchy(const DocData::ClassDoc *in_class_doc, const String &in_matching_keyword, bool in_gray);
	TreeItem *_create_class_item(TreeItem *in_parent, const DocData::ClassDoc *in_doc, bool in_gray, const String &in_matching_keyword);
	TreeItem *_create_category_item(TreeItem *in_parent, const String &in_class, const StringName &in_icon, const String &in_text, const String &in_metatype);
	TreeItem *_create_method_item(TreeItem *in_parent, const DocData::ClassDoc *in_class_doc, const MemberMatch<DocData::MethodDoc> &in_match);
	TreeItem *_create_constructor_item(TreeItem *in_parent, const DocData::ClassDoc *in_class_doc, const MemberMatch<DocData::MethodDoc> &in_match);
	TreeItem *_create_operator_item(TreeItem *in_parent, const DocData::ClassDoc *in_class_doc, const MemberMatch<DocData::MethodDoc> &in_match);
	TreeItem *_create_signal_item(TreeItem *in_parent, const DocData::ClassDoc *in_class_doc, const MemberMatch<DocData::MethodDoc> &in_match);
	TreeItem *_create_annotation_item(TreeItem *in_parent, const DocData::ClassDoc *in_class_doc, const MemberMatch<DocData::MethodDoc> &in_match);
	TreeItem *_create_constant_item(TreeItem *in_parent, const DocData::ClassDoc *in_class_doc, const MemberMatch<DocData::ConstantDoc> &in_match);
	TreeItem *_create_property_item(TreeItem *in_parent, const DocData::ClassDoc *in_class_doc, const MemberMatch<DocData::PropertyDoc> &in_match);
	TreeItem *_create_theme_property_item(TreeItem *in_parent, const DocData::ClassDoc *in_class_doc, const MemberMatch<DocData::ThemeItemDoc> &in_match);
	TreeItem *_create_member_item(TreeItem *in_parent, const String &in_class_name, const StringName &in_icon, const String &in_name_arg, const String &in_text, const String &in_type_arg, const String &in_metatype, const String &in_tooltip, const String &in_keywords, bool in_is_experimental, const String &in_matching_keyword);

public:
	bool work(uint64_t slot = 16000);

	Runner(Control *in_icon_service, Tree *in_results_tree, TreeCache *in_tree_cache, const String &in_term, int in_search_flags);
};
