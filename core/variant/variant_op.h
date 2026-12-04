/**************************************************************************/
/*  variant_op.h                                                          */

#pragma once

#include "core/math/math_funcs.h"
#include "core/variant/container_type_validate.h"
#include "core/variant/method_ptrcall.h"
#include "core/variant/type_info.h"
#include "core/variant/variant.h"
#include "core/variant/variant_internal.h"

template <typename Evaluator>
class CommonEvaluate {
public:
	static void evaluate(const Variant &in_left_arg, const Variant &in_right_arg, Variant *out_ret, bool &out_valid) {
		VariantTypeChanger<typename Evaluator::ReturnType>::change(out_ret);
		Evaluator::validated_evaluate(&in_left_arg, &in_right_arg, out_ret);
		out_valid = true;
	}
	static Variant::Type get_return_type() { return GetTypeInfo<typename Evaluator::ReturnType>::VARIANT_TYPE; }
};

template <typename R, typename A, typename B>
class OperatorEvaluatorAdd : public CommonEvaluate<OperatorEvaluatorAdd<R, A, B>> {
public:
	static inline void validated_evaluate(const Variant *in_left_arg, const Variant *in_right_arg, Variant *out_ret) {
		VariantInternalAccessor<R>::get(out_ret) = VariantInternalAccessor<A>::get(in_left_arg) + VariantInternalAccessor<B>::get(in_right_arg);
	}
	static void ptr_evaluate(const void *in_left_arg, const void *in_right_arg, void *out_ret) {
		PtrToArg<R>::encode(PtrToArg<A>::convert(in_left_arg) + PtrToArg<B>::convert(in_right_arg), out_ret);
	}
	using ReturnType = R;
};

template <typename R, typename A, typename B>
class OperatorEvaluatorSub : public CommonEvaluate<OperatorEvaluatorSub<R, A, B>> {
public:
	static inline void validated_evaluate(const Variant *in_left_arg, const Variant *in_right_arg, Variant *out_ret) {
		VariantInternalAccessor<R>::get(out_ret) = VariantInternalAccessor<A>::get(in_left_arg) - VariantInternalAccessor<B>::get(in_right_arg);
	}
	static void ptr_evaluate(const void *in_left_arg, const void *in_right_arg, void *out_ret) {
		PtrToArg<R>::encode(PtrToArg<A>::convert(in_left_arg) - PtrToArg<B>::convert(in_right_arg), out_ret);
	}
	using ReturnType = R;
};

template <typename R, typename A, typename B>
class OperatorEvaluatorMul : public CommonEvaluate<OperatorEvaluatorMul<R, A, B>> {
public:
	static inline void validated_evaluate(const Variant *in_left_arg, const Variant *in_right_arg, Variant *out_ret) {
		VariantInternalAccessor<R>::get(out_ret) = VariantInternalAccessor<A>::get(in_left_arg) * VariantInternalAccessor<B>::get(in_right_arg);
	}
	static void ptr_evaluate(const void *in_left_arg, const void *in_right_arg, void *out_ret) {
		PtrToArg<R>::encode(PtrToArg<A>::convert(in_left_arg) * PtrToArg<B>::convert(in_right_arg), out_ret);
	}
	using ReturnType = R;
};

template <typename R, typename A, typename B>
class OperatorEvaluatorPow : public CommonEvaluate<OperatorEvaluatorPow<R, A, B>> {
public:
	static inline void validated_evaluate(const Variant *in_left_arg, const Variant *in_right_arg, Variant *out_ret) {
		VariantInternalAccessor<R>::get(out_ret) = R(Math::pow((double)VariantInternalAccessor<A>::get(in_left_arg), (double)VariantInternalAccessor<B>::get(in_right_arg)));
	}
	static void ptr_evaluate(const void *in_left_arg, const void *in_right_arg, void *out_ret) {
		PtrToArg<R>::encode(R(Math::pow((double)PtrToArg<A>::convert(in_left_arg), (double)PtrToArg<B>::convert(in_right_arg))), out_ret);
	}
	using ReturnType = R;
};

template <typename R, typename A, typename B>
class OperatorEvaluatorXForm : public CommonEvaluate<OperatorEvaluatorXForm<R, A, B>> {
public:
	static inline void validated_evaluate(const Variant *in_left_arg, const Variant *in_right_arg, Variant *out_ret) {
		VariantInternalAccessor<R>::get(out_ret) = VariantInternalAccessor<A>::get(in_left_arg).xform(VariantInternalAccessor<B>::get(in_right_arg));
	}
	static void ptr_evaluate(const void *in_left_arg, const void *in_right_arg, void *out_ret) {
		PtrToArg<R>::encode(PtrToArg<A>::convert(in_left_arg).xform(PtrToArg<B>::convert(in_right_arg)), out_ret);
	}
	using ReturnType = R;
};

template <typename R, typename A, typename B>
class OperatorEvaluatorXFormInv : public CommonEvaluate<OperatorEvaluatorXFormInv<R, A, B>> {
public:
	static inline void validated_evaluate(const Variant *in_left_arg, const Variant *in_right_arg, Variant *out_ret) {
		VariantInternalAccessor<R>::get(out_ret) = VariantInternalAccessor<B>::get(in_right_arg).xform_inv(VariantInternalAccessor<A>::get(in_left_arg));
	}
	static void ptr_evaluate(const void *in_left_arg, const void *in_right_arg, void *out_ret) {
		PtrToArg<R>::encode(PtrToArg<B>::convert(in_right_arg).xform_inv(PtrToArg<A>::convert(in_left_arg)), out_ret);
	}
	using ReturnType = R;
};

template <typename R, typename A, typename B>
class OperatorEvaluatorDiv : public CommonEvaluate<OperatorEvaluatorDiv<R, A, B>> {
public:
	static inline void validated_evaluate(const Variant *in_left_arg, const Variant *in_right_arg, Variant *out_ret) {
		VariantInternalAccessor<R>::get(out_ret) = VariantInternalAccessor<A>::get(in_left_arg) / VariantInternalAccessor<B>::get(in_right_arg);
	}
	static void ptr_evaluate(const void *in_left_arg, const void *in_right_arg, void *out_ret) {
		PtrToArg<R>::encode(PtrToArg<A>::convert(in_left_arg) / PtrToArg<B>::convert(in_right_arg), out_ret);
	}
	using ReturnType = R;
};

template <typename R, typename A, typename B>
class OperatorEvaluatorDivNZ {
public:
	static void evaluate(const Variant &in_left_arg, const Variant &in_right_arg, Variant *out_ret, bool &out_valid) {
		const A &a = VariantInternalAccessor<A>::get(&in_left_arg);
		const B &b = VariantInternalAccessor<B>::get(&in_right_arg);
		if (b == 0) {
			out_valid = false;
			*out_ret = "Division by zero error";
			return;
		}
		*out_ret = a / b;
		out_valid = true;
	}
	static inline void validated_evaluate(const Variant *in_left_arg, const Variant *in_right_arg, Variant *out_ret) {
		VariantInternalAccessor<R>::get(out_ret) = VariantInternalAccessor<A>::get(in_left_arg) / VariantInternalAccessor<B>::get(in_right_arg);
	}
	static void ptr_evaluate(const void *in_left_arg, const void *in_right_arg, void *out_ret) {
		PtrToArg<R>::encode(PtrToArg<A>::convert(in_left_arg) / PtrToArg<B>::convert(in_right_arg), out_ret);
	}
	static Variant::Type get_return_type() { return GetTypeInfo<R>::VARIANT_TYPE; }
};

