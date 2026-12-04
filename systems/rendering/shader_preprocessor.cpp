/**************************************************************************/
/*  shader_preprocessor.cpp                                               */

#include "shader_preprocessor.h"

#include "core/io/resource_loader.h"
#include "core/os/os.h"
#include "systems/rendering/shader_expression.h"

const char32_t CURSOR = 0xFFFF;

// Tokenizer

void ShaderPreprocessor::Tokenizer::add_generated(const ShaderPreprocessor::Token &in_t) {
	generated.push_back(in_t);
}

char32_t ShaderPreprocessor::Tokenizer::next() {
	if (index < size) {
		return code[index++];
	}
	return 0;
}

int ShaderPreprocessor::Tokenizer::get_line() const {
	return line;
}

int ShaderPreprocessor::Tokenizer::get_index() const {
	return index;
}

void ShaderPreprocessor::Tokenizer::get_and_clear_generated(LocalVector<char32_t> *out_out) {
	for (uint32_t i = 0; i < generated.size(); i++) {
		out_out->push_back(generated[i].text);
	}
	generated.clear();
}

void ShaderPreprocessor::Tokenizer::backtrack(char32_t in_what) {
	while (index >= 0) {
		char32_t c = code[index];
		if (c == in_what) {
			break;
		}
		index--;
	}
}

char32_t ShaderPreprocessor::Tokenizer::peek() {
	if (index < size) {
		return code[index];
	}
	return 0;
}

int ShaderPreprocessor::Tokenizer::consume_line_continuations() {
	int skips = 0;

	for (; index < size; index++) {
		char32_t c = code[index];
		if (c != '\\') {
			break;
		}
		if (index + 1 < size && code[index + 1] == '\n') {
			add_generated(Token('\n', line));
			line++;
			skips++;
			index++;
		} else {
			break;
		}
	}
	return skips;
}

LocalVector<ShaderPreprocessor::Token> ShaderPreprocessor::Tokenizer::advance(char32_t in_what) {
	LocalVector<ShaderPreprocessor::Token> tokens;

	while (index < size) {
		char32_t c = code[index];
		if (c == '\\' && consume_line_continuations() > 0) {
			continue;
		}
		index++;
		if (c == '\n') {
			add_generated(ShaderPreprocessor::Token('\n', line));
			line++;
		}

		tokens.push_back(ShaderPreprocessor::Token(c, line));

		if (c == in_what || c == 0) {
			return tokens;
		}
	}
	return LocalVector<ShaderPreprocessor::Token>();
}

void ShaderPreprocessor::Tokenizer::skip_whitespace() {
	while (is_char_space(peek())) {
		next();
	}
}

bool ShaderPreprocessor::Tokenizer::consume_empty_line() {
	// Read until newline and return true if the content was all whitespace/empty.
	return tokens_to_string(advance('\n')).strip_edges().is_empty();
}

String ShaderPreprocessor::Tokenizer::get_identifier(bool *out_is_cursor, bool in_started) {
	if (out_is_cursor != nullptr) {
		*out_is_cursor = false;
	}

	LocalVector<char32_t> text;

	while (true) {
		char32_t c = peek();
		if (c == '\\' && consume_line_continuations() > 0) {
			continue;
		}

		if (is_char_end(c) || c == '(' || c == ')' || c == ',' || c == ';') {
			break;
		}

		if (is_whitespace(c) && in_started) {
			break;
		}
		if (!is_whitespace(c)) {
			in_started = true;
		}

		char32_t n = next();
		if (n == CURSOR) {
			if (out_is_cursor != nullptr) {
				*out_is_cursor = true;
			}
		} else {
			if (in_started) {
				text.push_back(n);
			}
		}
	}

	String id = vector_to_string(text);
	if (!id.is_valid_ascii_identifier()) {
		return "";
	}

	return id;
}

String ShaderPreprocessor::Tokenizer::peek_identifier() {
	const int original = index;
	const int original_line = line;
	String id = get_identifier();
	index = original;
	line = original_line;
	return id;
}

ShaderPreprocessor::Token ShaderPreprocessor::Tokenizer::get_token() {
	while (index < size) {
		const char32_t c = code[index++];
		const Token t = ShaderPreprocessor::Token(c, line);

		switch (c) {
			case ' ':
			case '\t':
				skip_whitespace();
				return ShaderPreprocessor::Token(' ', line);
			case '\n':
				line++;
				return t;
			default:
				return t;
		}
	}
	return ShaderPreprocessor::Token(char32_t(0), line);
}

ShaderPreprocessor::Tokenizer::Tokenizer(const String &in_code_arg) {
	code = in_code_arg;
	line = 0;
	index = 0;
	size = code.size();
}

// ShaderPreprocessor::CommentRemover

String ShaderPreprocessor::CommentRemover::get_error() const {
	if (comments_open != 0) {
		return "Block comment mismatch";
	}
	return "";
}

int ShaderPreprocessor::CommentRemover::get_error_line() const {
	if (comments_open != 0) {
		return comment_line_open;
	}
	return -1;
}

char32_t ShaderPreprocessor::CommentRemover::peek() const {
	if (index < code.size()) {
		return code[index];
	}
	return 0;
}

