/**************************************************************************/
/*  test_shader_preprocessor.cpp                                          */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_shader_preprocessor)

#include "systems/rendering/shader_preprocessor.h"

namespace TestShaderPreprocessor {

bool is_word_char(char32_t in_char) {
	return (in_char >= 'a' && in_char <= 'z') || (in_char >= 'A' && in_char <= 'Z') || (in_char >= '0' && in_char <= '9') || in_char == '_';
}

bool is_operator_char(char32_t in_char) {
	return String("*+-/<=>").find_char(in_char) >= 0;
}

// Two neighbors of the same kind read as one token when they touch, so a space between them is not layout.
bool needs_gap(char32_t in_left, char32_t in_right) {
	return (is_word_char(in_left) && is_word_char(in_right)) || (is_operator_char(in_left) && is_operator_char(in_right));
}

String squeeze_line(const String &in_line) {
	String squeezed;
	bool gap_seen = false;
	for (int i = 0; i < in_line.length(); i++) {
		const char32_t current = in_line[i];
		if (current == ' ' || current == '\t') {
			gap_seen = true;
			continue;
		}
		if (gap_seen && !squeezed.is_empty() && needs_gap(squeezed[squeezed.length() - 1], current)) {
			squeezed += ' ';
		}
		gap_seen = false;
		squeezed += current;
	}
	return squeezed;
}

// The preprocessor re-indents lines and pads the text it substitutes. Comparing after this
// step tests what the shader says and not how it is laid out.
String squeeze(const String &in_code) {
	Vector<String> kept;
	for (const String &line : in_code.split("\n")) {
		const String squeezed = squeeze_line(line);
		if (!squeezed.is_empty()) {
			kept.push_back(squeezed);
		}
	}
	return String("\n").join(kept);
}

Error run_preprocessor(const char *in_source, String &out_result) {
	ShaderPreprocessor preprocessor;
	return preprocessor.preprocess(String(in_source), String("test.oshader"), out_result);
}

struct Expansion {
	const char *label;
	const char *source;
	const char *expected;
};

void expect_expansions(std::initializer_list<Expansion> in_rows) {
	for (const Expansion &row : in_rows) {
		INFO(row.label);
		String result;
		CHECK_MESSAGE(run_preprocessor(row.source, result) == Error::OK, vformat("'%s' should preprocess.", row.label));
		CHECK_EQ(squeeze(result), squeeze(String(row.expected)));
	}
}

void expect_failures(std::initializer_list<const char *> in_sources) {
	for (const char *source : in_sources) {
		String result;
		CHECK_MESSAGE(run_preprocessor(source, result) != Error::OK, vformat("'%s' should be rejected.", source));
	}
}

TEST_CASE("[ShaderPreprocessor] Object-like macros expand through each other") {
	expect_expansions({
			{ "A macro whose body names another macro",
					R"shader(
#define SCALE 2.5 // a trailing comment is not part of the body
#define BLEND mix
#define ALIAS SCALE

#define TINT_FN \
  vec3 tinted(vec3 c) {\
    return c * 0.5;\
  }

TINT_FN

fragment() {
  EMISSION = vec3(SCALE);
  float k = BLEND(0., ALIAS, SCALE);
  #undef SCALE
  float SCALE = k;
  k = -ALIAS;
}
)shader",
					R"shader(
vec3 tinted(vec3 c) { return c * 0.5; }

fragment() {
  EMISSION = vec3( 2.5 );
  float k = mix(0., 2.5 , 2.5 );
  float SCALE = k;
  k = -SCALE;
}
)shader" },
	});
}

TEST_CASE("[ShaderPreprocessor] Substituted text does not merge with its neighbors") {
	const char *prelude = "#define NEG -4\n#define ID(s) s\n";
	struct Statement {
		const char *source;
		const char *expected;
	};
	const Statement statements[] = {
		{ "a = 3.0-NEG;", "a = 3.0 - -4;" },
		{ "a = NEG-NEG;", "a = -4 - -4;" },
		{ "a = -ID(-1);", "a = - -1;" },
		{ "a = ID(-1)-ID(-1);", "a = -1 - -1;" },
	};
	for (const Statement &statement : statements) {
		INFO(statement.source);
		String result;
		const String source = String(prelude) + statement.source + "\n";
		CHECK(run_preprocessor(source.utf8().get_data(), result) == Error::OK);
		CHECK_EQ(squeeze(result), squeeze(statement.expected));
	}
}

