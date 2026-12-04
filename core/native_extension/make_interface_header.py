"""Writes `native_extension_interface.gen.h`, the C header an extension compiles against.

It is generated from `native_extension_interface.json`, which also serves other languages.
"""

import difflib
import json

import methods

_BUILTIN_TYPES = ["void", "int8_t", "uint8_t", "int16_t", "uint16_t", "int32_t", "uint32_t", "int64_t"]
_BUILTIN_TYPES += ["uint64_t", "size_t", "char", "char16_t", "char32_t", "wchar_t", "float", "double"]

# The keys of each kind of type: the required ones, then the optional ones.
_TYPE_KEYS = {
    "handle": (["name", "kind"], ["is_const", "is_uninitialized", "parent", "description"]),
    "alias": (["name", "kind", "type"], ["description"]),
    "enum": (["name", "kind", "values"], ["is_bitfield", "description"]),
    "function": (["name", "kind", "arguments"], ["return_value", "description"]),
    "struct": (["name", "kind", "members"], ["description"]),
}

_PREAMBLE = """\
#ifndef __cplusplus
#include <stddef.h>
#include <stdint.h>

typedef uint32_t char32_t;
typedef uint16_t char16_t;
#else
#include <cstddef>
#include <cstdint>

extern "C" {
#endif

"""

_EPILOGUE = """\
#ifdef __cplusplus
}
#endif
"""


class UnknownTypeError(Exception):
    def __init__(self, unknown, owner, item=None):
        used_for = f" for '{item}'" if item else ""
        super().__init__(f"Unknown type '{unknown}'{used_for} used in '{owner}'")


def _check_keys(data, required, optional=()):
    for key in data.keys():
        if key not in required and key not in optional:
            raise Exception(f"Found unknown key '{key}'")
    for key in required:
        if key not in data:
            raise Exception(f"Missing required key '{key}'")


def _check_new(name, declared, what):
    # Some compilers accept a repeated typedef, so it has to be caught here.
    if name in declared:
        raise Exception(f"Found duplicate {what} '{name}'")


def _check_formatting(text, data, path):
    """The JSON is edited by hand, so it must stay laid out as `json.dumps` lays it out."""
    expected = json.dumps(data, indent=4).splitlines()
    names = {"fromfile": "a/" + path, "tofile": "b/" + path}
    patch = list(difflib.unified_diff(text.splitlines(), expected, lineterm="", **names))
    if patch:
        print(" *** Apply this patch to fix: ***\n")
        print("\n".join(patch))
        raise Exception(f"Formatting issues in {path}")


def _check_use(type_name, declared, owner, item=None):
    """`type_name` must be declared by now. `void` counts only behind a pointer."""
    base = type_name.removeprefix("const ").removesuffix("*")
    if type_name in ["void", "const void"] or base not in declared:
        raise UnknownTypeError(type_name, owner, item)


def _check_uses(kind, entry, declared):
    """Check every type that `entry` names."""
    if kind == "alias":
        _check_use(entry["type"], declared, entry.get("name"))
    elif kind == "struct":
        for member in entry["members"]:
            _check_use(member["type"], declared, entry.get("name"), member.get("name"))
    elif kind == "function":
        for argument in entry["arguments"]:
            _check_use(argument["type"], declared, entry.get("name"), argument.get("name"))
        if "return_value" in entry:
            _check_use(entry["return_value"]["type"], declared, entry.get("name"))


def _declaration(type_name, name=None):
    """`type_name name` as C writes it, with the `*` of a pointer next to the name."""
    if type_name[-1] == "*":
        type_name = type_name[:-1] + " *"
    if not name:
        return type_name
    return type_name + name if type_name[-1] == "*" else f"{type_name} {name}"


def _write_comment(file, lines, indent=""):
    if len(lines) == 1:
        file.write(f"{indent}/* {lines[0]} */\n")
        return
    for index, line in enumerate(lines):
        start = " *" if index else "/*"
        file.write(f"{indent}{start}{' ' if line else ''}{line}\n")
    file.write(f"{indent} */\n")


def _write_fields(file, fields, required, line_of):
    """The body of an enum or a struct: each field under its comment."""
    for field in fields:
        _check_keys(field, required, ["description"])
        if "description" in field:
            _write_comment(file, field["description"], "\t")
        file.write(f"\t{line_of(field)}\n")


def _write_alias(file, entry):
    file.write(f"typedef {_declaration(entry['type'], entry['name'])};\n")