bool ShaderPreprocessor::CommentRemover::advance(char32_t in_what) {
	while (index < code.size()) {
		char32_t c = code[index++];

		if (c == '\n') {
			line++;
			stripped.push_back('\n');
		}

		if (c == in_what) {
			return true;
		}
	}
	return false;
}

String ShaderPreprocessor::CommentRemover::strip() {
	stripped.clear();
	index = 0;
	line = 0;
	comment_line_open = 0;
	comments_open = 0;
	strings_open = 0;

	while (index < code.size()) {
		char32_t c = code[index++];

		if (c == CURSOR) {
			// Cursor. Maintain.
			stripped.push_back(c);
		} else if (c == '"') {
			if (strings_open <= 0) {
				strings_open++;
			} else {
				strings_open--;
			}
			stripped.push_back(c);
		} else if (c == '/' && strings_open == 0) {
			char32_t p = peek();
			if (p == '/') { // Single line comment.
				advance('\n');
			} else if (p == '*') { // Start of a block comment.
				index++;
				comment_line_open = line;
				comments_open++;
				while (advance('*')) {
					if (peek() == '/') { // End of a block comment.
						comments_open--;
						index++;
						break;
					}
				}
			} else {
				stripped.push_back(c);
			}
		} else if (c == '*' && strings_open == 0) {
			if (peek() == '/') { // Unmatched end of a block comment.
				comment_line_open = line;
				comments_open--;
			} else {
				stripped.push_back(c);
			}
		} else if (c == '\n') {
			line++;
			stripped.push_back(c);
		} else {
			stripped.push_back(c);
		}
	}
	return vector_to_string(stripped);
}

ShaderPreprocessor::CommentRemover::CommentRemover(const String &in_code_arg) {
	code = in_code_arg;
	index = 0;
	line = 0;
	comment_line_open = 0;
	comments_open = 0;
	strings_open = 0;
}

// ShaderPreprocessor::Token

ShaderPreprocessor::Token::Token() {
	text = 0;
	line = -1;
}

ShaderPreprocessor::Token::Token(char32_t in_text, int in_line) {
	text = in_text;
	line = in_line;
}

// ShaderPreprocessor

bool ShaderPreprocessor::is_char_word(char32_t in_char) {
	if ((in_char >= '0' && in_char <= '9') ||
			(in_char >= 'a' && in_char <= 'z') ||
			(in_char >= 'A' && in_char <= 'Z') ||
			in_char == '_') {
		return true;
	}

	return false;
}

bool ShaderPreprocessor::is_char_space(char32_t in_char) {
	return in_char == ' ' || in_char == '\t';
}

bool ShaderPreprocessor::is_char_end(char32_t in_char) {
	return in_char == '\n' || in_char == 0;
}

String ShaderPreprocessor::vector_to_string(const LocalVector<char32_t> &in_v_arg, int in_start, int in_end_arg) {
	const int stop = (in_end_arg == -1) ? in_v_arg.size() : in_end_arg;
	const int count = stop - in_start;

	String result;
	result.resize_uninitialized(count + 1);
	for (int i = 0; i < count; i++) {
		result[i] = in_v_arg[in_start + i];
	}
	result[count] = 0; // Ensure string is null terminated for length() to work.
	return result;
}

String ShaderPreprocessor::tokens_to_string(const LocalVector<Token> &in_tokens) {
	LocalVector<char32_t> result;
	for (const Token &token : in_tokens) {
		result.push_back(token.text);
	}
	return vector_to_string(result);
}

void ShaderPreprocessor::process_directive(Tokenizer *in_tokenizer) {
	bool is_cursor;
	String directive = in_tokenizer->get_identifier(&is_cursor, true);
	if (is_cursor) {
		state->completion_type = COMPLETION_TYPE_DIRECTIVE;
	}

	if (directive == "if") {
		process_if(in_tokenizer);
	} else if (directive == "ifdef") {
		process_ifdef(in_tokenizer);
	} else if (directive == "ifndef") {
		process_ifndef(in_tokenizer);
	} else if (directive == "elif") {
		process_elif(in_tokenizer);
	} else if (directive == "else") {
		process_else(in_tokenizer);
	} else if (directive == "endif") {
		process_endif(in_tokenizer);
	} else if (directive == "error") {
		process_error(in_tokenizer);
	} else if (directive == "define") {
		process_define(in_tokenizer);
	} else if (directive == "undef") {
		process_undef(in_tokenizer);
	} else if (directive == "include") {
		process_include(in_tokenizer);
	} else if (directive == "pragma") {
		process_pragma(in_tokenizer);
	} else {
		set_error(RTR("Unknown directive."), in_tokenizer->get_line());
	}
}