template <>
class OperatorEvaluatorDivNZ<Vector2i, Vector2i, Vector2i> {
public:
	static void evaluate(const Variant &in_left_arg, const Variant &in_right_arg, Variant *out_ret, bool &out_valid) {
		const Vector2i &a = VariantInternalAccessor<Vector2i>::get(&in_left_arg);
		const Vector2i &b = VariantInternalAccessor<Vector2i>::get(&in_right_arg);
		if (unlikely(b.x == 0 || b.y == 0)) {
			out_valid = false;
			*out_ret = "Division by zero error";
			return;
		}
		*out_ret = a / b;
		out_valid = true;
	}
	static void validated_evaluate(const Variant *in_left_arg, const Variant *in_right_arg, Variant *out_ret) {
		VariantTypeChanger<Vector2i>::change(out_ret);
		VariantInternalAccessor<Vector2i>::get(out_ret) = VariantInternalAccessor<Vector2i>::get(in_left_arg) / VariantInternalAccessor<Vector2i>::get(in_right_arg);
	}
	static void ptr_evaluate(const void *in_left_arg, const void *in_right_arg, void *out_ret) {
		PtrToArg<Vector2i>::encode(PtrToArg<Vector2i>::convert(in_left_arg) / PtrToArg<Vector2i>::convert(in_right_arg), out_ret);
	}
	static Variant::Type get_return_type() { return GetTypeInfo<Vector2i>::VARIANT_TYPE; }
};

template <>
class OperatorEvaluatorDivNZ<Vector3i, Vector3i, Vector3i> {
public:
	static void evaluate(const Variant &in_left_arg, const Variant &in_right_arg, Variant *out_ret, bool &out_valid) {
		const Vector3i &a = VariantInternalAccessor<Vector3i>::get(&in_left_arg);
		const Vector3i &b = VariantInternalAccessor<Vector3i>::get(&in_right_arg);
		if (unlikely(b.x == 0 || b.y == 0 || b.z == 0)) {
			out_valid = false;
			*out_ret = "Division by zero error";
			return;
		}
		*out_ret = a / b;
		out_valid = true;
	}
	static void validated_evaluate(const Variant *in_left_arg, const Variant *in_right_arg, Variant *out_ret) {
		VariantTypeChanger<Vector3i>::change(out_ret);
		VariantInternalAccessor<Vector3i>::get(out_ret) = VariantInternalAccessor<Vector3i>::get(in_left_arg) / VariantInternalAccessor<Vector3i>::get(in_right_arg);
	}
	static void ptr_evaluate(const void *in_left_arg, const void *in_right_arg, void *out_ret) {
		PtrToArg<Vector3i>::encode(PtrToArg<Vector3i>::convert(in_left_arg) / PtrToArg<Vector3i>::convert(in_right_arg), out_ret);
	}
	static Variant::Type get_return_type() { return GetTypeInfo<Vector3i>::VARIANT_TYPE; }
};

template <>
class OperatorEvaluatorDivNZ<Vector4i, Vector4i, Vector4i> {
public:
	static void evaluate(const Variant &in_left_arg, const Variant &in_right_arg, Variant *out_ret, bool &out_valid) {
		const Vector4i &a = VariantInternalAccessor<Vector4i>::get(&in_left_arg);
		const Vector4i &b = VariantInternalAccessor<Vector4i>::get(&in_right_arg);
		if (unlikely(b.x == 0 || b.y == 0 || b.z == 0 || b.w == 0)) {
			out_valid = false;
			*out_ret = "Division by zero error";
			return;
		}
		*out_ret = a / b;
		out_valid = true;
	}
	static void validated_evaluate(const Variant *in_left_arg, const Variant *in_right_arg, Variant *out_ret) {
		VariantTypeChanger<Vector4i>::change(out_ret);
		VariantInternalAccessor<Vector4i>::get(out_ret) = VariantInternalAccessor<Vector4i>::get(in_left_arg) / VariantInternalAccessor<Vector4i>::get(in_right_arg);
	}
	static void ptr_evaluate(const void *in_left_arg, const void *in_right_arg, void *out_ret) {
		PtrToArg<Vector4i>::encode(PtrToArg<Vector4i>::convert(in_left_arg) / PtrToArg<Vector4i>::convert(in_right_arg), out_ret);
	}
	static Variant::Type get_return_type() { return GetTypeInfo<Vector4i>::VARIANT_TYPE; }
};

template <>
class OperatorEvaluatorDivNZ<int64_t, int64_t, int64_t> {
public:
	static void evaluate(const Variant &in_left_arg, const Variant &in_right_arg, Variant *out_ret, bool &out_valid) {
		const int64_t &a = VariantInternalAccessor<int64_t>::get(&in_left_arg);
		const int64_t &b = VariantInternalAccessor<int64_t>::get(&in_right_arg);
		if (unlikely(b == 0)) {
			out_valid = false;
			*out_ret = "Division by zero error";
			return;
		}
		*out_ret = Math::division_no_overflow(a, b);
		out_valid = true;
	}
	static inline void validated_evaluate(const Variant *in_left_arg, const Variant *in_right_arg, Variant *out_ret) {
		VariantInternalAccessor<int64_t>::get(out_ret) = Math::division_no_overflow(VariantInternalAccessor<int64_t>::get(in_left_arg), VariantInternalAccessor<int64_t>::get(in_right_arg));
	}
	static void ptr_evaluate(const void *in_left_arg, const void *in_right_arg, void *out_ret) {
		PtrToArg<int64_t>::encode(Math::division_no_overflow(PtrToArg<int64_t>::convert(in_left_arg), PtrToArg<int64_t>::convert(in_right_arg)), out_ret);
	}
	static Variant::Type get_return_type() { return GetTypeInfo<int64_t>::VARIANT_TYPE; }
};

template <typename R, typename A, typename B>
class OperatorEvaluatorMod : public CommonEvaluate<OperatorEvaluatorMod<R, A, B>> {
public:
	static inline void validated_evaluate(const Variant *in_left_arg, const Variant *in_right_arg, Variant *out_ret) {
		VariantInternalAccessor<R>::get(out_ret) = VariantInternalAccessor<A>::get(in_left_arg) % VariantInternalAccessor<B>::get(in_right_arg);
	}
	static void ptr_evaluate(const void *in_left_arg, const void *in_right_arg, void *out_ret) {
		PtrToArg<R>::encode(PtrToArg<A>::convert(in_left_arg) % PtrToArg<B>::convert(in_right_arg), out_ret);
	}
	using ReturnType = R;
};

template <typename R, typename A, typename B>
class OperatorEvaluatorModNZ {
public:
	static void evaluate(const Variant &in_left_arg, const Variant &in_right_arg, Variant *out_ret, bool &out_valid) {
		const A &a = VariantInternalAccessor<A>::get(&in_left_arg);
		const B &b = VariantInternalAccessor<B>::get(&in_right_arg);
		if (b == 0) {
			out_valid = false;
			*out_ret = "Modulo by zero error";
			return;
		}
		*out_ret = a % b;
		out_valid = true;
	}
	static inline void validated_evaluate(const Variant *in_left_arg, const Variant *in_right_arg, Variant *out_ret) {
		VariantInternalAccessor<R>::get(out_ret) = VariantInternalAccessor<A>::get(in_left_arg) % VariantInternalAccessor<B>::get(in_right_arg);
	}
	static void ptr_evaluate(const void *in_left_arg, const void *in_right_arg, void *out_ret) {
		PtrToArg<R>::encode(PtrToArg<A>::convert(in_left_arg) % PtrToArg<B>::convert(in_right_arg), out_ret);
	}
	static Variant::Type get_return_type() { return GetTypeInfo<R>::VARIANT_TYPE; }
};

template <>
class OperatorEvaluatorModNZ<Vector2i, Vector2i, Vector2i> {
public:
	static void evaluate(const Variant &in_left_arg, const Variant &in_right_arg, Variant *out_ret, bool &out_valid) {
		const Vector2i &a = VariantInternalAccessor<Vector2i>::get(&in_left_arg);
		const Vector2i &b = VariantInternalAccessor<Vector2i>::get(&in_right_arg);
		if (unlikely(b.x == 0 || b.y == 0)) {
			out_valid = false;
			*out_ret = "Modulo by zero error";
			return;
		}
		*out_ret = a % b;
		out_valid = true;
	}
	static void validated_evaluate(const Variant *in_left_arg, const Variant *in_right_arg, Variant *out_ret) {
		VariantTypeChanger<Vector2i>::change(out_ret);
		VariantInternalAccessor<Vector2i>::get(out_ret) = VariantInternalAccessor<Vector2i>::get(in_left_arg) % VariantInternalAccessor<Vector2i>::get(in_right_arg);
	}
	static void ptr_evaluate(const void *in_left_arg, const void *in_right_arg, void *out_ret) {
		PtrToArg<Vector2i>::encode(PtrToArg<Vector2i>::convert(in_left_arg) % PtrToArg<Vector2i>::convert(in_right_arg), out_ret);
	}
	static Variant::Type get_return_type() { return GetTypeInfo<Vector2i>::VARIANT_TYPE; }
};

