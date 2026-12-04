/**************************************************************************/
/*  expression.h                                                          */

#pragma once

#include "core/object/ref_counted.h"

#include <memory>

class ExpressionProgram;

/// The text an `Expression` accepts.
enum class ExpressionSyntax {
	/// Strings, floats, arrays, dictionaries, member access and function calls.
	Full,
	/// Integers and booleans joined by operators and parentheses, as written in preprocessor conditions.
	Conditions,
};

/// Evaluates a one-line formula such as `width * 2 + max(a, b)`.
///
/// Call `parse()` once, then `execute()` as often as needed with different
/// input values. Inputs are named in `parse()` or written as `$0`, `$1` and so on.
/// Identifiers that are not inputs read members of the base object passed to `execute()`.
class Expression : public RefCounted {
	ORBLIT_CLASS(Expression, RefCounted);

protected:
	static void register_members();

	explicit Expression(ExpressionSyntax in_syntax);

public:
	Expression();
	~Expression();

	/// Replaces the stored formula. Returns `ERR_INVALID_PARAMETER` and keeps the
	/// reason in `get_error_text()` when the text is not a valid formula.
	Error parse(const String &in_expression, const Vector<String> &in_input_names = Vector<String>());

	/// Runs the parsed formula. A failed run returns whatever was computed before the
	/// failure, sets `has_execute_failed()` and prints the reason when `in_show_error` is set.
	Variant execute(const Array &in_inputs = Array(), Object *in_base = nullptr, bool in_show_error = true, bool in_const_calls_only = false);

	bool has_execute_failed() const;

	/// The reason for the latest parse or execution failure.
	String get_error_text() const;

private:
	ExpressionSyntax syntax = ExpressionSyntax::Full;
	std::unique_ptr<ExpressionProgram> program;
	String error_text;

	// Starts true so that `execute()` refuses an expression that was never parsed.
	bool has_parse_error = true;
	bool execution_failed = false;
};