void ShaderPreprocessor::process_define(Tokenizer *in_tokenizer) {
	const int line = in_tokenizer->get_line();

	String label = in_tokenizer->get_identifier();
	if (label.is_empty()) {
		set_error(RTR("Invalid macro name."), line);
		return;
	}

	if (state->defines.has(label)) {
		set_error(RTR("Macro redefinition."), line);
		return;
	}

	Vector<String> args;
	if (in_tokenizer->peek() == '(') {
		// Macro has arguments.
		in_tokenizer->get_token();

		while (true) {
			String name = in_tokenizer->get_identifier();
			if (name.is_empty()) {
				set_error(RTR("Invalid argument name."), line);
				return;
			}
			args.push_back(name);

			in_tokenizer->skip_whitespace();
			char32_t next = in_tokenizer->get_token().text;
			if (next == ')') {
				break;
			} else if (next != ',') {
				set_error(RTR("Expected a comma in the macro argument list."), line);
				return;
			}
		}
	}

	String body = tokens_to_string(in_tokenizer->advance('\n')).strip_edges();
	if (body.begins_with("##")) {
		set_error(RTR("'##' must not appear at beginning of macro expansion."), line);
		return;
	}
	if (body.ends_with("##")) {
		set_error(RTR("'##' must not appear at end of macro expansion."), line);
		return;
	}

	Define *define = heap_new(Define);
	if (!args.is_empty()) {
		define->arguments = args;
	}
	define->body = body;
	state->defines[label] = define;
}

void ShaderPreprocessor::process_elif(Tokenizer *in_tokenizer) {
	const int line = in_tokenizer->get_line();

	if (state->current_branch == nullptr || state->current_branch->else_defined) {
		set_error(vformat(RTR("Unmatched '%s' directive."), "elif"), line);
		return;
	}
	if (state->previous_region != nullptr) {
		state->previous_region->to_line = line - 1;
	}

	String body = tokens_to_string(in_tokenizer->advance('\n')).strip_edges();
	if (body.is_empty()) {
		set_error(RTR("Missing condition."), line);
		return;
	}

	Error error = expand_condition(body, line, body);
	if (error != OK) {
		return;
	}

	error = expand_macros(body, line, body);
	if (error != OK) {
		return;
	}

	ShaderExpression expression;
	Vector<String> names;
	error = expression.parse(body, names);
	if (error != OK) {
		set_error(expression.get_error_text(), line);
		return;
	}

	Variant v = expression.execute(Array(), nullptr, false);
	if (v.get_type() == Variant::NIL) {
		set_error(RTR("Condition evaluation error."), line);
		return;
	}

	bool skip = false;
	for (int i = 0; i < state->current_branch->conditions.size(); i++) {
		if (state->current_branch->conditions[i]) {
			skip = true;
			break;
		}
	}

	bool success = !skip && v.booleanize();
	start_branch_condition(in_tokenizer, success, true);

	if (state->save_regions) {
		add_region(line + 1, success, state->previous_region->parent);
	}
}

void ShaderPreprocessor::process_else(Tokenizer *in_tokenizer) {
	const int line = in_tokenizer->get_line();

	if (state->current_branch == nullptr || state->current_branch->else_defined) {
		set_error(vformat(RTR("Unmatched '%s' directive."), "else"), line);
		return;
	}
	if (state->previous_region != nullptr) {
		state->previous_region->to_line = line - 1;
	}

	if (!in_tokenizer->consume_empty_line()) {
		set_error(vformat(RTR("Invalid '%s' directive."), "else"), line);
	}

	bool skip = false;
	for (int i = 0; i < state->current_branch->conditions.size(); i++) {
		if (state->current_branch->conditions[i]) {
			skip = true;
			break;
		}
	}
	state->current_branch->else_defined = true;

	if (state->save_regions) {
		add_region(line + 1, !skip, state->previous_region->parent);
	}

	if (skip) {
		Vector<String> ends;
		ends.push_back("endif");
		// Legacy return value.
		_ALLOW_DISCARD_ next_directive(in_tokenizer, ends);
	}
}

void ShaderPreprocessor::process_endif(Tokenizer *in_tokenizer) {
	const int line = in_tokenizer->get_line();

	state->condition_depth--;
	if (state->condition_depth < 0) {
		set_error(vformat(RTR("Unmatched '%s' directive."), "endif"), line);
		return;
	}
	if (state->previous_region != nullptr) {
		state->previous_region->to_line = line - 1;
		state->previous_region = state->previous_region->parent;
	}

	if (!in_tokenizer->consume_empty_line()) {
		set_error(vformat(RTR("Invalid '%s' directive."), "endif"), line);
	}

	state->current_branch = state->current_branch->parent;
	state->branches.pop_back();
}

void ShaderPreprocessor::process_error(Tokenizer *in_tokenizer) {
	const int line = in_tokenizer->get_line();

	const String body = tokens_to_string(in_tokenizer->advance('\n')).strip_edges();
	if (body.is_empty()) {
		set_error(" ", line);
	} else {
		set_error(body, line);
	}

	if (!in_tokenizer->consume_empty_line()) {
		set_error(vformat(RTR("Invalid '%s' directive."), "error"), line);
	}
}