template <>
class OperatorEvaluatorModNZ<Vector3i, Vector3i, Vector3i> {
public:
	static void evaluate(const Variant &in_left_arg, const Variant &in_right_arg, Variant *out_ret, bool &out_valid) {
		const Vector3i &a = VariantInternalAccessor<Vector3i>::get(&in_left_arg);
		const Vector3i &b = VariantInternalAccessor<Vector3i>::get(&in_right_arg);
		if (unlikely(b.x == 0 || b.y == 0 || b.z == 0)) {
			out_valid = false;
			*out_ret = "Modulo by zero error";
			return;
		}
		*out_ret = a % b;
		out_valid = true;
	}
	static void validated_evaluate(const Variant *in_left_arg, const Variant *in_right_arg, Variant *out_ret) {
		VariantTypeChanger<Vector3i>::change(out_ret);
		VariantInternalAccessor<Vector3i>::get(out_ret) = VariantInternalAccessor<Vector3i>::get(in_left_arg) % VariantInternalAccessor<Vector3i>::get(in_right_arg);
	}
	static void ptr_evaluate(const void *in_left_arg, const void *in_right_arg, void *out_ret) {
		PtrToArg<Vector3i>::encode(PtrToArg<Vector3i>::convert(in_left_arg) % PtrToArg<Vector3i>::convert(in_right_arg), out_ret);
	}
	static Variant::Type get_return_type() { return GetTypeInfo<Vector3i>::VARIANT_TYPE; }
};

template <>
class OperatorEvaluatorModNZ<Vector4i, Vector4i, Vector4i> {
public:
	static void evaluate(const Variant &in_left_arg, const Variant &in_right_arg, Variant *out_ret, bool &out_valid) {
		const Vector4i &a = VariantInternalAccessor<Vector4i>::get(&in_left_arg);
		const Vector4i &b = VariantInternalAccessor<Vector4i>::get(&in_right_arg);
		if (unlikely(b.x == 0 || b.y == 0 || b.z == 0 || b.w == 0)) {
			out_valid = false;
			*out_ret = "Modulo by zero error";
			return;
		}
		*out_ret = a % b;
		out_valid = true;
	}
	static void validated_evaluate(const Variant *in_left_arg, const Variant *in_right_arg, Variant *out_ret) {
		VariantTypeChanger<Vector4i>::change(out_ret);
		VariantInternalAccessor<Vector4i>::get(out_ret) = VariantInternalAccessor<Vector4i>::get(in_left_arg) % VariantInternalAccessor<Vector4i>::get(in_right_arg);
	}
	static void ptr_evaluate(const void *in_left_arg, const void *in_right_arg, void *out_ret) {
		PtrToArg<Vector4i>::encode(PtrToArg<Vector4i>::convert(in_left_arg) % PtrToArg<Vector4i>::convert(in_right_arg), out_ret);
	}
	static Variant::Type get_return_type() { return GetTypeInfo<Vector4i>::VARIANT_TYPE; }
};

template <>
class OperatorEvaluatorModNZ<int64_t, int64_t, int64_t> {
public:
	static void evaluate(const Variant &in_left_arg, const Variant &in_right_arg, Variant *out_ret, bool &out_valid) {
		const int64_t &a = VariantInternalAccessor<int64_t>::get(&in_left_arg);
		const int64_t &b = VariantInternalAccessor<int64_t>::get(&in_right_arg);
		if (unlikely(b == 0)) {
			out_valid = false;
			*out_ret = "Modulo by zero error";
			return;
		}
		*out_ret = Math::modulo_no_overflow(a, b);
		out_valid = true;
	}
	static inline void validated_evaluate(const Variant *in_left_arg, const Variant *in_right_arg, Variant *out_ret) {
		VariantInternalAccessor<int64_t>::get(out_ret) = Math::modulo_no_overflow(VariantInternalAccessor<int64_t>::get(in_left_arg), VariantInternalAccessor<int64_t>::get(in_right_arg));
	}
	static void ptr_evaluate(const void *in_left_arg, const void *in_right_arg, void *out_ret) {
		PtrToArg<int64_t>::encode(Math::modulo_no_overflow(PtrToArg<int64_t>::convert(in_left_arg), PtrToArg<int64_t>::convert(in_right_arg)), out_ret);
	}
	static Variant::Type get_return_type() { return GetTypeInfo<int64_t>::VARIANT_TYPE; }
};

template <typename R, typename A>
class OperatorEvaluatorNeg : public CommonEvaluate<OperatorEvaluatorNeg<R, A>> {
public:
	static inline void validated_evaluate(const Variant *in_left_arg, const Variant *in_right_arg, Variant *out_ret) {
		VariantInternalAccessor<R>::get(out_ret) = -VariantInternalAccessor<A>::get(in_left_arg);
	}
	static void ptr_evaluate(const void *in_left_arg, const void *in_right_arg, void *out_ret) {
		PtrToArg<R>::encode(-PtrToArg<A>::convert(in_left_arg), out_ret);
	}
	using ReturnType = R;
};

template <typename R, typename A>
class OperatorEvaluatorPos : public CommonEvaluate<OperatorEvaluatorPos<R, A>> {
public:
	static inline void validated_evaluate(const Variant *in_left_arg, const Variant *in_right_arg, Variant *out_ret) {
		VariantInternalAccessor<R>::get(out_ret) = VariantInternalAccessor<A>::get(in_left_arg);
	}
	static void ptr_evaluate(const void *in_left_arg, const void *in_right_arg, void *out_ret) {
		PtrToArg<R>::encode(PtrToArg<A>::convert(in_left_arg), out_ret);
	}
	using ReturnType = R;
};

template <typename R, typename A, typename B>
class OperatorEvaluatorShiftLeft {
public:
	static void evaluate(const Variant &in_left_arg, const Variant &in_right_arg, Variant *out_ret, bool &out_valid) {
		const A &a = VariantInternalAccessor<A>::get(&in_left_arg);
		const B &b = VariantInternalAccessor<B>::get(&in_right_arg);

#if defined(DEBUG_ENABLED)
		if (b < 0 || a < 0) {
			*out_ret = "Invalid operands for bit shifting. Only positive operands are supported.";
			out_valid = false;
			return;
		}
#endif
		*out_ret = a << b;
		out_valid = true;
	}
	static inline void validated_evaluate(const Variant *in_left_arg, const Variant *in_right_arg, Variant *out_ret) {
		VariantInternalAccessor<R>::get(out_ret) = VariantInternalAccessor<A>::get(in_left_arg) << VariantInternalAccessor<B>::get(in_right_arg);
	}
	static void ptr_evaluate(const void *in_left_arg, const void *in_right_arg, void *out_ret) {
		PtrToArg<R>::encode(PtrToArg<A>::convert(in_left_arg) << PtrToArg<B>::convert(in_right_arg), out_ret);
	}
	static Variant::Type get_return_type() { return GetTypeInfo<R>::VARIANT_TYPE; }
};

template <typename R, typename A, typename B>
class OperatorEvaluatorShiftRight {
public:
	static void evaluate(const Variant &in_left_arg, const Variant &in_right_arg, Variant *out_ret, bool &out_valid) {
		const A &a = VariantInternalAccessor<A>::get(&in_left_arg);
		const B &b = VariantInternalAccessor<B>::get(&in_right_arg);

#if defined(DEBUG_ENABLED)
		if (b < 0 || a < 0) {
			*out_ret = "Invalid operands for bit shifting. Only positive operands are supported.";
			out_valid = false;
			return;
		}
#endif
		*out_ret = a >> b;
		out_valid = true;
	}
	static inline void validated_evaluate(const Variant *in_left_arg, const Variant *in_right_arg, Variant *out_ret) {
		VariantInternalAccessor<R>::get(out_ret) = VariantInternalAccessor<A>::get(in_left_arg) >> VariantInternalAccessor<B>::get(in_right_arg);
	}
	static void ptr_evaluate(const void *in_left_arg, const void *in_right_arg, void *out_ret) {
		PtrToArg<R>::encode(PtrToArg<A>::convert(in_left_arg) >> PtrToArg<B>::convert(in_right_arg), out_ret);
	}
	static Variant::Type get_return_type() { return GetTypeInfo<R>::VARIANT_TYPE; }
};

