/**************************************************************************/
/*  variant_op.cpp                                                        */

#include "variant_op.h"

namespace {

// Every (operator, left type, right type) triple owns one slot. The four
// fields of a slot sit next to each other, so a lookup reads one small block
// of memory instead of four separate tables.
using EvaluateFunction = void (*)(const Variant &in_left_arg, const Variant &in_right_arg, Variant *out_ret, bool &out_valid);

struct OperatorSlot {
	EvaluateFunction evaluate;
	Variant::ValidatedOperatorEvaluator validated_evaluate;
	Variant::PTROperatorEvaluator ptr_evaluate;
	Variant::Type return_type;
};

OperatorSlot operator_slots[Variant::OP_MAX][Variant::VARIANT_MAX][Variant::VARIANT_MAX];

template <typename Evaluator>
void bind_operator(Variant::Operator in_op, Variant::Type in_left_type, Variant::Type in_right_type) {
	operator_slots[in_op][in_left_type][in_right_type] = {
		Evaluator::evaluate,
		Evaluator::validated_evaluate,
		Evaluator::ptr_evaluate,
		Evaluator::get_return_type(),
	};
}

// The Variant type that holds a C++ type. Void stands for nil and Object for
// any object pointer, because neither has a type info entry of its own.
template <typename T>
constexpr Variant::Type type_of() {
	return GetTypeInfo<T>::VARIANT_TYPE;
}

template <>
constexpr Variant::Type type_of<void>() {
	return Variant::NIL;
}

template <>
constexpr Variant::Type type_of<Object>() {
	return Variant::OBJECT;
}

template <typename... Ts>
struct TypeList {};

// Every type that compares and prints as a plain value: all of them except
// nil, bool, the numbers, the strings and Object.
using ValueTypes = TypeList<Vector2, Vector2i, Rect2, Rect2i, Vector3, Vector3i, Transform2D, Vector4, Vector4i, Plane, Quaternion, AABB, Basis, Transform3D, Projection, Color, EntityPath, RID, Callable, Signal, Dictionary, Array, PackedByteArray, PackedInt32Array, PackedInt64Array, PackedFloat32Array, PackedFloat64Array, PackedStringArray, PackedVector2Array, PackedVector3Array, PackedColorArray, PackedVector4Array>;

// Types that make sense as a dictionary key or an array element, besides the
// value types above.
using KeyTypes = TypeList<bool, int64_t, double, String, StringName>;

using AdditiveTypes = TypeList<Vector2, Vector2i, Vector3, Vector3i, Vector4, Vector4i, Quaternion, Color>;
using ScalableTypes = TypeList<Quaternion, Color, Transform2D, Transform3D, Basis>;
using SignedTypes = TypeList<int64_t, double, Vector2, Vector2i, Vector3, Vector3i, Vector4, Vector4i, Quaternion, Plane, Color>;
using OrderedTypes = TypeList<bool, String, StringName, Vector2, Vector2i, Vector3, Vector3i, Vector4, Vector4i, RID, Array>;
using NumericPackedTypes = TypeList<PackedByteArray, PackedInt32Array, PackedInt64Array, PackedFloat32Array, PackedFloat64Array>;

template <template <typename, typename, typename> class Evaluator>
void bind_numeric_arithmetic(Variant::Operator in_op) {
	bind_operator<Evaluator<int64_t, int64_t, int64_t>>(in_op, Variant::INT, Variant::INT);
	bind_operator<Evaluator<double, int64_t, double>>(in_op, Variant::INT, Variant::FLOAT);
	bind_operator<Evaluator<double, double, int64_t>>(in_op, Variant::FLOAT, Variant::INT);
	bind_operator<Evaluator<double, double, double>>(in_op, Variant::FLOAT, Variant::FLOAT);
}

// T op T gives T.
template <template <typename, typename, typename> class Evaluator, typename... Ts>
void bind_closed(Variant::Operator in_op, TypeList<Ts...>) {
	(bind_operator<Evaluator<Ts, Ts, Ts>>(in_op, type_of<Ts>(), type_of<Ts>()), ...);
}

// T op int gives T, and T op float gives T.
template <template <typename, typename, typename> class Evaluator, typename... Ts>
void bind_scaled_by_int(Variant::Operator in_op, TypeList<Ts...>) {
	(bind_operator<Evaluator<Ts, Ts, int64_t>>(in_op, type_of<Ts>(), Variant::INT), ...);
}

template <template <typename, typename, typename> class Evaluator, typename... Ts>
void bind_scaled_by_float(Variant::Operator in_op, TypeList<Ts...>) {
	(bind_operator<Evaluator<Ts, Ts, double>>(in_op, type_of<Ts>(), Variant::FLOAT), ...);
}

template <typename... Ts>
void bind_scalar_times_value(TypeList<Ts...>) {
	(bind_operator<OperatorEvaluatorMul<Ts, int64_t, Ts>>(Variant::OP_MULTIPLY, Variant::INT, type_of<Ts>()), ...);
	(bind_operator<OperatorEvaluatorMul<Ts, double, Ts>>(Variant::OP_MULTIPLY, Variant::FLOAT, type_of<Ts>()), ...);
}

// An integer vector converts to its float twin before it meets a float.
Vector2 widen(const Vector2i &in_vector) {
	return Vector2(in_vector.x, in_vector.y);
}

Vector3 widen(const Vector3i &in_vector) {
	return Vector3(in_vector.x, in_vector.y, in_vector.z);
}

Vector4 widen(const Vector4i &in_vector) {
	return Vector4(in_vector.x, in_vector.y, in_vector.z, in_vector.w);
}

template <typename R, typename V>
class IntVectorTimesFloat : public CommonEvaluate<IntVectorTimesFloat<R, V>> {
public:
	static void validated_evaluate(const Variant *in_left_arg, const Variant *in_right_arg, Variant *out_ret) {
		VariantInternalAccessor<R>::get(out_ret) = widen(VariantInternalAccessor<V>::get(in_left_arg)) * VariantInternalAccessor<double>::get(in_right_arg);
	}
	static void ptr_evaluate(const void *in_left_arg, const void *in_right_arg, void *out_ret) {
		PtrToArg<R>::encode(widen(PtrToArg<V>::convert(in_left_arg)) * PtrToArg<double>::convert(in_right_arg), out_ret);
	}
	using ReturnType = R;
};

template <typename R, typename V>
class FloatTimesIntVector : public CommonEvaluate<FloatTimesIntVector<R, V>> {
public:
	static void validated_evaluate(const Variant *in_left_arg, const Variant *in_right_arg, Variant *out_ret) {
		VariantInternalAccessor<R>::get(out_ret) = widen(VariantInternalAccessor<V>::get(in_right_arg)) * VariantInternalAccessor<double>::get(in_left_arg);
	}
	static void ptr_evaluate(const void *in_left_arg, const void *in_right_arg, void *out_ret) {
		PtrToArg<R>::encode(widen(PtrToArg<V>::convert(in_right_arg)) * PtrToArg<double>::convert(in_left_arg), out_ret);
	}
	using ReturnType = R;
};

// Dividing by a float zero is reported as invalid, as for integer division,
// so the divisor is checked before the vector is widened.
template <typename R, typename V>
class IntVectorOverFloat {
public:
	static void evaluate(const Variant &in_left_arg, const Variant &in_right_arg, Variant *out_ret, bool &out_valid) {
		const double divisor = VariantInternalAccessor<double>::get(&in_right_arg);
		if (unlikely(divisor == 0)) {
			out_valid = false;
			*out_ret = "Division by zero error";
			return;
		}
		*out_ret = widen(VariantInternalAccessor<V>::get(&in_left_arg)) / divisor;
		out_valid = true;
	}
	static void validated_evaluate(const Variant *in_left_arg, const Variant *in_right_arg, Variant *out_ret) {
		VariantInternalAccessor<R>::get(out_ret) = widen(VariantInternalAccessor<V>::get(in_left_arg)) / VariantInternalAccessor<double>::get(in_right_arg);
	}
	static void ptr_evaluate(const void *in_left_arg, const void *in_right_arg, void *out_ret) {
		PtrToArg<R>::encode(widen(PtrToArg<V>::convert(in_left_arg)) / PtrToArg<double>::convert(in_right_arg), out_ret);
	}
	static Variant::Type get_return_type() { return type_of<R>(); }
};

// F is a float vector and I its integer twin. The products of an integer
// vector with a float widen to F, so the fraction survives.
template <typename F, typename I>
void bind_vector_products() {
	const Variant::Operator op = Variant::OP_MULTIPLY;
	bind_operator<OperatorEvaluatorMul<F, F, F>>(op, type_of<F>(), type_of<F>());
	bind_operator<OperatorEvaluatorMul<F, F, int64_t>>(op, type_of<F>(), Variant::INT);
	bind_operator<OperatorEvaluatorMul<F, F, double>>(op, type_of<F>(), Variant::FLOAT);
	bind_operator<OperatorEvaluatorMul<F, int64_t, F>>(op, Variant::INT, type_of<F>());
	bind_operator<OperatorEvaluatorMul<F, double, F>>(op, Variant::FLOAT, type_of<F>());
	bind_operator<OperatorEvaluatorMul<I, I, I>>(op, type_of<I>(), type_of<I>());
	bind_operator<OperatorEvaluatorMul<I, I, int64_t>>(op, type_of<I>(), Variant::INT);
	bind_operator<OperatorEvaluatorMul<I, int64_t, I>>(op, Variant::INT, type_of<I>());
	bind_operator<IntVectorTimesFloat<F, I>>(op, type_of<I>(), Variant::FLOAT);
	bind_operator<FloatTimesIntVector<F, I>>(op, Variant::FLOAT, type_of<I>());
}

// Integer vectors divide through the checked evaluators, so a zero divisor
// is an invalid result and never a crash.
template <typename F, typename I>
void bind_vector_quotients() {
	const Variant::Operator op = Variant::OP_DIVIDE;
	bind_operator<OperatorEvaluatorDiv<F, F, F>>(op, type_of<F>(), type_of<F>());
	bind_operator<OperatorEvaluatorDiv<F, F, double>>(op, type_of<F>(), Variant::FLOAT);
	bind_operator<OperatorEvaluatorDiv<F, F, int64_t>>(op, type_of<F>(), Variant::INT);
	bind_operator<OperatorEvaluatorDivNZ<I, I, I>>(op, type_of<I>(), type_of<I>());
	bind_operator<OperatorEvaluatorDivNZ<I, I, int64_t>>(op, type_of<I>(), Variant::INT);
	bind_operator<IntVectorOverFloat<F, I>>(op, type_of<I>(), Variant::FLOAT);
}

// A transform moves a point set, and the same pair in the other order applies
// the inverse.
template <typename Transform, typename... Points>
void bind_transform_pairs() {
	(bind_operator<OperatorEvaluatorXForm<Points, Transform, Points>>(Variant::OP_MULTIPLY, type_of<Transform>(), type_of<Points>()), ...);
	(bind_operator<OperatorEvaluatorXFormInv<Points, Points, Transform>>(Variant::OP_MULTIPLY, type_of<Points>(), type_of<Transform>()), ...);
}

template <template <typename, typename> class Evaluator, typename... Ts>
void bind_same_type(Variant::Operator in_op, TypeList<Ts...>) {
	(bind_operator<Evaluator<Ts, Ts>>(in_op, type_of<Ts>(), type_of<Ts>()), ...);
}

// Ints and floats compare with each other in all four combinations.
template <template <typename, typename> class Evaluator>
void bind_numeric_pairs(Variant::Operator in_op) {
	bind_operator<Evaluator<int64_t, int64_t>>(in_op, Variant::INT, Variant::INT);
	bind_operator<Evaluator<int64_t, double>>(in_op, Variant::INT, Variant::FLOAT);
	bind_operator<Evaluator<double, int64_t>>(in_op, Variant::FLOAT, Variant::INT);
	bind_operator<Evaluator<double, double>>(in_op, Variant::FLOAT, Variant::FLOAT);
}

// String and StringName mix freely in all four combinations.
template <template <typename, typename> class Evaluator>
void bind_string_pairs(Variant::Operator in_op) {
	bind_operator<Evaluator<String, String>>(in_op, Variant::STRING, Variant::STRING);
	bind_operator<Evaluator<String, StringName>>(in_op, Variant::STRING, Variant::STRING_NAME);
	bind_operator<Evaluator<StringName, String>>(in_op, Variant::STRING_NAME, Variant::STRING);
	bind_operator<Evaluator<StringName, StringName>>(in_op, Variant::STRING_NAME, Variant::STRING_NAME);
}

// Binds a constant answer for nil against every type but Object, in both
// orders. Objects answer through their own evaluators, because a freed object
// counts as nil.
template <typename Constant>
void bind_against_nil(Variant::Operator in_op) {
	for (int type = Variant::NIL + 1; type < Variant::VARIANT_MAX; type++) {
		if (type == Variant::OBJECT) {
			continue;
		}
		bind_operator<Constant>(in_op, Variant::Type(type), Variant::NIL);
		bind_operator<Constant>(in_op, Variant::NIL, Variant::Type(type));
	}
}

// Binds Evaluator<T> for each listed left type, against one fixed right type.
template <template <typename> class Evaluator, typename... Ts>
void bind_per_left_type(Variant::Operator in_op, Variant::Type in_right_type, TypeList<Ts...>) {
	(bind_operator<Evaluator<Ts>>(in_op, type_of<Ts>(), in_right_type), ...);
}

template <typename Element, typename Packed>
void bind_append() {
	bind_operator<OperatorEvaluatorAppendArray<Element>>(Variant::OP_ADD, type_of<Packed>(), type_of<Packed>());
}

template <typename Element, typename Packed>
void bind_find_in_packed() {
	bind_operator<OperatorEvaluatorInArrayFind<Element, Packed>>(Variant::OP_IN, type_of<Element>(), type_of<Packed>());
}

// A number can be searched for in any packed numeric array, as an int or as a
// float.
template <typename... Packed>
void bind_number_search(TypeList<Packed...>) {
	(bind_find_in_packed<int64_t, Packed>(), ...);
	(bind_find_in_packed<double, Packed>(), ...);
}

template <typename... Ts>
void bind_formats(TypeList<Ts...>) {
	(bind_operator<OperatorEvaluatorStringFormat<String, Ts>>(Variant::OP_MODULE, Variant::STRING, type_of<Ts>()), ...);
	(bind_operator<OperatorEvaluatorStringFormat<StringName, Ts>>(Variant::OP_MODULE, Variant::STRING_NAME, type_of<Ts>()), ...);
}

template <typename Combine, typename Left, typename... Rights>
void bind_logic_row(Variant::Operator in_op) {
	(bind_operator<OperatorEvaluatorLogic<Combine, Left, Rights>>(in_op, Left::variant_type, Rights::variant_type), ...);
}

// Every pairing of nil, bool, int, float and object is defined except nil
// against nil, which the caller decides.
template <typename Combine>
void bind_logic_operator(Variant::Operator in_op) {
	bind_logic_row<Combine, NilTruth, BoolTruth, IntTruth, FloatTruth, ObjectTruth>(in_op);
	bind_logic_row<Combine, BoolTruth, NilTruth, BoolTruth, IntTruth, FloatTruth, ObjectTruth>(in_op);
	bind_logic_row<Combine, IntTruth, NilTruth, BoolTruth, IntTruth, FloatTruth, ObjectTruth>(in_op);
	bind_logic_row<Combine, FloatTruth, NilTruth, BoolTruth, IntTruth, FloatTruth, ObjectTruth>(in_op);
	bind_logic_row<Combine, ObjectTruth, NilTruth, BoolTruth, IntTruth, FloatTruth, ObjectTruth>(in_op);
}

template <typename T>
using Negation = OperatorEvaluatorNeg<T, T>;

template <typename T>
using Positive = OperatorEvaluatorPos<T, T>;

template <typename T>
using FoundInArray = OperatorEvaluatorInArrayFind<T, Array>;

void bind_addition() {
	const Variant::Operator op = Variant::OP_ADD;
	bind_numeric_arithmetic<OperatorEvaluatorAdd>(op);
	bind_string_pairs<OperatorEvaluatorStringConcat>(op);
	bind_closed<OperatorEvaluatorAdd>(op, AdditiveTypes{});
	bind_operator<OperatorEvaluatorAddArray>(op, Variant::ARRAY, Variant::ARRAY);
	bind_append<uint8_t, PackedByteArray>();
	bind_append<int32_t, PackedInt32Array>();
	bind_append<int64_t, PackedInt64Array>();
	bind_append<float, PackedFloat32Array>();
	bind_append<double, PackedFloat64Array>();
	bind_append<String, PackedStringArray>();
	bind_append<Vector2, PackedVector2Array>();
	bind_append<Vector3, PackedVector3Array>();
	bind_append<Color, PackedColorArray>();
	bind_append<Vector4, PackedVector4Array>();
}

void bind_subtraction() {
	bind_numeric_arithmetic<OperatorEvaluatorSub>(Variant::OP_SUBTRACT);
	bind_closed<OperatorEvaluatorSub>(Variant::OP_SUBTRACT, AdditiveTypes{});
}

void bind_multiplication() {
	const Variant::Operator op = Variant::OP_MULTIPLY;
	bind_numeric_arithmetic<OperatorEvaluatorMul>(op);
	bind_vector_products<Vector2, Vector2i>();
	bind_vector_products<Vector3, Vector3i>();
	bind_vector_products<Vector4, Vector4i>();
	bind_closed<OperatorEvaluatorMul>(op, ScalableTypes{});
	bind_closed<OperatorEvaluatorMul>(op, TypeList<Projection>{});
	bind_scaled_by_int<OperatorEvaluatorMul>(op, ScalableTypes{});
	bind_scaled_by_float<OperatorEvaluatorMul>(op, ScalableTypes{});
	bind_scalar_times_value(TypeList<Quaternion, Color>{});
	bind_transform_pairs<Transform2D, Vector2, Rect2, PackedVector2Array>();
	bind_transform_pairs<Transform3D, Vector3, AABB, Plane, PackedVector3Array>();
	bind_transform_pairs<Projection, Vector4>();
	bind_transform_pairs<Basis, Vector3>();
	bind_transform_pairs<Quaternion, Vector3>();
}

void bind_division() {
	const Variant::Operator op = Variant::OP_DIVIDE;
	bind_operator<OperatorEvaluatorDivNZ<int64_t, int64_t, int64_t>>(op, Variant::INT, Variant::INT);
	bind_operator<OperatorEvaluatorDiv<double, double, int64_t>>(op, Variant::FLOAT, Variant::INT);
	bind_operator<OperatorEvaluatorDiv<double, int64_t, double>>(op, Variant::INT, Variant::FLOAT);
	bind_operator<OperatorEvaluatorDiv<double, double, double>>(op, Variant::FLOAT, Variant::FLOAT);
	bind_vector_quotients<Vector2, Vector2i>();
	bind_vector_quotients<Vector3, Vector3i>();
	bind_vector_quotients<Vector4, Vector4i>();
	bind_closed<OperatorEvaluatorDiv>(op, TypeList<Color>{});
	bind_scaled_by_int<OperatorEvaluatorDiv>(op, ScalableTypes{});
	bind_scaled_by_float<OperatorEvaluatorDiv>(op, ScalableTypes{});
}

// The modulo operator also formats text: a string on the left takes any value
// on the right as its arguments.
void bind_modulo() {
	const Variant::Operator op = Variant::OP_MODULE;
	bind_closed<OperatorEvaluatorModNZ>(op, TypeList<int64_t, Vector2i, Vector3i, Vector4i>{});
	bind_scaled_by_int<OperatorEvaluatorModNZ>(op, TypeList<Vector2i, Vector3i, Vector4i>{});
	bind_formats(TypeList<void, bool, int64_t, double, String, StringName, Object>{});
	bind_formats(ValueTypes{});
}

void bind_integer_operators() {
	bind_numeric_arithmetic<OperatorEvaluatorPow>(Variant::OP_POWER);
	bind_operator<OperatorEvaluatorShiftLeft<int64_t, int64_t, int64_t>>(Variant::OP_SHIFT_LEFT, Variant::INT, Variant::INT);
	bind_operator<OperatorEvaluatorShiftRight<int64_t, int64_t, int64_t>>(Variant::OP_SHIFT_RIGHT, Variant::INT, Variant::INT);
	bind_operator<OperatorEvaluatorBitOr<int64_t, int64_t, int64_t>>(Variant::OP_BIT_OR, Variant::INT, Variant::INT);
	bind_operator<OperatorEvaluatorBitAnd<int64_t, int64_t, int64_t>>(Variant::OP_BIT_AND, Variant::INT, Variant::INT);
	bind_operator<OperatorEvaluatorBitXor<int64_t, int64_t, int64_t>>(Variant::OP_BIT_XOR, Variant::INT, Variant::INT);
	bind_operator<OperatorEvaluatorBitNeg<int64_t, int64_t>>(Variant::OP_BIT_NEGATE, Variant::INT, Variant::NIL);
}

void bind_signs() {
	bind_per_left_type<Negation>(Variant::OP_NEGATE, Variant::NIL, SignedTypes{});
	bind_per_left_type<Positive>(Variant::OP_POSITIVE, Variant::NIL, SignedTypes{});
}

void bind_equal() {
	const Variant::Operator op = Variant::OP_EQUAL;
	bind_operator<OperatorEvaluatorAlwaysTrue>(op, Variant::NIL, Variant::NIL);
	bind_against_nil<OperatorEvaluatorAlwaysFalse>(op);
	bind_operator<OperatorEvaluatorEqualObject>(op, Variant::OBJECT, Variant::OBJECT);
	bind_operator<OperatorEvaluatorEqualObjectNil>(op, Variant::OBJECT, Variant::NIL);
	bind_operator<OperatorEvaluatorEqualNilObject>(op, Variant::NIL, Variant::OBJECT);
	bind_numeric_pairs<OperatorEvaluatorEqual>(op);
	bind_string_pairs<OperatorEvaluatorEqual>(op);
	bind_same_type<OperatorEvaluatorEqual>(op, TypeList<bool>{});
	bind_same_type<OperatorEvaluatorEqual>(op, ValueTypes{});
}

void bind_not_equal() {
	const Variant::Operator op = Variant::OP_NOT_EQUAL;
	bind_operator<OperatorEvaluatorAlwaysFalse>(op, Variant::NIL, Variant::NIL);
	bind_against_nil<OperatorEvaluatorAlwaysTrue>(op);
	bind_operator<OperatorEvaluatorNotEqualObject>(op, Variant::OBJECT, Variant::OBJECT);
	bind_operator<OperatorEvaluatorNotEqualObjectNil>(op, Variant::OBJECT, Variant::NIL);
	bind_operator<OperatorEvaluatorNotEqualNilObject>(op, Variant::NIL, Variant::OBJECT);
	bind_numeric_pairs<OperatorEvaluatorNotEqual>(op);
	bind_string_pairs<OperatorEvaluatorNotEqual>(op);
	bind_same_type<OperatorEvaluatorNotEqual>(op, TypeList<bool>{});
	bind_same_type<OperatorEvaluatorNotEqual>(op, ValueTypes{});
}

template <template <typename, typename> class Compare>
void bind_ordering(Variant::Operator in_op) {
	bind_numeric_pairs<Compare>(in_op);
	bind_same_type<Compare>(in_op, OrderedTypes{});
}

// Two nils make a false "or", and no other nil pairing is defined for "and" or
// "xor".
void bind_logic() {
	bind_operator<OperatorEvaluatorAlwaysFalse>(Variant::OP_OR, Variant::NIL, Variant::NIL);
	bind_logic_operator<LogicOr>(Variant::OP_OR);
	bind_logic_operator<LogicAnd>(Variant::OP_AND);
	bind_logic_operator<LogicXor>(Variant::OP_XOR);
}

void bind_not() {
	const Variant::Operator op = Variant::OP_NOT;
	bind_operator<OperatorEvaluatorAlwaysTrue>(op, Variant::NIL, Variant::NIL);
	bind_operator<OperatorEvaluatorNotBool>(op, Variant::BOOL, Variant::NIL);
	bind_operator<OperatorEvaluatorNotInt>(op, Variant::INT, Variant::NIL);
	bind_operator<OperatorEvaluatorNotFloat>(op, Variant::FLOAT, Variant::NIL);
	bind_operator<OperatorEvaluatorNotObject>(op, Variant::OBJECT, Variant::NIL);
	bind_per_left_type<OperatorEvaluatorNot>(op, Variant::NIL, TypeList<String, StringName>{});
	bind_per_left_type<OperatorEvaluatorNot>(op, Variant::NIL, ValueTypes{});
}

// "in" asks whether the left value is a key of a dictionary, an element of an
// array, a substring, or the name of a property.
void bind_membership() {
	const Variant::Operator op = Variant::OP_IN;
	bind_string_pairs<OperatorEvaluatorInStringFind>(op);
	bind_operator<OperatorEvaluatorInDictionaryHasNil>(op, Variant::NIL, Variant::DICTIONARY);
	bind_operator<OperatorEvaluatorInDictionaryHasObject>(op, Variant::OBJECT, Variant::DICTIONARY);
	bind_per_left_type<OperatorEvaluatorInDictionaryHas>(op, Variant::DICTIONARY, KeyTypes{});
	bind_per_left_type<OperatorEvaluatorInDictionaryHas>(op, Variant::DICTIONARY, ValueTypes{});
	bind_operator<OperatorEvaluatorInArrayFindNil>(op, Variant::NIL, Variant::ARRAY);
	bind_operator<OperatorEvaluatorInArrayFindObject>(op, Variant::OBJECT, Variant::ARRAY);
	bind_per_left_type<FoundInArray>(op, Variant::ARRAY, KeyTypes{});
	bind_per_left_type<FoundInArray>(op, Variant::ARRAY, ValueTypes{});
	bind_number_search(NumericPackedTypes{});
	bind_find_in_packed<String, PackedStringArray>();
	bind_find_in_packed<StringName, PackedStringArray>();
	bind_find_in_packed<Vector2, PackedVector2Array>();
	bind_find_in_packed<Vector3, PackedVector3Array>();
	bind_find_in_packed<Color, PackedColorArray>();
	bind_find_in_packed<Vector4, PackedVector4Array>();
	bind_operator<OperatorEvaluatorObjectHasPropertyString>(op, Variant::STRING, Variant::OBJECT);
	bind_operator<OperatorEvaluatorObjectHasPropertyStringName>(op, Variant::STRING_NAME, Variant::OBJECT);
}

// Returns null, with an error, when an index is out of range. A slot without
// an evaluator is a valid answer: that pair of types has no such operator.
const OperatorSlot *find_slot(Variant::Operator in_op, Variant::Type in_left_type, Variant::Type in_right_type) {
	RETURN_VALUE_IF_BAD_INDEX(in_op, Variant::OP_MAX, nullptr);
	RETURN_VALUE_IF_BAD_INDEX(in_left_type, Variant::VARIANT_MAX, nullptr);
	RETURN_VALUE_IF_BAD_INDEX(in_right_type, Variant::VARIANT_MAX, nullptr);
	return &operator_slots[in_op][in_left_type][in_right_type];
}

} // namespace