void ShaderPreprocessor::process_if(Tokenizer *in_tokenizer) {
	const int line = in_tokenizer->get_line();

	String body = tokens_to_string(in_tokenizer->advance('\n')).strip_edges();
	if (body.is_empty()) {
		set_error(RTR("Missing condition."), line);
		return;
	}

	Error error = expand_condition(body, line, body);
	if (error != OK) {
		return;
	}

	error = expand_macros(body, line, body);
	if (error != OK) {
		return;
	}

	ShaderExpression expression;
	Vector<String> names;
	error = expression.parse(body, names);
	if (error != OK) {
		set_error(expression.get_error_text(), line);
		return;
	}

	Variant v = expression.execute(Array(), nullptr, false);
	if (v.get_type() == Variant::NIL) {
		set_error(RTR("Condition evaluation error."), line);
		return;
	}

	bool success = v.booleanize();
	start_branch_condition(in_tokenizer, success);

	if (state->save_regions) {
		add_region(line + 1, success, state->previous_region);
	}
}

void ShaderPreprocessor::process_ifdef(Tokenizer *in_tokenizer) {
	const int line = in_tokenizer->get_line();
	bool is_cursor = false;

	String label = in_tokenizer->get_identifier(&is_cursor);
	if (label.is_empty()) {
		set_error(RTR("Invalid macro name."), line);
		return;
	}

	if (is_cursor) {
		state->completion_show_defines = true;
	}

	if (!in_tokenizer->consume_empty_line()) {
		set_error(vformat(RTR("Invalid '%s' directive."), "ifdef"), line);
		return;
	}

	bool success = state->defines.has(label);
	start_branch_condition(in_tokenizer, success);

	if (state->save_regions) {
		add_region(line + 1, success, state->previous_region);
	}
}

void ShaderPreprocessor::process_ifndef(Tokenizer *in_tokenizer) {
	const int line = in_tokenizer->get_line();

	String label = in_tokenizer->get_identifier();
	if (label.is_empty()) {
		set_error(RTR("Invalid macro name."), line);
		return;
	}

	if (!in_tokenizer->consume_empty_line()) {
		set_error(vformat(RTR("Invalid '%s' directive."), "ifndef"), line);
		return;
	}

	bool success = !state->defines.has(label);
	start_branch_condition(in_tokenizer, success);

	if (state->save_regions) {
		add_region(line + 1, success, state->previous_region);
	}
}

void ShaderPreprocessor::process_include(Tokenizer *in_tokenizer) {
	const int line = in_tokenizer->get_line();

	in_tokenizer->advance('"');
	String path = tokens_to_string(in_tokenizer->advance('"'));
	for (int i = 0; i < path.length(); i++) {
		if (path[i] == '\n') {
			break; //stop parsing
		}
		if (path[i] == CURSOR) {
			state->completion_type = COMPLETION_TYPE_INCLUDE_PATH;
			break;
		}
	}
	path = path.substr(0, path.length() - 1);

	if (path.is_empty() || !in_tokenizer->consume_empty_line()) {
		set_error(RTR("Invalid path."), line);
		return;
	}

	path = path.simplify_path();
	if (path.is_relative_path()) {
		path = state->current_filename.get_base_dir().path_join(path);
	}

	if (!ResourceLoader::exists(path)) {
		set_error(RTR("Shader include file does not exist:") + " " + path, line);
		return;
	}

	Ref<Resource> res = ResourceLoader::load(path);
	if (res.is_null()) {
		set_error(RTR("Shader include load failed. Does the shader include exist? Is there a cyclic dependency?"), line);
		return;
	}

	Ref<ShaderInclude> shader_inc = res;
	if (shader_inc.is_null()) {
		set_error(RTR("Shader include resource type is wrong."), line);
		return;
	}

	String included = shader_inc->get_code();
	if (!included.is_empty()) {
		uint64_t code_hash = included.hash64();
		if (state->cyclic_include_hashes.find(code_hash)) {
			set_error(RTR("Cyclic include found") + ": " + path, line);
			return;
		}
	}

	state->shader_includes.insert(shader_inc);

	const String real_path = shader_inc->get_path();
	if (state->includes.has(real_path)) {
		// Already included, skip.
		// This is a valid check because 2 separate include paths could use some
		// of the same shared functions from a common shader include.
		return;
	}

	// Mark as included.
	state->includes.insert(real_path);

	state->include_depth++;
	if (state->include_depth > 25) {
		set_error(RTR("Shader max include depth exceeded."), line);
		return;
	}

	String old_filename = state->current_filename;
	state->current_filename = real_path;
	ShaderPreprocessor processor;

	int prev_condition_depth = state->condition_depth;
	state->condition_depth = 0;

	FilePosition fp;
	fp.file = state->current_filename;
	fp.line = line + 1;
	state->include_positions.push_back(fp);

	String result;
	processor.preprocess(state, included, result);
	add_to_output("@@>" + real_path + "\n"); // Add token for enter include path
	add_to_output(result);
	add_to_output("\n@@<" + real_path + "\n"); // Add token for exit include path.

	// Reset to last include if there are no errors. We want to use this as context.
	if (state->error.is_empty()) {
		state->current_filename = old_filename;
		state->include_positions.pop_back();
	} else {
		return;
	}

	state->include_depth--;
	state->condition_depth = prev_condition_depth;
}

