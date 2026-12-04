/**************************************************************************/
/*  shader_preprocessor.h                                                 */

#pragma once

#include "core/containers/list.h"
#include "core/containers/local_vector.h"
#include "core/containers/rb_map.h"
#include "core/containers/rb_set.h"
#include "core/string/ustring.h"
#include "scene/resources/shader_include.h"

#ifdef TOOLS_ENABLED
#include "core/object/editor_language.h"
#endif

class ShaderPreprocessor {
public:
	enum CompletionType {
		COMPLETION_TYPE_NONE,
		COMPLETION_TYPE_DIRECTIVE,
		COMPLETION_TYPE_PRAGMA_DIRECTIVE,
		COMPLETION_TYPE_PRAGMA,
		COMPLETION_TYPE_CONDITION,
		COMPLETION_TYPE_INCLUDE_PATH,
	};

	struct FilePosition {
		String file;
		int line = 0;
	};

	struct Region {
		String file;
		int from_line = -1;
		int to_line = -1;
		bool enabled = false;
		Region *parent = nullptr;
	};

private:
	struct Token {
		char32_t text;
		int line;

		Token();
		Token(char32_t in_text, int in_line);
	};

	// The real preprocessor that understands basic shader and preprocessor language syntax.
	class Tokenizer {
	public:
		String code;
		int line;
		int index;
		int size;
		LocalVector<Token> generated;

	private:
		void add_generated(const Token &in_t);
		char32_t next();

	public:
		int get_line() const;
		int get_index() const;
		char32_t peek();
		int consume_line_continuations();

		void get_and_clear_generated(LocalVector<char32_t> *out_out);
		void backtrack(char32_t in_what);
		LocalVector<Token> advance(char32_t in_what);
		void skip_whitespace();
		bool consume_empty_line();
		String get_identifier(bool *out_is_cursor = nullptr, bool in_started = false);
		String peek_identifier();
		Token get_token();

		Tokenizer(const String &in_code_arg);
	};

	class CommentRemover {
	private:
		LocalVector<char32_t> stripped;
		String code;
		int index;
		int line;
		int comment_line_open;
		int comments_open;
		int strings_open;

	public:
		String get_error() const;
		int get_error_line() const;
		char32_t peek() const;

		bool advance(char32_t in_what);
		String strip();

		CommentRemover(const String &in_code_arg);
	};

	struct Define {
		Vector<String> arguments;
		String body;
		bool is_builtin = false;
	};

	struct Branch {
		Vector<bool> conditions;
		Branch *parent = nullptr;
		bool else_defined = false;

		Branch() {}

		Branch(bool in_condition, Branch *in_parent) :
				parent(in_parent) {
			conditions.push_back(in_condition);
		}
	};

	struct State {
		RBMap<String, Define *> defines;
		List<Branch> branches;
		Branch *current_branch = nullptr;
		int condition_depth = 0;
		RBSet<String> includes;
		List<uint64_t> cyclic_include_hashes; // Holds code hash of includes.
		int include_depth = 0;
		String current_filename;
		String current_shader_type;
		String error;
		List<FilePosition> include_positions;
		bool save_regions = false;
		RBMap<String, List<Region>> regions;
		Region *previous_region = nullptr;
		bool disabled = false;
		CompletionType completion_type = COMPLETION_TYPE_NONE;
		HashSet<Ref<ShaderInclude>> shader_includes;
		bool completion_show_defines = false;
	};

private:
	LocalVector<char32_t> output;
	State *state = nullptr;

private:
	static bool is_char_word(char32_t in_char);
	static bool is_char_space(char32_t in_char);
	static bool is_char_end(char32_t in_char);
	static String vector_to_string(const LocalVector<char32_t> &in_v_arg, int in_start = 0, int in_end_arg = -1);
	static String tokens_to_string(const LocalVector<Token> &in_tokens);

	void _set_expected_error(const String &in_what, int in_line) {
		set_error(vformat(RTR("Expected a '%s'."), in_what), in_line);
	}

	void _set_unexpected_token_error(const String &in_what, int in_line) {
		set_error(vformat(RTR("Unexpected token: '%s'."), in_what), in_line);
	}

	void process_directive(Tokenizer *in_tokenizer);
	void process_define(Tokenizer *in_tokenizer);
	void process_elif(Tokenizer *in_tokenizer);
	void process_else(Tokenizer *in_tokenizer);
	void process_endif(Tokenizer *in_tokenizer);
	void process_error(Tokenizer *in_tokenizer);
	void process_if(Tokenizer *in_tokenizer);
	void process_ifdef(Tokenizer *in_tokenizer);
	void process_ifndef(Tokenizer *in_tokenizer);
	void process_include(Tokenizer *in_tokenizer);
	void process_pragma(Tokenizer *in_tokenizer);
	void process_undef(Tokenizer *in_tokenizer);

	void add_region(int in_line, bool in_enabled, Region *in_parent_region);
	void start_branch_condition(Tokenizer *in_tokenizer, bool in_success_arg, bool in_continue = false);

	Error expand_condition(const String &in_string_arg, int in_line, String &out_result);
	void expand_output_macros(int in_start, int in_line);
	Error expand_macros(const String &in_string_arg, int in_line, String &out_result);
	bool expand_macros_once(const String &in_line, int in_line_number, const RBMap<String, Define *>::Element *in_define_pair, String &out_expanded);
	bool find_match(const String &in_string_arg, const String &in_value, int &out_index_arg, int &out_index_start);
	void concatenate_macro_body(String &out_body);

	String next_directive(Tokenizer *in_tokenizer, const Vector<String> &in_directives);
	void add_to_output(const String &in_str);
	void set_error(const String &in_error_arg, int in_line);

	static Define *create_define(const String &in_body);
	void insert_builtin_define(String in_name_arg, String in_value, State &in_state_arg);

	void clear_state();

	Error preprocess(State *in_state_arg, const String &in_code_arg, String &out_result);

	void _prepare_state(ShaderPreprocessor::State &rp_state, const String &in_filename, bool in_save_regions);

public:
	Error preprocess(const String &in_code_arg, const String &in_filename, String &out_result, HashSet<Ref<ShaderInclude>> *out_includes = nullptr);

#ifdef TOOLS_ENABLED
	typedef void (*IncludeCompletionFunction)(List<EditorLanguage::CompletionOption> *);

	Error preprocess_for_editor(const String &in_code_arg, const String &in_filename, String &out_result, String *out_error_text = nullptr, List<FilePosition> *out_error_position = nullptr, List<Region> *out_regions = nullptr, List<EditorLanguage::CompletionOption> *out_completion_options = nullptr, List<EditorLanguage::CompletionOption> *out_completion_defines = nullptr, IncludeCompletionFunction in_include_completion_func = nullptr);
#endif

	static void get_keyword_list(List<String> *out_keywords, bool in_include_shader_keywords, bool in_ignore_context_keywords = false);
	static void get_pragma_list(List<String> *out_pragmas);

	ShaderPreprocessor();
	~ShaderPreprocessor();
};