template <typename R, typename A, typename B>
class OperatorEvaluatorBitOr : public CommonEvaluate<OperatorEvaluatorBitOr<R, A, B>> {
public:
	static inline void validated_evaluate(const Variant *in_left_arg, const Variant *in_right_arg, Variant *out_ret) {
		VariantInternalAccessor<R>::get(out_ret) = VariantInternalAccessor<A>::get(in_left_arg) | VariantInternalAccessor<B>::get(in_right_arg);
	}
	static void ptr_evaluate(const void *in_left_arg, const void *in_right_arg, void *out_ret) {
		PtrToArg<R>::encode(PtrToArg<A>::convert(in_left_arg) | PtrToArg<B>::convert(in_right_arg), out_ret);
	}
	using ReturnType = R;
};

template <typename R, typename A, typename B>
class OperatorEvaluatorBitAnd : public CommonEvaluate<OperatorEvaluatorBitAnd<R, A, B>> {
public:
	static inline void validated_evaluate(const Variant *in_left_arg, const Variant *in_right_arg, Variant *out_ret) {
		VariantInternalAccessor<R>::get(out_ret) = VariantInternalAccessor<A>::get(in_left_arg) & VariantInternalAccessor<B>::get(in_right_arg);
	}
	static void ptr_evaluate(const void *in_left_arg, const void *in_right_arg, void *out_ret) {
		PtrToArg<R>::encode(PtrToArg<A>::convert(in_left_arg) & PtrToArg<B>::convert(in_right_arg), out_ret);
	}
	using ReturnType = R;
};

template <typename R, typename A, typename B>
class OperatorEvaluatorBitXor : public CommonEvaluate<OperatorEvaluatorBitXor<R, A, B>> {
public:
	static inline void validated_evaluate(const Variant *in_left_arg, const Variant *in_right_arg, Variant *out_ret) {
		VariantInternalAccessor<R>::get(out_ret) = VariantInternalAccessor<A>::get(in_left_arg) ^ VariantInternalAccessor<B>::get(in_right_arg);
	}
	static void ptr_evaluate(const void *in_left_arg, const void *in_right_arg, void *out_ret) {
		PtrToArg<R>::encode(PtrToArg<A>::convert(in_left_arg) ^ PtrToArg<B>::convert(in_right_arg), out_ret);
	}
	using ReturnType = R;
};

template <typename R, typename A>
class OperatorEvaluatorBitNeg : public CommonEvaluate<OperatorEvaluatorBitNeg<R, A>> {
public:
	static inline void validated_evaluate(const Variant *in_left_arg, const Variant *in_right_arg, Variant *out_ret) {
		VariantInternalAccessor<R>::get(out_ret) = ~VariantInternalAccessor<A>::get(in_left_arg);
	}
	static void ptr_evaluate(const void *in_left_arg, const void *in_right_arg, void *out_ret) {
		PtrToArg<R>::encode(~PtrToArg<A>::convert(in_left_arg), out_ret);
	}
	using ReturnType = R;
};

template <typename A, typename B>
class OperatorEvaluatorEqual : public CommonEvaluate<OperatorEvaluatorEqual<A, B>> {
public:
	static inline void validated_evaluate(const Variant *in_left_arg, const Variant *in_right_arg, Variant *out_ret) {
		VariantInternalAccessor<bool>::get(out_ret) = VariantInternalAccessor<A>::get(in_left_arg) == VariantInternalAccessor<B>::get(in_right_arg);
	}
	static void ptr_evaluate(const void *in_left_arg, const void *in_right_arg, void *out_ret) {
		PtrToArg<bool>::encode(PtrToArg<A>::convert(in_left_arg) == PtrToArg<B>::convert(in_right_arg), out_ret);
	}
	using ReturnType = bool;
};

class OperatorEvaluatorEqualObject : public CommonEvaluate<OperatorEvaluatorEqualObject> {
public:
	static inline void validated_evaluate(const Variant *in_left_arg, const Variant *in_right_arg, Variant *out_ret) {
		const Object *a = in_left_arg->get_validated_object();
		const Object *b = in_right_arg->get_validated_object();
		VariantInternalAccessor<bool>::get(out_ret) = a == b;
	}
	static void ptr_evaluate(const void *in_left_arg, const void *in_right_arg, void *out_ret) {
		PtrToArg<bool>::encode(PtrToArg<Object *>::convert(in_left_arg) == PtrToArg<Object *>::convert(in_right_arg), out_ret);
	}
	using ReturnType = bool;
};

class OperatorEvaluatorEqualObjectNil : public CommonEvaluate<OperatorEvaluatorEqualObjectNil> {
public:
	static inline void validated_evaluate(const Variant *in_left_arg, const Variant *in_right_arg, Variant *out_ret) {
		const Object *a = in_left_arg->get_validated_object();
		VariantInternalAccessor<bool>::get(out_ret) = a == nullptr;
	}
	static void ptr_evaluate(const void *in_left_arg, const void *in_right_arg, void *out_ret) {
		PtrToArg<bool>::encode(PtrToArg<Object *>::convert(in_left_arg) == nullptr, out_ret);
	}
	using ReturnType = bool;
};

class OperatorEvaluatorEqualNilObject : public CommonEvaluate<OperatorEvaluatorEqualNilObject> {
public:
	static inline void validated_evaluate(const Variant *in_left_arg, const Variant *in_right_arg, Variant *out_ret) {
		const Object *b = in_right_arg->get_validated_object();
		VariantInternalAccessor<bool>::get(out_ret) = nullptr == b;
	}
	static void ptr_evaluate(const void *in_left_arg, const void *in_right_arg, void *out_ret) {
		PtrToArg<bool>::encode(nullptr == PtrToArg<Object *>::convert(in_right_arg), out_ret);
	}
	using ReturnType = bool;
};

template <typename A, typename B>
class OperatorEvaluatorNotEqual : public CommonEvaluate<OperatorEvaluatorNotEqual<A, B>> {
public:
	static inline void validated_evaluate(const Variant *in_left_arg, const Variant *in_right_arg, Variant *out_ret) {
		VariantInternalAccessor<bool>::get(out_ret) = VariantInternalAccessor<A>::get(in_left_arg) != VariantInternalAccessor<B>::get(in_right_arg);
	}
	static void ptr_evaluate(const void *in_left_arg, const void *in_right_arg, void *out_ret) {
		PtrToArg<bool>::encode(PtrToArg<A>::convert(in_left_arg) != PtrToArg<B>::convert(in_right_arg), out_ret);
	}
	using ReturnType = bool;
};

class OperatorEvaluatorNotEqualObject : public CommonEvaluate<OperatorEvaluatorNotEqualObject> {
public:
	static inline void validated_evaluate(const Variant *in_left_arg, const Variant *in_right_arg, Variant *out_ret) {
		Object *a = in_left_arg->get_validated_object();
		Object *b = in_right_arg->get_validated_object();
		VariantInternalAccessor<bool>::get(out_ret) = a != b;
	}
	static void ptr_evaluate(const void *in_left_arg, const void *in_right_arg, void *out_ret) {
		PtrToArg<bool>::encode(PtrToArg<Object *>::convert(in_left_arg) != PtrToArg<Object *>::convert(in_right_arg), out_ret);
	}
	using ReturnType = bool;
};

class OperatorEvaluatorNotEqualObjectNil : public CommonEvaluate<OperatorEvaluatorNotEqualObjectNil> {
public:
	static inline void validated_evaluate(const Variant *in_left_arg, const Variant *in_right_arg, Variant *out_ret) {
		Object *a = in_left_arg->get_validated_object();
		VariantInternalAccessor<bool>::get(out_ret) = a != nullptr;
	}
	static void ptr_evaluate(const void *in_left_arg, const void *in_right_arg, void *out_ret) {
		PtrToArg<bool>::encode(PtrToArg<Object *>::convert(in_left_arg) != nullptr, out_ret);
	}
	using ReturnType = bool;
};