void ShaderPreprocessor::process_pragma(Tokenizer *in_tokenizer) {
	const int line = in_tokenizer->get_line();

	bool is_cursor;
	const String label = in_tokenizer->get_identifier(&is_cursor);
	if (is_cursor) {
		state->completion_type = COMPLETION_TYPE_PRAGMA;
	}

	if (label.is_empty()) {
		set_error(vformat(RTR("Invalid '%s' directive."), "pragma"), line);
		return;
	}

	// Explicitly handle pragma values here.
	// If more pragma options are created, then refactor into a more defined structure.
	if (label == "disable_preprocessor") {
		state->disabled = true;
	} else {
		set_error(vformat(RTR("Invalid '%s' directive."), "pragma"), line);
		return;
	}

	if (!in_tokenizer->consume_empty_line()) {
		set_error(vformat(RTR("Invalid '%s' directive."), "pragma"), line);
		return;
	}
}

void ShaderPreprocessor::process_undef(Tokenizer *in_tokenizer) {
	const int line = in_tokenizer->get_line();
	const String label = in_tokenizer->get_identifier();
	if (label.is_empty() || !in_tokenizer->consume_empty_line()) {
		set_error(vformat(RTR("Invalid '%s' directive."), "undef"), line);
		return;
	}

	if (state->defines.has(label)) {
		if (state->defines[label]->is_builtin) {
			set_error(vformat(RTR("Cannot use '%s' on built-in define."), "undef"), line);
			return;
		}

		heap_delete(state->defines[label]);
		state->defines.erase(label);
	}
}

void ShaderPreprocessor::add_region(int in_line, bool in_enabled, Region *in_parent_region) {
	Region region;
	region.file = state->current_filename;
	region.enabled = in_enabled;
	region.from_line = in_line;
	region.parent = in_parent_region;
	state->previous_region = &state->regions[region.file].push_back(region)->get();
}

void ShaderPreprocessor::start_branch_condition(Tokenizer *in_tokenizer, bool in_success_arg, bool in_continue) {
	if (!in_continue) {
		state->condition_depth++;
		state->current_branch = &state->branches.push_back(Branch(in_success_arg, state->current_branch))->get();
	} else {
		state->current_branch->conditions.push_back(in_success_arg);
	}
	if (!in_success_arg) {
		Vector<String> ends;
		ends.push_back("elif");
		ends.push_back("else");
		ends.push_back("endif");
		// Legacy return value.
		_ALLOW_DISCARD_ next_directive(in_tokenizer, ends);
	}
}

void ShaderPreprocessor::expand_output_macros(int in_start, int in_line_number) {
	String line = vector_to_string(output, in_start, output.size());

	Error error = expand_macros(line, in_line_number - 1, line); // We are already on next line, so -1.
	if (error != OK) {
		return;
	}

	output.resize(in_start);

	add_to_output(line);
}

Error ShaderPreprocessor::expand_condition(const String &in_string_arg, int in_line, String &out_expanded) {
	// Checks bracket count to be even + check the cursor position.
	{
		int bracket_start_count = 0;
		int bracket_end_count = 0;

		for (int i = 0; i < in_string_arg.size(); i++) {
			switch (in_string_arg[i]) {
				case CURSOR:
					state->completion_type = COMPLETION_TYPE_CONDITION;
					state->completion_show_defines = true;
					break;
				case '(':
					bracket_start_count++;
					break;
				case ')':
					bracket_end_count++;
					break;
			}
		}
		if (bracket_start_count > bracket_end_count) {
			_set_expected_error(")", in_line);
			return FAILED;
		}
		if (bracket_end_count > bracket_start_count) {
			_set_expected_error("(", in_line);
			return FAILED;
		}
	}

	String result = in_string_arg;

	int index = 0;
	int index_start = 0;
	int index_end = 0;

	while (find_match(result, "defined", index, index_start)) {
		bool open_bracket = false;
		bool found_word = false;
		bool word_completed = false;

		LocalVector<char32_t> text;
		int post_bracket_index = -1;
		int size = result.size();

		for (int i = (index_start - 1); i < size; i++) {
			char32_t c = result[i];
			if (c == 0) {
				if (found_word) {
					word_completed = true;
				}
				break;
			}
			char32_t cs[] = { c, '\0' };
			String s = String(cs);
			bool is_space = is_char_space(c);

			if (word_completed) {
				if (c == ')') {
					continue;
				}
				if (c == '|' || c == '&') {
					if (open_bracket) {
						_set_unexpected_token_error(s, in_line);
						return FAILED;
					}
					break;
				} else if (!is_space) {
					_set_unexpected_token_error(s, in_line);
					return FAILED;
				}
			} else if (is_space) {
				if (found_word && !open_bracket) {
					index_end = i;
					word_completed = true;
				}
			} else if (c == '(') {
				if (open_bracket) {
					_set_unexpected_token_error(s, in_line);
					return FAILED;
				}
				open_bracket = true;
			} else if (c == ')') {
				if (open_bracket) {
					if (!found_word) {
						_set_unexpected_token_error(s, in_line);
						return FAILED;
					}
					open_bracket = false;
					post_bracket_index = i + 1;
				} else {
					index_end = i;
				}
				word_completed = true;
			} else if (is_char_word(c)) {
				text.push_back(c);
				found_word = true;
			} else {
				_set_unexpected_token_error(s, in_line);
				return FAILED;
			}
		}

		if (word_completed) {
			if (open_bracket) {
				_set_expected_error(")", in_line);
				return FAILED;
			}
			if (post_bracket_index != -1) {
				index_end = post_bracket_index;
			}

			String body = state->defines.has(vector_to_string(text)) ? "true" : "false";
			String temp = result;

			result = result.substr(0, index) + body;
			index_start = result.length();
			if (index_end > 0) {
				result += temp.substr(index_end);
			}
		} else {
			set_error(RTR("Invalid macro name."), in_line);
			return FAILED;
		}
	}
	out_expanded = result;
	return OK;
}