def _write_enum(file, entry):
    file.write("typedef enum {\n")
    _write_fields(file, entry["values"], ["name", "value"], lambda value: f"{value['name']} = {value['value']},")
    file.write(f"}} {entry['name']};\n\n")


def _write_struct(file, entry):
    file.write("typedef struct {\n")
    _write_fields(file, entry["members"], ["name", "type"], lambda m: f"{_declaration(m['type'], m['name'])};")
    file.write(f"}} {entry['name']};\n\n")


def _write_function(file, entry):
    """A function pointer type."""
    arguments = []
    for argument in entry.get("arguments", []):
        _check_keys(argument, ["type"], ["name", "description"])
        arguments.append(_declaration(argument["type"], argument.get("name")))
    pointer = f"(*{entry['name']})({', '.join(arguments)})"
    returned = entry["return_value"]["type"] if "return_value" in entry else "void"
    file.write(f"typedef {_declaration(returned, pointer)};\n")


_WRITERS = {"alias": _write_alias, "enum": _write_enum, "struct": _write_struct, "function": _write_function}


def _write_handle(file, entry, handles):
    """A handle is an untyped pointer. Its `parent` must be a handle declared before it."""
    if "parent" in entry and entry["parent"] not in handles:
        raise UnknownTypeError(entry["parent"], entry["name"])
    pointer = "const void*" if entry.get("is_const", False) else "void*"
    _write_alias(file, {"name": entry["name"], "type": pointer})
    handles.add(entry["name"])


def _write_type(file, entry, declared, handles):
    kind = entry["kind"]
    _check_uses(kind, entry, declared)

    name = entry["name"]
    if name in _BUILTIN_TYPES:
        raise Exception(f"Type '{name}' shadows a built-in type")
    _check_new(name, declared, "type")
    declared.add(name)

    if "description" in entry:
        _write_comment(file, entry["description"])
    if kind not in _TYPE_KEYS:
        raise Exception(f"Unknown kind of type: {kind}")
    _check_keys(entry, *_TYPE_KEYS[kind])

    if kind == "handle":
        _write_handle(file, entry, handles)
    else:
        _WRITERS[kind](file, entry)


def _interface_comment(entry):
    """The lines of the doc comment of one interface function."""
    name = entry["name"]
    lines = [f"@name {name}", f"@since {entry['since']}", "", entry["description"][0]]
    if len(entry["description"]) > 1:
        lines += ["", *entry["description"][1:]]

    if "arguments" in entry:
        lines.append("")
        for argument in entry["arguments"]:
            if "description" not in argument:
                raise Exception(f"Interface function {name} is missing docs for {argument['name']} argument")
            lines.append(f"@param {argument['name']} {' '.join(argument['description'])}")

    if "return_value" in entry:
        if "description" not in entry["return_value"]:
            raise Exception(f"Interface function {name} is missing docs for return value")
        lines += ["", f"@return {' '.join(entry['return_value']['description'])}"]

    if "see" in entry:
        lines += ["", *(f"@see {other}" for other in entry["see"])]
    return lines


def _write_interface(file, entry):
    """The doc comment and pointer type of one function an extension can ask the engine for."""
    lines = _interface_comment(entry)
    file.write("/**\n")
    file.writelines(f" * {line}\n" if line else " *\n" for line in lines)
    file.write(" */\n")

    camel_case = "".join(word.capitalize() for word in entry["name"].split("_"))
    _write_function(file, {**entry, "name": "NativeExtensionInterface" + camel_case})
    file.write("\n")


def run(target, source, env):
    path = str(source[0])
    buffer = methods.get_buffer(path)
    data = json.loads(buffer)
    _check_formatting(buffer.decode("utf-8"), data, path)
    _check_keys(data, ["_copyright", "$schema", "format_version", "types", "interface"])

    with methods.generated_wrapper(str(target[0])) as file:
        file.write(_PREAMBLE)

        declared = set(_BUILTIN_TYPES)
        handles = set()
        for entry in data["types"]:
            _write_type(file, entry, declared, handles)

        functions = set()
        for entry in data["interface"]:
            _check_uses("function", entry, declared)
            required = ["name", "arguments", "since", "description"]
            _check_keys(entry, required, ["return_value", "see", "legacy_type_name"])
            _check_new(entry["name"], functions, "interface function")
            functions.add(entry["name"])
            _write_interface(file, entry)

        file.write(_EPILOGUE)