class OperatorEvaluatorNotEqualNilObject : public CommonEvaluate<OperatorEvaluatorNotEqualNilObject> {
public:
	static inline void validated_evaluate(const Variant *in_left_arg, const Variant *in_right_arg, Variant *out_ret) {
		Object *b = in_right_arg->get_validated_object();
		VariantInternalAccessor<bool>::get(out_ret) = nullptr != b;
	}
	static void ptr_evaluate(const void *in_left_arg, const void *in_right_arg, void *out_ret) {
		PtrToArg<bool>::encode(nullptr != PtrToArg<Object *>::convert(in_right_arg), out_ret);
	}
	using ReturnType = bool;
};

template <typename A, typename B>
class OperatorEvaluatorLess : public CommonEvaluate<OperatorEvaluatorLess<A, B>> {
public:
	static inline void validated_evaluate(const Variant *in_left_arg, const Variant *in_right_arg, Variant *out_ret) {
		VariantInternalAccessor<bool>::get(out_ret) = VariantInternalAccessor<A>::get(in_left_arg) < VariantInternalAccessor<B>::get(in_right_arg);
	}
	static void ptr_evaluate(const void *in_left_arg, const void *in_right_arg, void *out_ret) {
		PtrToArg<bool>::encode(PtrToArg<A>::convert(in_left_arg) < PtrToArg<B>::convert(in_right_arg), out_ret);
	}
	using ReturnType = bool;
};

template <typename A, typename B>
class OperatorEvaluatorLessEqual : public CommonEvaluate<OperatorEvaluatorLessEqual<A, B>> {
public:
	static inline void validated_evaluate(const Variant *in_left_arg, const Variant *in_right_arg, Variant *out_ret) {
		VariantInternalAccessor<bool>::get(out_ret) = VariantInternalAccessor<A>::get(in_left_arg) <= VariantInternalAccessor<B>::get(in_right_arg);
	}
	static void ptr_evaluate(const void *in_left_arg, const void *in_right_arg, void *out_ret) {
		PtrToArg<bool>::encode(PtrToArg<A>::convert(in_left_arg) <= PtrToArg<B>::convert(in_right_arg), out_ret);
	}
	using ReturnType = bool;
};

template <typename A, typename B>
class OperatorEvaluatorGreater : public CommonEvaluate<OperatorEvaluatorGreater<A, B>> {
public:
	static inline void validated_evaluate(const Variant *in_left_arg, const Variant *in_right_arg, Variant *out_ret) {
		VariantInternalAccessor<bool>::get(out_ret) = VariantInternalAccessor<A>::get(in_left_arg) > VariantInternalAccessor<B>::get(in_right_arg);
	}
	static void ptr_evaluate(const void *in_left_arg, const void *in_right_arg, void *out_ret) {
		PtrToArg<bool>::encode(PtrToArg<A>::convert(in_left_arg) > PtrToArg<B>::convert(in_right_arg), out_ret);
	}
	using ReturnType = bool;
};

template <typename A, typename B>
class OperatorEvaluatorGreaterEqual : public CommonEvaluate<OperatorEvaluatorGreaterEqual<A, B>> {
public:
	static inline void validated_evaluate(const Variant *in_left_arg, const Variant *in_right_arg, Variant *out_ret) {
		VariantInternalAccessor<bool>::get(out_ret) = VariantInternalAccessor<A>::get(in_left_arg) >= VariantInternalAccessor<B>::get(in_right_arg);
	}
	static void ptr_evaluate(const void *in_left_arg, const void *in_right_arg, void *out_ret) {
		PtrToArg<bool>::encode(PtrToArg<A>::convert(in_left_arg) >= PtrToArg<B>::convert(in_right_arg), out_ret);
	}
	using ReturnType = bool;
};

template <typename A, typename B>
class OperatorEvaluatorAnd : public CommonEvaluate<OperatorEvaluatorAnd<A, B>> {
public:
	static inline void validated_evaluate(const Variant *in_left_arg, const Variant *in_right_arg, Variant *out_ret) {
		VariantInternalAccessor<bool>::get(out_ret) = VariantInternalAccessor<A>::get(in_left_arg) && VariantInternalAccessor<B>::get(in_right_arg);
	}
	static void ptr_evaluate(const void *in_left_arg, const void *in_right_arg, void *out_ret) {
		PtrToArg<bool>::encode(PtrToArg<A>::convert(in_left_arg) && PtrToArg<B>::convert(in_right_arg), out_ret);
	}
	using ReturnType = bool;
};

template <typename A, typename B>
class OperatorEvaluatorOr : public CommonEvaluate<OperatorEvaluatorOr<A, B>> {
public:
	static inline void validated_evaluate(const Variant *in_left_arg, const Variant *in_right_arg, Variant *out_ret) {
		VariantInternalAccessor<bool>::get(out_ret) = VariantInternalAccessor<A>::get(in_left_arg) || VariantInternalAccessor<B>::get(in_right_arg);
	}
	static void ptr_evaluate(const void *in_left_arg, const void *in_right_arg, void *out_ret) {
		PtrToArg<bool>::encode(PtrToArg<A>::convert(in_left_arg) || PtrToArg<B>::convert(in_right_arg), out_ret);
	}
	using ReturnType = bool;
};

#define XOR_OP(m_a, m_b) (((m_a) || (m_b)) && !((m_a) && (m_b)))
template <typename A, typename B>
class OperatorEvaluatorXor : public CommonEvaluate<OperatorEvaluatorXor<A, B>> {
public:
	_FORCE_INLINE_ static bool xor_op(const A &in_left_arg, const B &in_right_arg) {
		return ((in_left_arg) || (in_right_arg)) && !((in_left_arg) && (in_right_arg));
	}
	static inline void validated_evaluate(const Variant *in_left_arg, const Variant *in_right_arg, Variant *out_ret) {
		VariantInternalAccessor<bool>::get(out_ret) = xor_op(VariantInternalAccessor<A>::get(in_left_arg), VariantInternalAccessor<B>::get(in_right_arg));
	}
	static void ptr_evaluate(const void *in_left_arg, const void *in_right_arg, void *out_ret) {
		PtrToArg<bool>::encode(xor_op(PtrToArg<A>::convert(in_left_arg), PtrToArg<B>::convert(in_right_arg)), out_ret);
	}
	using ReturnType = bool;
};

template <typename A>
class OperatorEvaluatorNot : public CommonEvaluate<OperatorEvaluatorNot<A>> {
public:
	static inline void validated_evaluate(const Variant *in_left_arg, const Variant *in_right_arg, Variant *out_ret) {
		VariantInternalAccessor<bool>::get(out_ret) = VariantInternalAccessor<A>::get(in_left_arg) == A();
	}
	static void ptr_evaluate(const void *in_left_arg, const void *in_right_arg, void *out_ret) {
		PtrToArg<bool>::encode(PtrToArg<A>::convert(in_left_arg) == A(), out_ret);
	}
	using ReturnType = bool;
};

//// CUSTOM ////

class OperatorEvaluatorAddArray : public CommonEvaluate<OperatorEvaluatorAddArray> {
public:
	_FORCE_INLINE_ static void _add_arrays(Array &out_sum, const Array &in_array_left, const Array &in_array_right) {
		int asize = in_array_left.size();
		int bsize = in_array_right.size();

		if (in_array_left.is_typed() && in_array_left.is_same_typed(in_array_right)) {
			out_sum.set_typed(in_array_left.get_element_type());
		}

		out_sum.resize(asize + bsize);
		for (int i = 0; i < asize; i++) {
			out_sum[i] = in_array_left[i];
		}
		for (int i = 0; i < bsize; i++) {
			out_sum[i + asize] = in_array_right[i];
		}
	}
	static inline void validated_evaluate(const Variant *in_left_arg, const Variant *in_right_arg, Variant *out_ret) {
		*out_ret = Array();
		_add_arrays(VariantInternalAccessor<Array>::get(out_ret), VariantInternalAccessor<Array>::get(in_left_arg), VariantInternalAccessor<Array>::get(in_right_arg));
	}
	static void ptr_evaluate(const void *in_left_arg, const void *in_right_arg, void *out_ret) {
		Array ret;
		_add_arrays(ret, PtrToArg<Array>::convert(in_left_arg), PtrToArg<Array>::convert(in_right_arg));
		PtrToArg<Array>::encode(ret, out_ret);
	}
	using ReturnType = Array;
};