Error ShaderPreprocessor::expand_macros(const String &in_string_arg, int in_line, String &out_expanded) {
	String iterative = in_string_arg;
	int pass_count = 0;
	bool expanded = true;

	while (expanded) {
		expanded = false;

		// As long as we find something to expand, keep going.
		for (const RBMap<String, Define *>::Element *E = state->defines.front(); E; E = E->next()) {
			if (expand_macros_once(iterative, in_line, E, iterative)) {
				expanded = true;
			}
		}

		pass_count++;
		if (pass_count > 50) {
			set_error(RTR("Macro expansion limit exceeded."), in_line);
			break;
		}
	}

	out_expanded = iterative;

	if (!state->error.is_empty()) {
		return FAILED;
	}
	return OK;
}

bool ShaderPreprocessor::expand_macros_once(const String &in_line, int in_line_number, const RBMap<String, Define *>::Element *in_define_pair, String &out_expanded) {
	String result = in_line;

	const String &key = in_define_pair->key();
	const Define *define = in_define_pair->value();

	int index_start = 0;
	int index = 0;
	if (find_match(result, key, index, index_start)) {
		String body = define->body;
		if (define->arguments.size() > 0) {
			// Complex macro with arguments.

			int args_start = -1;
			int args_end = -1;
			int brackets_open = 0;
			Vector<String> args;
			for (int i = index_start - 1; i < in_line.length(); i++) {
				bool add_argument = false;
				bool reached_end = false;
				char32_t c = in_line[i];

				if (c == '(') {
					brackets_open++;
					if (brackets_open == 1) {
						args_start = i + 1;
						args_end = -1;
					}
				} else if (c == ')') {
					brackets_open--;
					if (brackets_open == 0) {
						args_end = i;
						add_argument = true;
						reached_end = true;
					}
				} else if (c == ',') {
					if (brackets_open == 1) {
						args_end = i;
						add_argument = true;
					}
				}

				if (add_argument) {
					if (args_start == -1 || args_end == -1) {
						set_error(RTR("Invalid macro argument list."), in_line_number);
						return false;
					}

					String arg = in_line.substr(args_start, args_end - args_start).strip_edges();
					if (arg.is_empty()) {
						set_error(RTR("Invalid macro argument."), in_line_number);
						return false;
					}
					args.append(arg);

					args_start = args_end + 1;
				}

				if (reached_end) {
					break;
				}
			}

			if (args.size() != define->arguments.size()) {
				set_error(RTR("Invalid macro argument count."), in_line_number);
				return false;
			}

			// Insert macro arguments into the body.
			for (int i = 0; i < args.size(); i++) {
				String arg_name = define->arguments[i];
				int arg_index_start = 0;
				int arg_index = 0;
				while (find_match(body, arg_name, arg_index, arg_index_start)) {
					body = body.substr(0, arg_index) + args[i] + body.substr(arg_index + arg_name.length());
					// Manually reset arg_index_start to where the arg value of the define finishes.
					// This ensures we don't skip the other args of this macro in the string.
					arg_index_start = arg_index + args[i].length() + 1;
				}
			}

			concatenate_macro_body(body);

			result = result.substr(0, index) + " " + body + " " + result.substr(args_end + 1);
		} else {
			concatenate_macro_body(body);

			result = result.substr(0, index) + " " + body + " " + result.substr(index + key.length());
		}

		out_expanded = result;
		return true;
	}

	return false;
}

bool ShaderPreprocessor::find_match(const String &in_string_arg, const String &in_value, int &out_index_arg, int &out_index_start) {
	// Looks for value in string and then determines if the boundaries
	// are non-word characters. This method semi-emulates \b in regex.
	out_index_arg = in_string_arg.find(in_value, out_index_start);
	while (out_index_arg > -1) {
		if (out_index_arg > 0) {
			if (is_char_word(in_string_arg[out_index_arg - 1])) {
				out_index_start = out_index_arg + 1;
				out_index_arg = in_string_arg.find(in_value, out_index_start);
				continue;
			}
		}

		if (out_index_arg + in_value.length() < in_string_arg.length()) {
			if (is_char_word(in_string_arg[out_index_arg + in_value.length()])) {
				out_index_start = out_index_arg + in_value.length() + 1;
				out_index_arg = in_string_arg.find(in_value, out_index_start);
				continue;
			}
		}

		// Return and shift index start automatically for next call.
		out_index_start = out_index_arg + in_value.length() + 1;
		return true;
	}

	return false;
}

