"""Writes `orblit_virtual.gen.h`, the `ORBLIT_VIRTUAL` macros that declare overridable methods.

A class declares `ORBLIT_VIRTUAL2RC(int, _count, String, bool)` and gets `_count_call`, which
runs a script's or an extension's override, plus `_count_overridden` and the method's info.
`R` returns a value, `C` is const and `_REQUIRED` reports a missing override.
"""

import itertools

_MAX_ARGUMENTS = 12

_HEADER = """/* THIS FILE IS GENERATED DO NOT EDIT */
#pragma once

// IWYU pragma: begin_keep
#include "core/object/script_instance.h"
#include "core/variant/method_ptrcall.h"
#include "core/variant/variant_caster.h"
#include "core/variant/variant_internal.h"
// IWYU pragma: end_keep

inline constexpr uintptr_t _INVALID_ORBLIT_VIRTUAL_FUNC_ADDR = static_cast<uintptr_t>(-1);

template <typename... Args>
_NO_INLINE_ void _orblit_virtual_set_method_info_args(MethodInfo &in_method_info) {
	in_method_info.arguments = { GetTypeInfo<Args>::get_class_info()... };
	in_method_info.arguments_metadata = { GetTypeInfo<Args>::METADATA... };
}

_NO_INLINE_ inline void _orblit_virtual_print_required_error(const Object *in_object, const StringName &in_method_name, bool &out_error_shown) {
	// Like PRINT_ERROR_ONCE but outlined, to save on binary space.
	if (!out_error_shown) {
		out_error_shown = true;
		PRINT_ERROR(vformat("Required virtual method %s::%s must be overridden before calling.", in_object->get_class_name(), in_method_name));
	}
}

"""

# Caches the name of the method, which each of the two lookups starts with.
_NAME_LINE = "\t\tstatic const StringName _orblit_virtual_##m_name##_sn = StringName(#m_name, true);"


class _Signature:
    """The shape of one macro: how many arguments, and which of `R`, `C` and `_REQUIRED`."""

    def __init__(self, count, const, returns, required):
        self.numbers = range(1, count + 1)
        self.count = count
        self.const = const
        self.returns = returns
        self.required = required

    def macro_name(self):
        suffix = ("R" if self.returns else "") + ("C" if self.const else "")
        return f"ORBLIT_VIRTUAL{self.count}{suffix}{'_REQUIRED' if self.required else ''}"

    def types(self):
        return [f"m_type{number}" for number in self.numbers]


def _script_call(signature):
    """Lines that run the method of an attached script, when it has one."""
    lines = [
        "\t\tScriptInstance *_script_instance = ((Object *)(this))->get_script_instance();",
        "\t\tif (_script_instance) {",
        "\t\t\tCallable::CallError ce;",
    ]
    arguments = "nullptr, 0"
    if signature.count:
        values = ", ".join(f"VariantInternal::make(arg{number})" for number in signature.numbers)
        pointers = ", ".join(f"&vargs[{number - 1}]" for number in signature.numbers)
        lines.append(f"\t\t\tVariant vargs[{signature.count}] = {{ {values} }};")
        lines.append(f"\t\t\tconst Variant *vargptrs[{signature.count}] = {{ {pointers} }};")
        arguments = f"(const Variant **)vargptrs, {signature.count}"

    keep = "Variant ret = " if signature.returns else ""
    lines.append(f"\t\t\t{keep}_script_instance->callp(_orblit_virtual_##m_name##_sn, {arguments}, ce);")
    lines.append("\t\t\tif (ce.error == Callable::CallError::CALL_OK) {")
    if signature.returns:
        lines.append("\t\t\t\tout_ret = VariantCaster<m_ret>::cast(ret);")
    return lines + ["\t\t\t\treturn true;", "\t\t\t}", "\t\t}"]


def _when_extension_overrides(body):
    """`body`, run when the object's extension class has the method. Looks it up on first use."""
    return [
        "\t\tif (_get_extension()) {",
        "\t\t\tif (unlikely(!_orblit_virtual_##m_name)) {",
        "\t\t\t    _orblit_virtual_init_method_ptr(_orblit_virtual_##m_name##_get_method_info().get_method_hash(), _orblit_virtual_##m_name, _orblit_virtual_##m_name##_sn);",
        "\t\t\t}",
        "\t\t\tif (_orblit_virtual_##m_name != reinterpret_cast<void*>(_INVALID_ORBLIT_VIRTUAL_FUNC_ADDR)) {",
        *body,
        "\t\t\t}",
        "\t\t}",
    ]