void Variant::_register_variant_operators() {
	memset(operator_slots, 0, sizeof(operator_slots));

	bind_addition();
	bind_subtraction();
	bind_multiplication();
	bind_division();
	bind_modulo();
	bind_integer_operators();
	bind_signs();
	bind_equal();
	bind_not_equal();
	bind_ordering<OperatorEvaluatorLess>(OP_LESS);
	bind_ordering<OperatorEvaluatorLessEqual>(OP_LESS_EQUAL);
	bind_ordering<OperatorEvaluatorGreater>(OP_GREATER);
	bind_ordering<OperatorEvaluatorGreaterEqual>(OP_GREATER_EQUAL);
	bind_logic();
	bind_not();
	bind_membership();
}

void Variant::_unregister_variant_operators() {
}

void Variant::evaluate(const Operator &in_op, const Variant &in_a_arg,
		const Variant &in_b_arg, Variant &out_ret, bool &out_valid) {
	const OperatorSlot *slot = find_slot(in_op, in_a_arg.get_type(), in_b_arg.get_type());
	if (slot == nullptr) {
		return;
	}
	if (unlikely(slot->evaluate == nullptr)) {
		out_valid = false;
		out_ret = Variant();
		return;
	}
	slot->evaluate(in_a_arg, in_b_arg, &out_ret, out_valid);
}