void ShaderPreprocessor::concatenate_macro_body(String &out_body) {
	int index_start = out_body.find("##");
	while (index_start > -1) {
		int index_end = index_start + 2; // First character after ##.
		// The macro was checked during creation so this should never happen.
		RETURN_IF_BAD_INDEX(index_end, out_body.size());

		// If there more than two # in a row, then it's not a concatenation.
		bool is_concat = true;
		while (index_end <= out_body.length() && out_body[index_end] == '#') {
			index_end++;
			is_concat = false;
		}
		if (!is_concat) {
			index_start = out_body.find("##", index_end);
			continue;
		}

		// Skip whitespace after ##.
		while (index_end < out_body.length() && is_char_space(out_body[index_end])) {
			index_end++;
		}

		// Skip whitespace before ##.
		while (index_start >= 1 && is_char_space(out_body[index_start - 1])) {
			index_start--;
		}

		out_body = out_body.substr(0, index_start) + out_body.substr(index_end);

		index_start = out_body.find("##", index_start);
	}
}

String ShaderPreprocessor::next_directive(Tokenizer *in_tokenizer, const Vector<String> &in_directives) {
	const int line = in_tokenizer->get_line();
	int nesting = 0;

	while (true) {
		in_tokenizer->advance('#');

		String id = in_tokenizer->peek_identifier();
		if (id.is_empty()) {
			break;
		}

		if (nesting == 0) {
			for (int i = 0; i < in_directives.size(); i++) {
				if (in_directives[i] == id) {
					in_tokenizer->backtrack('#');
					return id;
				}
			}
		}

		if (id == "ifdef" || id == "ifndef" || id == "if") {
			nesting++;
		} else if (id == "endif") {
			nesting--;
		}
	}

	set_error(RTR("Can't find matching branch directive."), line);
	return "";
}

void ShaderPreprocessor::add_to_output(const String &in_str) {
	for (int i = 0; i < in_str.length(); i++) {
		output.push_back(in_str[i]);
	}
}

void ShaderPreprocessor::set_error(const String &in_error_arg, int in_line) {
	if (state->error.is_empty()) {
		state->error = in_error_arg;
		FilePosition fp;
		fp.file = state->current_filename;
		fp.line = in_line + 1;
		state->include_positions.push_back(fp);
	}
}

ShaderPreprocessor::Define *ShaderPreprocessor::create_define(const String &in_body) {
	ShaderPreprocessor::Define *define = heap_new(Define);
	define->body = in_body;
	return define;
}

void ShaderPreprocessor::insert_builtin_define(String in_name_arg, String in_value, State &in_state_arg) {
	Define *define = heap_new(Define);
	define->is_builtin = true;
	define->body = in_value;
	in_state_arg.defines[in_name_arg] = define;
}

void ShaderPreprocessor::clear_state() {
	if (state != nullptr) {
		for (const RBMap<String, Define *>::Element *E = state->defines.front(); E; E = E->next()) {
			heap_delete(E->get());
		}
		state->defines.clear();
	}
	state = nullptr;
}

Error ShaderPreprocessor::preprocess(State *in_state_arg, const String &in_code_arg, String &out_result) {
	output.clear();

	state = in_state_arg;

	CommentRemover remover(in_code_arg);
	String stripped = remover.strip();
	String error = remover.get_error();
	if (!error.is_empty()) {
		set_error(error, remover.get_error_line());
		return FAILED;
	}

	// Track code hashes to prevent cyclic include.
	uint64_t code_hash = in_code_arg.hash64();
	state->cyclic_include_hashes.push_back(code_hash);

	Tokenizer in_tokenizer(stripped);
	int last_size = 0;
	bool has_symbols_before_directive = false;

	while (true) {
		const Token &t = in_tokenizer.get_token();

		if (t.text == 0) {
			break;
		}

		// Add autogenerated tokens if there are any.
		in_tokenizer.get_and_clear_generated(&output);

		if (state->disabled) {
			// Preprocessor was disabled.
			// Read the rest of the file into the output.
			output.push_back(t.text);
			continue;
		}

		if (t.text == '#') {
			if (has_symbols_before_directive) {
				set_error(RTR("Invalid symbols placed before directive."), in_tokenizer.get_line());
				state->cyclic_include_hashes.erase(code_hash); // Remove this hash.
				return FAILED;
			}
			process_directive(&in_tokenizer);
		} else {
			if (is_char_end(t.text)) {
				expand_output_macros(last_size, in_tokenizer.get_line());
				last_size = output.size();
				has_symbols_before_directive = false;
			} else if (!is_char_space(t.text)) {
				has_symbols_before_directive = true;
			}
			output.push_back(t.text);
		}

		if (!state->error.is_empty()) {
			state->cyclic_include_hashes.erase(code_hash); // Remove this hash.
			return FAILED;
		}
	}
	state->cyclic_include_hashes.erase(code_hash); // Remove this hash.

	if (!state->disabled) {
		if (state->condition_depth != 0) {
			set_error(RTR("Unmatched conditional statement."), in_tokenizer.line);
			return FAILED;
		}

		expand_output_macros(last_size, in_tokenizer.get_line());
	}

	out_result = vector_to_string(output);

	return OK;
}