template <typename T>
class OperatorEvaluatorAppendArray : public CommonEvaluate<OperatorEvaluatorAppendArray<T>> {
public:
	static inline void validated_evaluate(const Variant *in_left_arg, const Variant *in_right_arg, Variant *out_ret) {
		VariantInternalAccessor<Vector<T>>::get(out_ret) = VariantInternalAccessor<Vector<T>>::get(in_left_arg);
		VariantInternalAccessor<Vector<T>>::get(out_ret).append_array(VariantInternalAccessor<Vector<T>>::get(in_right_arg));
	}
	static void ptr_evaluate(const void *in_left_arg, const void *in_right_arg, void *out_ret) {
		Vector<T> sum = PtrToArg<Vector<T>>::convert(in_left_arg);
		sum.append_array(PtrToArg<Vector<T>>::convert(in_right_arg));
		PtrToArg<Vector<T>>::encode(sum, out_ret);
	}
	using ReturnType = Vector<T>;
};

template <typename Left, typename Right>
class OperatorEvaluatorStringConcat : public CommonEvaluate<OperatorEvaluatorStringConcat<Left, Right>> {
public:
	static inline void validated_evaluate(const Variant *in_left_arg, const Variant *in_right_arg, Variant *out_ret) {
		const String a(VariantInternalAccessor<Left>::get(in_left_arg));
		const String b(VariantInternalAccessor<Right>::get(in_right_arg));
		VariantInternalAccessor<String>::get(out_ret) = a + b;
	}
	static void ptr_evaluate(const void *in_left_arg, const void *in_right_arg, void *out_ret) {
		const String a(PtrToArg<Left>::convert(in_left_arg));
		const String b(PtrToArg<Right>::convert(in_right_arg));
		PtrToArg<String>::encode(a + b, out_ret);
	}
	using ReturnType = String;
};

template <typename S, typename T>
class OperatorEvaluatorStringFormat;

template <typename S>
class OperatorEvaluatorStringFormat<S, void> {
public:
	_FORCE_INLINE_ static String do_mod(const String &in_string_arg, bool *out_valid) {
		Array values = { Variant() };
		String a = in_string_arg.sprintf(values, out_valid);
		if (out_valid) {
			*out_valid = !*out_valid;
		}
		return a;
	}
	static void evaluate(const Variant &in_left_arg, const Variant &in_right_arg, Variant *out_ret, bool &out_valid) {
		*out_ret = do_mod(VariantInternalAccessor<S>::get(&in_left_arg), &out_valid);
	}
	static inline void validated_evaluate(const Variant *in_left_arg, const Variant *in_right_arg, Variant *out_ret) {
		bool valid = true;
		String result = do_mod(VariantInternalAccessor<S>::get(in_left_arg), &valid);
		if (unlikely(!valid)) {
			VariantInternalAccessor<String>::get(out_ret) = VariantInternalAccessor<S>::get(in_left_arg);
			RETURN_AFTER_ERROR_MSG(vformat("String formatting error: %s.", result));
		}
		VariantInternalAccessor<String>::get(out_ret) = result;
	}
	static void ptr_evaluate(const void *in_left_arg, const void *in_right_arg, void *out_ret) {
		PtrToArg<String>::encode(do_mod(PtrToArg<S>::convert(in_left_arg), nullptr), out_ret);
	}
	static Variant::Type get_return_type() { return Variant::STRING; }
};

template <typename S>
class OperatorEvaluatorStringFormat<S, Array> {
public:
	_FORCE_INLINE_ static String do_mod(const String &in_string_arg, const Array &in_values_arg, bool *out_valid) {
		String a = in_string_arg.sprintf(in_values_arg, out_valid);
		if (out_valid) {
			*out_valid = !*out_valid;
		}
		return a;
	}
	static void evaluate(const Variant &in_left_arg, const Variant &in_right_arg, Variant *out_ret, bool &out_valid) {
		*out_ret = do_mod(VariantInternalAccessor<S>::get(&in_left_arg), VariantInternalAccessor<Array>::get(&in_right_arg), &out_valid);
	}
	static inline void validated_evaluate(const Variant *in_left_arg, const Variant *in_right_arg, Variant *out_ret) {
		bool valid = true;
		String result = do_mod(VariantInternalAccessor<S>::get(in_left_arg), VariantInternalAccessor<Array>::get(in_right_arg), &valid);
		if (unlikely(!valid)) {
			VariantInternalAccessor<String>::get(out_ret) = VariantInternalAccessor<S>::get(in_left_arg);
			RETURN_AFTER_ERROR_MSG(vformat("String formatting error: %s.", result));
		}
		VariantInternalAccessor<String>::get(out_ret) = result;
	}
	static void ptr_evaluate(const void *in_left_arg, const void *in_right_arg, void *out_ret) {
		PtrToArg<String>::encode(do_mod(PtrToArg<S>::convert(in_left_arg), PtrToArg<Array>::convert(in_right_arg), nullptr), out_ret);
	}
	static Variant::Type get_return_type() { return Variant::STRING; }
};

template <typename S>
class OperatorEvaluatorStringFormat<S, Object> {
public:
	_FORCE_INLINE_ static String do_mod(const String &in_string_arg, const Object *in_object, bool *out_valid) {
		Array values = { in_object };
		String a = in_string_arg.sprintf(values, out_valid);
		if (out_valid) {
			*out_valid = !*out_valid;
		}

		return a;
	}
	static void evaluate(const Variant &in_left_arg, const Variant &in_right_arg, Variant *out_ret, bool &out_valid) {
		*out_ret = do_mod(VariantInternalAccessor<S>::get(&in_left_arg), in_right_arg.get_validated_object(), &out_valid);
	}
	static inline void validated_evaluate(const Variant *in_left_arg, const Variant *in_right_arg, Variant *out_ret) {
		bool valid = true;
		String result = do_mod(VariantInternalAccessor<S>::get(in_left_arg), in_right_arg->get_validated_object(), &valid);
		if (unlikely(!valid)) {
			VariantInternalAccessor<String>::get(out_ret) = VariantInternalAccessor<S>::get(in_left_arg);
			RETURN_AFTER_ERROR_MSG(vformat("String formatting error: %s.", result));
		}
		VariantInternalAccessor<String>::get(out_ret) = result;
	}
	static void ptr_evaluate(const void *in_left_arg, const void *in_right_arg, void *out_ret) {
		PtrToArg<String>::encode(do_mod(PtrToArg<S>::convert(in_left_arg), PtrToArg<Object *>::convert(in_right_arg), nullptr), out_ret);
	}
	static Variant::Type get_return_type() { return Variant::STRING; }
};

template <typename S, typename T>
class OperatorEvaluatorStringFormat {
public:
	_FORCE_INLINE_ static String do_mod(const String &in_string_arg, const T &in_value, bool *out_valid) {
		Array values = { in_value };
		String a = in_string_arg.sprintf(values, out_valid);
		if (out_valid) {
			*out_valid = !*out_valid;
		}
		return a;
	}
	static void evaluate(const Variant &in_left_arg, const Variant &in_right_arg, Variant *out_ret, bool &out_valid) {
		*out_ret = do_mod(VariantInternalAccessor<S>::get(&in_left_arg), VariantInternalAccessor<T>::get(&in_right_arg), &out_valid);
	}
	static inline void validated_evaluate(const Variant *in_left_arg, const Variant *in_right_arg, Variant *out_ret) {
		bool valid = true;
		String result = do_mod(VariantInternalAccessor<S>::get(in_left_arg), VariantInternalAccessor<T>::get(in_right_arg), &valid);
		if (unlikely(!valid)) {
			VariantInternalAccessor<String>::get(out_ret) = VariantInternalAccessor<S>::get(in_left_arg);
			RETURN_AFTER_ERROR_MSG(vformat("String formatting error: %s.", result));
		}
		VariantInternalAccessor<String>::get(out_ret) = result;
	}
	static void ptr_evaluate(const void *in_left_arg, const void *in_right_arg, void *out_ret) {
		PtrToArg<String>::encode(do_mod(PtrToArg<S>::convert(in_left_arg), PtrToArg<T>::convert(in_right_arg), nullptr), out_ret);
	}
	static Variant::Type get_return_type() { return Variant::STRING; }
};