Variant::Type Variant::get_operator_return_type(Operator in_operator, Type in_type_a, Type in_type_b) {
	const OperatorSlot *slot = find_slot(in_operator, in_type_a, in_type_b);
	return slot ? slot->return_type : Variant::NIL;
}

Variant::ValidatedOperatorEvaluator Variant::get_validated_operator_evaluator(Operator in_operator, Type in_type_a, Type in_type_b) {
	const OperatorSlot *slot = find_slot(in_operator, in_type_a, in_type_b);
	return slot ? slot->validated_evaluate : nullptr;
}

Variant::PTROperatorEvaluator Variant::get_ptr_operator_evaluator(Operator in_operator, Type in_type_a, Type in_type_b) {
	const OperatorSlot *slot = find_slot(in_operator, in_type_a, in_type_b);
	return slot ? slot->ptr_evaluate : nullptr;
}

String Variant::get_operator_name(Operator in_op) {
	RETURN_VALUE_IF_BAD_INDEX(in_op, OP_MAX, "");
	switch (in_op) {
		case OP_EQUAL:
			return "==";
		case OP_NOT_EQUAL:
			return "!=";
		case OP_LESS:
			return "<";
		case OP_LESS_EQUAL:
			return "<=";
		case OP_GREATER:
			return ">";
		case OP_GREATER_EQUAL:
			return ">=";
		case OP_ADD:
			return "+";
		case OP_SUBTRACT:
			return "-";
		case OP_MULTIPLY:
			return "*";
		case OP_DIVIDE:
			return "/";
		case OP_NEGATE:
			return "unary-";
		case OP_POSITIVE:
			return "unary+";
		case OP_MODULE:
			return "%";
		case OP_POWER:
			return "**";
		case OP_SHIFT_LEFT:
			return "<<";
		case OP_SHIFT_RIGHT:
			return ">>";
		case OP_BIT_AND:
			return "&";
		case OP_BIT_OR:
			return "|";
		case OP_BIT_XOR:
			return "^";
		case OP_BIT_NEGATE:
			return "~";
		case OP_AND:
			return "and";
		case OP_OR:
			return "or";
		case OP_XOR:
			return "xor";
		case OP_NOT:
			return "not";
		case OP_IN:
			return "in";
		case OP_MAX:
			break;
	}
	return "";
}

Variant::operator bool() const {
	return booleanize();
}

// A value is false when it is uninitialized or empty, which is the zero state
// of its type.
bool Variant::booleanize() const {
	return !is_zero();
}

bool Variant::in(const Variant &in_index, bool *out_valid) const {
	bool valid = false;
	Variant result;
	evaluate(OP_IN, in_index, *this, result, valid);
	if (out_valid) {
		*out_valid = valid;
	}
	if (!valid) {
		return false;
	}
	RETURN_VALUE_IF(result.type != BOOL, false);
	return VariantInternalAccessor<bool>::get(&result);
}