void ShaderPreprocessor::_prepare_state(ShaderPreprocessor::State &rp_state, const String &in_filename, bool in_save_regions) {
	if (!in_filename.is_empty()) {
		rp_state.current_filename = in_filename;
		rp_state.save_regions = in_save_regions;
	}

	// Built-in defines.
	{
		const String rendering_method = OS::get_singleton()->get_current_rendering_method();

		if (rendering_method == "forward_plus") {
			insert_builtin_define("CURRENT_RENDERER", _MKSTR(2), rp_state);
		} else if (rendering_method == "mobile") {
			insert_builtin_define("CURRENT_RENDERER", _MKSTR(1), rp_state);
		} else { // gl_compatibility
			insert_builtin_define("CURRENT_RENDERER", _MKSTR(0), rp_state);
		}

		insert_builtin_define("RENDERER_COMPATIBILITY", _MKSTR(0), rp_state);
		insert_builtin_define("RENDERER_MOBILE", _MKSTR(1), rp_state);
		insert_builtin_define("RENDERER_FORWARD_PLUS", _MKSTR(2), rp_state);
	}
}

Error ShaderPreprocessor::preprocess(const String &in_code_arg, const String &in_filename, String &out_result, HashSet<Ref<ShaderInclude>> *out_includes) {
	State pp_state;
	_prepare_state(pp_state, in_filename, false);
	Error err = preprocess(&pp_state, in_code_arg, out_result);
	if (out_includes) {
		*out_includes = pp_state.shader_includes;
	}
	clear_state();
	return err;
}

#ifdef TOOLS_ENABLED
Error ShaderPreprocessor::preprocess_for_editor(const String &in_code_arg, const String &in_filename, String &out_result, String *out_error_text, List<FilePosition> *out_error_position, List<Region> *out_regions, List<EditorLanguage::CompletionOption> *out_completion_options, List<EditorLanguage::CompletionOption> *out_completion_defines, IncludeCompletionFunction in_include_completion_func) {
	State pp_state;
	_prepare_state(pp_state, in_filename, out_regions != nullptr);
	Error err = preprocess(&pp_state, in_code_arg, out_result);

	if (err != OK) {
		if (out_error_text) {
			*out_error_text = pp_state.error;
		}
		if (out_error_position) {
			*out_error_position = pp_state.include_positions;
		}
	}
	if (out_regions) {
		*out_regions = pp_state.regions[in_filename];
	}

	if (out_completion_defines) {
		for (const KeyValue<String, Define *> &E : state->defines) {
			EditorLanguage::CompletionOption option(E.key, EditorLanguage::CompletionKind::CONSTANT);
			out_completion_defines->push_back(option);
		}
	}

	if (out_completion_options) {
		switch (pp_state.completion_type) {
			case COMPLETION_TYPE_DIRECTIVE: {
				List<String> options;
				get_keyword_list(&options, true, true);

				for (const String &E : options) {
					EditorLanguage::CompletionOption option(E, EditorLanguage::CompletionKind::PLAIN_TEXT);
					out_completion_options->push_back(option);
				}

			} break;
			case COMPLETION_TYPE_PRAGMA: {
				List<String> options;
				ShaderPreprocessor::get_pragma_list(&options);

				for (const String &E : options) {
					EditorLanguage::CompletionOption option(E, EditorLanguage::CompletionKind::PLAIN_TEXT);
					out_completion_options->push_back(option);
				}

			} break;
			case COMPLETION_TYPE_CONDITION: {
				EditorLanguage::CompletionOption option("defined", EditorLanguage::CompletionKind::PLAIN_TEXT);
				out_completion_options->push_back(option);

			} break;
			case COMPLETION_TYPE_INCLUDE_PATH: {
				if (in_include_completion_func && out_completion_options) {
					in_include_completion_func(out_completion_options);
				}

			} break;
			default: {
			}
		}
	}

	if (state->completion_show_defines) {
		for (const KeyValue<String, Define *> &E : state->defines) {
			EditorLanguage::CompletionOption option(E.key, EditorLanguage::CompletionKind::CONSTANT);
			out_completion_options->push_back(option);
		}
	}

	clear_state();

	return err;
}
#endif

void ShaderPreprocessor::get_keyword_list(List<String> *out_keywords, bool in_include_shader_keywords, bool in_ignore_context_keywords) {
	out_keywords->push_back("define");
	if (!in_ignore_context_keywords) {
		out_keywords->push_back("defined");
	}
	out_keywords->push_back("elif");
	if (in_include_shader_keywords) {
		out_keywords->push_back("else");
	}
	out_keywords->push_back("endif");
	out_keywords->push_back("error");
	if (in_include_shader_keywords) {
		out_keywords->push_back("if");
	}
	out_keywords->push_back("ifdef");
	out_keywords->push_back("ifndef");
	out_keywords->push_back("include");
	out_keywords->push_back("pragma");
	out_keywords->push_back("undef");
}

void ShaderPreprocessor::get_pragma_list(List<String> *out_pragmas) {
	out_pragmas->push_back("disable_preprocessor");
}

ShaderPreprocessor::ShaderPreprocessor() {
}

ShaderPreprocessor::~ShaderPreprocessor() {
}