class OperatorEvaluatorAlwaysTrue : public CommonEvaluate<OperatorEvaluatorAlwaysTrue> {
public:
	static inline void validated_evaluate(const Variant *in_left_arg, const Variant *in_right_arg, Variant *out_ret) {
		VariantInternalAccessor<bool>::get(out_ret) = true;
	}
	static void ptr_evaluate(const void *in_left_arg, const void *in_right_arg, void *out_ret) {
		PtrToArg<bool>::encode(true, out_ret);
	}
	using ReturnType = bool;
};

class OperatorEvaluatorAlwaysFalse : public CommonEvaluate<OperatorEvaluatorAlwaysFalse> {
public:
	static inline void validated_evaluate(const Variant *in_left_arg, const Variant *in_right_arg, Variant *out_ret) {
		VariantInternalAccessor<bool>::get(out_ret) = false;
	}
	static void ptr_evaluate(const void *in_left_arg, const void *in_right_arg, void *out_ret) {
		PtrToArg<bool>::encode(false, out_ret);
	}
	using ReturnType = bool;
};

// Logic operators ask each operand one question: does it read as true. A
// truth reader answers it for the Variant path (read) and the raw pointer path
// (read_ptr). Nil holds nothing, so it always reads false.
struct NilTruth {
	static constexpr Variant::Type variant_type = Variant::NIL;
	static bool read(const Variant *) { return false; }
	static bool read_ptr(const void *) { return false; }
};

struct BoolTruth {
	static constexpr Variant::Type variant_type = Variant::BOOL;
	static bool read(const Variant *in_arg) { return VariantInternalAccessor<bool>::get(in_arg); }
	static bool read_ptr(const void *in_arg) { return PtrToArg<bool>::convert(in_arg); }
};

struct IntTruth {
	static constexpr Variant::Type variant_type = Variant::INT;
	static bool read(const Variant *in_arg) { return VariantInternalAccessor<int64_t>::get(in_arg) != 0; }
	static bool read_ptr(const void *in_arg) { return PtrToArg<int64_t>::convert(in_arg) != 0; }
};

struct FloatTruth {
	static constexpr Variant::Type variant_type = Variant::FLOAT;
	static bool read(const Variant *in_arg) { return VariantInternalAccessor<double>::get(in_arg) != 0.0; }
	static bool read_ptr(const void *in_arg) { return PtrToArg<double>::convert(in_arg) != 0.0; }
};

// An object reads true while it is alive. A freed object reads false.
struct ObjectTruth {
	static constexpr Variant::Type variant_type = Variant::OBJECT;
	static bool read(const Variant *in_arg) { return in_arg->get_validated_object() != nullptr; }
	static bool read_ptr(const void *in_arg) { return PtrToArg<Object *>::convert(in_arg) != nullptr; }
};

struct LogicOr {
	static bool apply(bool in_left, bool in_right) { return in_left || in_right; }
};

struct LogicAnd {
	static bool apply(bool in_left, bool in_right) { return in_left && in_right; }
};

struct LogicXor {
	static bool apply(bool in_left, bool in_right) { return in_left != in_right; }
};

template <typename Combine, typename Left, typename Right>
class OperatorEvaluatorLogic : public CommonEvaluate<OperatorEvaluatorLogic<Combine, Left, Right>> {
public:
	static inline void validated_evaluate(const Variant *in_left_arg, const Variant *in_right_arg, Variant *out_ret) {
		VariantInternalAccessor<bool>::get(out_ret) = Combine::apply(Left::read(in_left_arg), Right::read(in_right_arg));
	}
	static void ptr_evaluate(const void *in_left_arg, const void *in_right_arg, void *out_ret) {
		PtrToArg<bool>::encode(Combine::apply(Left::read_ptr(in_left_arg), Right::read_ptr(in_right_arg)), out_ret);
	}
	using ReturnType = bool;
};

class OperatorEvaluatorNotBool : public CommonEvaluate<OperatorEvaluatorNotBool> {
public:
	static inline void validated_evaluate(const Variant *in_left_arg, const Variant *in_right_arg, Variant *out_ret) {
		VariantInternalAccessor<bool>::get(out_ret) = !VariantInternalAccessor<bool>::get(in_left_arg);
	}
	static void ptr_evaluate(const void *in_left_arg, const void *in_right_arg, void *out_ret) {
		PtrToArg<bool>::encode(!PtrToArg<bool>::convert(in_left_arg), out_ret);
	}
	using ReturnType = bool;
};

class OperatorEvaluatorNotInt : public CommonEvaluate<OperatorEvaluatorNotInt> {
public:
	static inline void validated_evaluate(const Variant *in_left_arg, const Variant *in_right_arg, Variant *out_ret) {
		VariantInternalAccessor<bool>::get(out_ret) = !VariantInternalAccessor<int64_t>::get(in_left_arg);
	}
	static void ptr_evaluate(const void *in_left_arg, const void *in_right_arg, void *out_ret) {
		PtrToArg<bool>::encode(!PtrToArg<int64_t>::convert(in_left_arg), out_ret);
	}
	using ReturnType = bool;
};

class OperatorEvaluatorNotFloat : public CommonEvaluate<OperatorEvaluatorNotFloat> {
public:
	static inline void validated_evaluate(const Variant *in_left_arg, const Variant *in_right_arg, Variant *out_ret) {
		VariantInternalAccessor<bool>::get(out_ret) = !VariantInternalAccessor<double>::get(in_left_arg);
	}
	static void ptr_evaluate(const void *in_left_arg, const void *in_right_arg, void *out_ret) {
		PtrToArg<bool>::encode(!PtrToArg<double>::convert(in_left_arg), out_ret);
	}
	using ReturnType = bool;
};

class OperatorEvaluatorNotObject : public CommonEvaluate<OperatorEvaluatorNotObject> {
public:
	static inline void validated_evaluate(const Variant *in_left_arg, const Variant *in_right_arg, Variant *out_ret) {
		VariantInternalAccessor<bool>::get(out_ret) = in_left_arg->get_validated_object() == nullptr;
	}
	static void ptr_evaluate(const void *in_left_arg, const void *in_right_arg, void *out_ret) {
		PtrToArg<bool>::encode(PtrToArg<Object *>::convert(in_left_arg) == nullptr, out_ret);
	}
	using ReturnType = bool;
};

////

template <typename Left, typename Right>
class OperatorEvaluatorInStringFind;

template <typename Left>
class OperatorEvaluatorInStringFind<Left, String> : public CommonEvaluate<OperatorEvaluatorInStringFind<Left, String>> {
public:
	static inline void validated_evaluate(const Variant *in_left_arg, const Variant *in_right_arg, Variant *out_ret) {
		const Left &str_a = VariantInternalAccessor<Left>::get(in_left_arg);
		const String &str_b = VariantInternalAccessor<String>::get(in_right_arg);
		VariantInternalAccessor<bool>::get(out_ret) = str_b.find(str_a) != -1;
	}
	static void ptr_evaluate(const void *in_left_arg, const void *in_right_arg, void *out_ret) {
		PtrToArg<bool>::encode(PtrToArg<String>::convert(in_right_arg).find(PtrToArg<Left>::convert(in_left_arg)) != -1, out_ret);
	}
	using ReturnType = bool;
};