TEST_CASE("[ShaderPreprocessor] Parameters shadow macros of the same name") {
	expect_expansions({
			{ "A parameter named like a later macro",
					R"shader(
const float GAIN = 2.0;
#define HALVE(GAIN) GAIN*0.5
#define GAIN 1.5
#define PAIR PICK(GAIN, FLIP)
#define PICK min
#define SWAPPED(GAIN, PAIR) PICK(HALVE(PAIR), TRIPLE(GAIN))
#define FLIP -GAIN
#define TRIPLE(GAIN) GAIN*3.

fragment() {
  float a = PAIR;
  float b = SWAPPED(4., 6.0);
}
)shader",
					R"shader(
const float GAIN = 2.0;
fragment() {
  float a = min(1.5, - 1.5);
  float b = min(6.0*0.5 , 4.*3.);
}
)shader" },
	});
}

TEST_CASE("[ShaderPreprocessor] Pasting with ##") {
	expect_expansions({
			{ "Parameter on the right", "#define SLOT(n) reg ## n\nfloat SLOT(0) = 1.;", "float reg0 = 1.;" },
			{ "Parameter on the left", "#define SLOT(n) n ## _reg\nfloat SLOT(a) = 1.;", "float a_reg = 1.;" },
			{ "Parameters on both sides", "#define PAIR(a, b) a ## _ ## b\nfloat PAIR(left, right) = 1.;", "float left_right = 1.;" },
			{ "No spaces around the operator", "#define SLOT(n) reg##n\nfloat SLOT(3) = 1.;", "float reg3 = 1.;" },
			{ "Every use pastes again", "#define SLOT(n) reg ## n\nfloat SLOT(1) = SLOT(2);", "float reg1 = reg2;" },
			{ "A word macro left of the operator is not expanded", "#define base 1\n#define NAME(x) base ## x\nfloat NAME(a) = 1.;", "float basea = 1.;" },
			{ "A macro argument pasted onto a word", "#define tag 2\n#define NAME(x) pre ## x\nfloat NAME(tag) = 1.;", "float pretag = 1.;" },
			{ "Digits and a point make a number", "#define PI 3 ## . ## 14 ## 16\nfloat v = PI;", "float v = 3.1416;" },
			{ "An operator joined with an equals sign", "#define WITH(x) x ## =\nv WITH(*) 2.;", "v *= 2.;" },
			{ "A comparison joined from two equals signs", "#define WITH(x) x ## =\nbool ok = (a WITH(=) b);", "bool ok = (a == b);" },
			{ "A keyword built from pieces", "#define MAKE(x) fl ## oat m = 2 ## x ## .5 ## x\nMAKE(7);", "float m = 27.57;" },
			{ "A comment may mention the operator", "#define K 1 // pastes ## nothing\nfloat v = K;", "float v = 1;" },
	});
}

TEST_CASE("[ShaderPreprocessor] Macro operands of ## expand before they are pasted") {
	// A C preprocessor pastes the operands as written. This one expands them first.
	const char *source = R"shader(
vec2 X = vec2(0);
#define X 1
#define y 2
#define JOIN(x, y) x##.##y
#define VIA(x, y) JOIN(x, y)
JOIN(X, y) = VIA(X, y);
)shader";
	String result;
	CHECK(run_preprocessor(source, result) == Error::OK);
	CHECK_EQ(squeeze(result), squeeze("vec2 X = vec2(0);\n1.2 = 1.2;"));
}

TEST_CASE("[ShaderPreprocessor] Pasting inside nested macros") {
	expect_expansions({
			{ "A four input sorting network",
					R"shader(
#define SLOT(i) v##i
#define LATER(a, b) SLOT(a) > SLOT(b)
#define EXCHANGE(a, b) t = SLOT(b); SLOT(b) = SLOT(a); SLOT(a) = t;
#define ORDER(a, b) if(LATER(a, b)) { EXCHANGE(a, b) }
float v0 = 1.2;
float v1 = 0.34;
float v2 = 0.8;
float v3 = 2.9;
float t;
ORDER(0,2)
ORDER(1,3)
ORDER(0,1)
ORDER(2,3)
ORDER(1,2)
)shader",
					R"shader(
float v0 = 1.2;
float v1 = 0.34;
float v2 = 0.8;
float v3 = 2.9;
float t;
if(v0 > v2) { t = v2; v2 = v0; v0 = t; }
if(v1 > v3) { t = v3; v3 = v1; v1 = t; }
if(v0 > v1) { t = v1; v1 = v0; v0 = t; }
if(v2 > v3) { t = v3; v3 = v2; v2 = t; }
if(v1 > v2) { t = v2; v2 = v1; v1 = t; }
)shader" },
	});
}

