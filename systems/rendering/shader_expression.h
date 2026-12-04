/**************************************************************************/
/*  shader_expression.h                                                   */

#pragma once

#include "core/math/expression.h"

/// Evaluates the condition of an `#if` or `#elif` line after macros are expanded.
class ShaderExpression : public Expression {
	ORBLIT_CLASS(ShaderExpression, Expression);

public:
	ShaderExpression();
};