template <typename Left>
class OperatorEvaluatorInStringFind<Left, StringName> : public CommonEvaluate<OperatorEvaluatorInStringFind<Left, StringName>> {
public:
	static inline void validated_evaluate(const Variant *in_left_arg, const Variant *in_right_arg, Variant *out_ret) {
		const Left &str_a = VariantInternalAccessor<Left>::get(in_left_arg);
		const String str_b = VariantInternalAccessor<StringName>::get(in_right_arg).string();
		VariantInternalAccessor<bool>::get(out_ret) = str_b.find(str_a) != -1;
	}
	static void ptr_evaluate(const void *in_left_arg, const void *in_right_arg, void *out_ret) {
		PtrToArg<bool>::encode(PtrToArg<StringName>::convert(in_right_arg).string().find(PtrToArg<Left>::convert(in_left_arg)) != -1, out_ret);
	}
	using ReturnType = bool;
};

template <typename A, typename B>
class OperatorEvaluatorInArrayFind : public CommonEvaluate<OperatorEvaluatorInArrayFind<A, B>> {
public:
	static inline void validated_evaluate(const Variant *in_left_arg, const Variant *in_right_arg, Variant *out_ret) {
		const A &a = VariantInternalAccessor<A>::get(in_left_arg);
		const B &b = VariantInternalAccessor<B>::get(in_right_arg);
		VariantInternalAccessor<bool>::get(out_ret) = b.find(a) != -1;
	}
	static void ptr_evaluate(const void *in_left_arg, const void *in_right_arg, void *out_ret) {
		PtrToArg<bool>::encode(PtrToArg<B>::convert(in_right_arg).find(PtrToArg<A>::convert(in_left_arg)) != -1, out_ret);
	}
	using ReturnType = bool;
};

class OperatorEvaluatorInArrayFindNil : public CommonEvaluate<OperatorEvaluatorInArrayFindNil> {
public:
	static inline void validated_evaluate(const Variant *in_left_arg, const Variant *in_right_arg, Variant *out_ret) {
		const Array &b = VariantInternalAccessor<Array>::get(in_right_arg);
		VariantInternalAccessor<bool>::get(out_ret) = b.find(Variant()) != -1;
	}
	static void ptr_evaluate(const void *in_left_arg, const void *in_right_arg, void *out_ret) {
		PtrToArg<bool>::encode(PtrToArg<Array>::convert(in_right_arg).find(Variant()) != -1, out_ret);
	}
	using ReturnType = bool;
};

class OperatorEvaluatorInArrayFindObject : public CommonEvaluate<OperatorEvaluatorInArrayFindObject> {
public:
	static inline void validated_evaluate(const Variant *in_left_arg, const Variant *in_right_arg, Variant *out_ret) {
		const Array &b = VariantInternalAccessor<Array>::get(in_right_arg);
		VariantInternalAccessor<bool>::get(out_ret) = b.find(*in_left_arg) != -1;
	}
	static void ptr_evaluate(const void *in_left_arg, const void *in_right_arg, void *out_ret) {
		PtrToArg<bool>::encode(PtrToArg<Array>::convert(in_right_arg).find(PtrToArg<Object *>::convert(in_left_arg)) != -1, out_ret);
	}
	using ReturnType = bool;
};

template <typename A>
class OperatorEvaluatorInDictionaryHas : public CommonEvaluate<OperatorEvaluatorInDictionaryHas<A>> {
public:
	static inline void validated_evaluate(const Variant *in_left_arg, const Variant *in_right_arg, Variant *out_ret) {
		const Dictionary &b = VariantInternalAccessor<Dictionary>::get(in_right_arg);
		const A &a = VariantInternalAccessor<A>::get(in_left_arg);
		VariantInternalAccessor<bool>::get(out_ret) = b.has(a);
	}
	static void ptr_evaluate(const void *in_left_arg, const void *in_right_arg, void *out_ret) {
		PtrToArg<bool>::encode(PtrToArg<Dictionary>::convert(in_right_arg).has(PtrToArg<A>::convert(in_left_arg)), out_ret);
	}
	using ReturnType = bool;
};

class OperatorEvaluatorInDictionaryHasNil : public CommonEvaluate<OperatorEvaluatorInDictionaryHasNil> {
public:
	static inline void validated_evaluate(const Variant *in_left_arg, const Variant *in_right_arg, Variant *out_ret) {
		const Dictionary &b = VariantInternalAccessor<Dictionary>::get(in_right_arg);
		VariantInternalAccessor<bool>::get(out_ret) = b.has(Variant());
	}
	static void ptr_evaluate(const void *in_left_arg, const void *in_right_arg, void *out_ret) {
		PtrToArg<bool>::encode(PtrToArg<Dictionary>::convert(in_right_arg).has(Variant()), out_ret);
	}
	using ReturnType = bool;
};

class OperatorEvaluatorInDictionaryHasObject : public CommonEvaluate<OperatorEvaluatorInDictionaryHasObject> {
public:
	static inline void validated_evaluate(const Variant *in_left_arg, const Variant *in_right_arg, Variant *out_ret) {
		const Dictionary &b = VariantInternalAccessor<Dictionary>::get(in_right_arg);
		VariantInternalAccessor<bool>::get(out_ret) = b.has(*in_left_arg);
	}
	static void ptr_evaluate(const void *in_left_arg, const void *in_right_arg, void *out_ret) {
		PtrToArg<bool>::encode(PtrToArg<Dictionary>::convert(in_right_arg).has(PtrToArg<Object *>::convert(in_left_arg)), out_ret);
	}
	using ReturnType = bool;
};

class OperatorEvaluatorObjectHasPropertyString {
public:
	static void evaluate(const Variant &in_left_arg, const Variant &in_right_arg, Variant *out_ret, bool &out_valid) {
		Object *b = in_right_arg.get_validated_object();
		if (!b) {
			*out_ret = "Invalid base object for 'in'";
			out_valid = false;
			return;
		}

		const String &a = VariantInternalAccessor<String>::get(&in_left_arg);

		bool exist;
		b->get(a, &exist);
		*out_ret = exist;
		out_valid = true;
	}
	static inline void validated_evaluate(const Variant *in_left_arg, const Variant *in_right_arg, Variant *out_ret) {
		Object *l = in_right_arg->get_validated_object();
		if (unlikely(!l)) {
			VariantInternalAccessor<bool>::get(out_ret) = false;
			RETURN_AFTER_ERROR_MSG("Invalid base object for 'in'.");
		}
		const String &a = VariantInternalAccessor<String>::get(in_left_arg);

		bool valid;
		l->get(a, &valid);
		VariantInternalAccessor<bool>::get(out_ret) = valid;
	}
	static void ptr_evaluate(const void *in_left_arg, const void *in_right_arg, void *out_ret) {
		bool valid;
		PtrToArg<Object *>::convert(in_right_arg)->get(PtrToArg<String>::convert(in_left_arg), &valid);
		PtrToArg<bool>::encode(valid, out_ret);
	}
	static Variant::Type get_return_type() { return Variant::BOOL; }
};

class OperatorEvaluatorObjectHasPropertyStringName {
public:
	static void evaluate(const Variant &in_left_arg, const Variant &in_right_arg, Variant *out_ret, bool &out_valid) {
		Object *b = in_right_arg.get_validated_object();
		if (!b) {
			*out_ret = "Invalid base object for 'in'";
			out_valid = false;
			return;
		}

		const StringName &a = VariantInternalAccessor<StringName>::get(&in_left_arg);

		bool exist;
		b->get(a, &exist);
		*out_ret = exist;
		out_valid = true;
	}
	static inline void validated_evaluate(const Variant *in_left_arg, const Variant *in_right_arg, Variant *out_ret) {
		Object *l = in_right_arg->get_validated_object();
		if (unlikely(!l)) {
			VariantInternalAccessor<bool>::get(out_ret) = false;
			RETURN_AFTER_ERROR_MSG("Invalid base object for 'in'.");
		}
		const StringName &a = VariantInternalAccessor<StringName>::get(in_left_arg);

		bool valid;
		l->get(a, &valid);
		VariantInternalAccessor<bool>::get(out_ret) = valid;
	}
	static void ptr_evaluate(const void *in_left_arg, const void *in_right_arg, void *out_ret) {
		bool valid;
		PtrToArg<Object *>::convert(in_right_arg)->get(PtrToArg<StringName>::convert(in_left_arg), &valid);
		PtrToArg<bool>::encode(valid, out_ret);
	}
	static Variant::Type get_return_type() { return Variant::BOOL; }
};