TEST_CASE("[ShaderPreprocessor] A backslash at the end of a line continues it") {
	expect_expansions({
			{ "A continued body", "#define LIMIT\\\n  0.75\nfloat v = LIMIT;", "float v = 0.75;" },
			{ "A continued body keeps its tokens apart", "#define LOCAL float\\\n w = 0.75;\nLOCAL", "float w = 0.75;" },
			{ "A parenthesised body", "#define WRAP\\\n  (0.75)\nx = vec3(WRAP);", "x = vec3((0.75));" },
			{ "A call split over lines, with an empty continued line",
					"#define LOAD(N) vec4 col##N = texture( \\\ntex##N \\\n, \\\nuv \\\n\\\n )\nLOAD(1);",
					"vec4 col1 = texture( tex1 , uv  );" },
			{ "Several statements on continued lines",
					"#define PAIR(n)\\\nvoid first() { return;\\\n}\\\nvoid second() { return; }\nPAIR(1.0)",
					"void first() { return;}void second() { return; }" },
	});
}

TEST_CASE("[ShaderPreprocessor] Conditional blocks keep only the live branch") {
	expect_expansions({
			{ "ifdef of a defined name", "#define HIGH\n#ifdef HIGH\nint q = 3;\n#else\nint q = 1;\n#endif", "int q = 3;" },
			{ "ifdef of an undefined name", "#ifdef HIGH\nint q = 3;\n#else\nint q = 1;\n#endif", "int q = 1;" },
			{ "ifndef of an undefined name", "#ifndef HIGH\nint q = 3;\n#endif", "int q = 3;" },
			{ "A comparison picks a branch", "#define LEVEL 2\n#if LEVEL > 1\nint q = 3;\n#else\nint q = 1;\n#endif", "int q = 3;" },
			{ "elif runs when the first test fails", "#define LEVEL 2\n#if LEVEL > 5\nint q = 5;\n#elif LEVEL > 1\nint q = 3;\n#else\nint q = 1;\n#endif", "int q = 3;" },
			{ "An undefined name is gone after undef", "#define HIGH\n#undef HIGH\n#ifdef HIGH\nint q = 3;\n#endif\nint r = 0;", "int r = 0;" },
	});
}

TEST_CASE("[ShaderPreprocessor] Broken directives are rejected") {
	expect_failures({
			"#error stop here\n",
			"#if 1\nint q = 3;\n",
			"#endif\n",
			"#else\n",
	});
}

TEST_CASE("[ShaderPreprocessor] Runs of hash signs are handled without crashing") {
	// None of these are valid pastes or valid shader code, and what an accepted one expands to is not
	// specified. Only a run with an operand on both sides is accepted.
	struct Shape {
		const char *source;
		bool accepted;
	};
	const Shape shapes[] = {
		{ "#define X %s\nX\n", false },
		{ "#define X 1 %s 2\nX\n", true },
		{ "#define X %s 2\nX\n", false },
		{ "#define X 1 %s\nX\n", false },
	};
	for (int hashes = 3; hashes <= 5; hashes++) {
		for (const Shape &shape : shapes) {
			const String source = vformat(shape.source, String("#").repeat(hashes));
			String result;
			const Error error = run_preprocessor(source.utf8().get_data(), result);
			CHECK_MESSAGE((error == Error::OK) == shape.accepted, vformat("%d hash signs in '%s'.", hashes, shape.source));
		}
	}
}

TEST_CASE("[ShaderPreprocessor] A paste operator needs an operand on each side") {
	expect_failures({
			"#define X ##",
			"#define X 1 ##",
			"#define X ## 1",
			"#define X(y)   ##  ",
			"#define X(y) y ##  ",
			"#define X(y) ## y",
	});
}

} // namespace TestShaderPreprocessor