def _extension_call(signature):
    """Lines that pass the arguments to an extension by pointer and call it."""
    lines = []
    pointers = "nullptr"
    # The header has a few lines indented deeper than their place calls for. `extra` holds the
    # spare tabs for the next of them. Compilers ignore it.
    extra = "" if signature.count else "\t"
    if signature.count:
        encoded = [
            f"PtrToArg<m_type{n}>::EncodeT argval{n}; PtrToArg<m_type{n}>::encode(arg{n}, &argval{n});"
            for n in signature.numbers
        ]
        lines.append("\t\t\t\t" + encoded[0])
        lines += ["\t\t\t" + line for line in encoded[1:]]
        addresses = ", ".join(f"&argval{number}" for number in signature.numbers)
        lines.append(f"\t\t\tNativeExtensionConstTypePtr argptrs[{signature.count}] = {{ {addresses} }};")
        pointers = "reinterpret_cast<NativeExtensionConstTypePtr *>(argptrs)"

    result = "nullptr"
    store = []
    if signature.returns:
        lines.append(extra + "\t\t\t\tPtrToArg<m_ret>::EncodeT ret;")
        extra = ""
        result = "&ret"
        store = ["\t\t\t\t\tout_ret = (m_ret)ret;"]
    else:
        extra += "\t"
    after_call = "" if signature.returns else "\t"

    with_data = (
        f"_get_extension_instance(), &_orblit_virtual_##m_name##_sn, _orblit_virtual_##m_name, {pointers}, {result}"
    )
    return lines + [
        extra + "\t\t\t\tif (_get_extension()->call_virtual_with_data) {",
        f"\t\t\t\t\t_get_extension()->call_virtual_with_data({with_data});",
        *store,
        after_call + "\t\t\t\t} else {",
        f"\t\t\t\t\t((NativeExtensionClassCallVirtual)_orblit_virtual_##m_name)(_get_extension_instance(), {pointers}, {result});",
        *store,
        after_call + "\t\t\t\t}",
        "\t\t\t\treturn true;",
    ]


def _call_method(signature):
    """`_call`: true when a script or an extension ran the method."""
    parameters = [f"{kind} arg{number}" for number, kind in zip(signature.numbers, signature.types())]
    if signature.returns:
        parameters.append("m_ret &out_ret")
    qualifier = "const " if signature.const else ""

    lines = [
        f"\t_FORCE_INLINE_ bool _orblit_virtual_##m_name##_call({', '.join(parameters)}) {qualifier}{{",
        _NAME_LINE,
        *_script_call(signature),
        *_when_extension_overrides(_extension_call(signature)),
    ]
    if signature.required:
        lines.append("\t\tstatic bool _orblit_virtual_required_error_shown = false;")
        lines.append(
            "\t\t_orblit_virtual_print_required_error(this, _orblit_virtual_##m_name##_sn, _orblit_virtual_required_error_shown);"
        )
    if signature.returns:
        # Nothing wrote `out_ret` when control gets here, so a required method may warn about it.
        lines.append("\t\t(void)out_ret;")
    return lines + ["\t\treturn false;", "\t}"]


def _overridden_method():
    return [
        "\t_FORCE_INLINE_ bool _orblit_virtual_##m_name##_overridden() const {",
        _NAME_LINE,
        "\t\tScriptInstance *_script_instance = ((Object *)(this))->get_script_instance();",
        "\t\tif (_script_instance && _script_instance->has_method(_orblit_virtual_##m_name##_sn)) {",
        "\t\t\treturn true;",
        "\t\t}",
        *_when_extension_overrides(["\t\t\t\treturn true;"]),
        "\t\treturn false;",
        "\t}",
    ]


def _method_info(signature):
    flags = ["METHOD_FLAG_VIRTUAL"]
    if signature.const:
        flags.append("METHOD_FLAG_CONST")
    if signature.required:
        flags.append("METHOD_FLAG_VIRTUAL_REQUIRED")

    lines = [
        "\t_FORCE_INLINE_ static MethodInfo _orblit_virtual_##m_name##_get_method_info() {",
        "\t\tMethodInfo method_info;",
        "\t\tmethod_info.name = #m_name;",
        f"\t\tmethod_info.flags = {' | '.join(flags)};",
    ]
    if signature.returns:
        lines.append("\t\tmethod_info.return_val = GetTypeInfo<m_ret>::get_class_info();")
        lines.append("\t\tmethod_info.return_val_metadata = GetTypeInfo<m_ret>::METADATA;")
    if signature.count:
        lines.append(f"\t\t_orblit_virtual_set_method_info_args<{', '.join(signature.types())}>(method_info);")
    return lines + ["\t\treturn method_info;", "\t}"]


def _macro(signature):
    parameters = (["m_ret"] if signature.returns else []) + ["m_name", *signature.types()]
    lines = [
        f"#define {signature.macro_name()}({', '.join(parameters)})",
        "\tmutable void *_orblit_virtual_##m_name = nullptr;",
        *_call_method(signature),
        *_overridden_method(),
        *_method_info(signature),
    ]
    return "\\\n".join(lines) + "\n\n"


def run(target, source, env):
    text = _HEADER
    for count in range(_MAX_ARGUMENTS + 1):
        text += f"/* {count} Arguments */\n\n"
        for required, const, returns in itertools.product([False, True], repeat=3):
            text += _macro(_Signature(count, const, returns, required))

    with open(str(target[0]), "w", encoding="utf-8", newline="\n") as file:
        file.write(text)
