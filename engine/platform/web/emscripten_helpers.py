import json
import os

from SCons.Util import WhereIs

from platform_helpers import get_build_version


def run_closure_compiler(target, source, env, for_signature):
    closure_bin = os.path.join(
        os.path.dirname(WhereIs("emcc")),
        "node_modules",
        ".bin",
        "google-closure-compiler",
    )
    cmd = [WhereIs("node"), closure_bin]
    cmd.extend(["--compilation_level", "ADVANCED_OPTIMIZATIONS"])
    for allow in ["header", "callback"]:
        cmd.extend(["--extra_annotation_name", allow])
    if env["warnings"] != "none":
        if env["werror"]:
            cmd.append("--jscomp_error='*'")
        else:
            cmd.append("--jscomp_warning='*'")
    for f in env["JSEXTERNS"]:
        cmd.extend(["--externs", f.get_abspath()])
    for f in source:
        cmd.extend(["--js", f.get_abspath()])
    cmd.extend(["--js_output_file", target[0].get_abspath()])
    return " ".join(cmd)


def create_engine_file(env, target, source, externs, threads_enabled):
    if env["use_closure_compiler"]:
        return env.BuildJS(target, source, JSEXTERNS=externs)
    subst_dict = {"___ORBLIT_THREADS_ENABLED": "true" if threads_enabled else "false"}
    return env.Substfile(target=target, source=[env.File(s) for s in source], SUBST_DICT=subst_dict)


def create_template_zip(env, js, wasm, side):
    binary_name = "orblit.editor" if env.editor_build else "orblit"
    zip_dir = env.Dir(env.GetTemplateZipPath())
    in_files = [
        js,
        wasm,
        "#engine/platform/web/js/libs/audio.worklet.js",
        "#engine/platform/web/js/libs/audio.position.worklet.js",
    ]
    out_files = [
        zip_dir.File(binary_name + ".js"),
        zip_dir.File(binary_name + ".wasm"),
        zip_dir.File(binary_name + ".audio.worklet.js"),
        zip_dir.File(binary_name + ".audio.position.worklet.js"),
    ]
    # Dynamic linking (extensions) specific.
    if env["dlink_enabled"]:
        in_files.append(side)  # Side wasm (contains the actual Orblit code).
        out_files.append(zip_dir.File(binary_name + ".side.wasm"))

    service_worker = "#dist/html/service-worker.js"
    if env.editor_build:
        # HTML
        html = "#dist/html/editor.html"
        cache = [
            "orblit.editor.html",
            "orblit.editor.iframe.html",
            "offline.html",
            "orblit.editor.js",
            "orblit.editor.audio.worklet.js",
            "orblit.editor.audio.position.worklet.js",
            "logo.svg",
            "favicon.png",
            "inter-regular.woff2",
            "inter-bold.woff2",
        ]
        opt_cache = ["orblit.editor.wasm"]

        env["ORBLIT_WEB_FILESIZES"] = lambda: json.dumps({"orblit.editor.wasm": wasm.get_size()})
        subst_dict = {
            "___ORBLIT_VERSION___": get_build_version(False),
            "___ORBLIT_NAME___": "OrblitEngine",
            "___ORBLIT_CACHE___": json.dumps(cache),
            "___ORBLIT_OPT_CACHE___": json.dumps(opt_cache),
            "___ORBLIT_OFFLINE_PAGE___": "offline.html",
            "___ORBLIT_THREADS_ENABLED___": "true" if env["threads"] else "false",
            "___ORBLIT_ENSURE_CROSSORIGIN_ISOLATION_HEADERS___": "true",
        }
        subst_dict_sizes = dict(subst_dict)
        subst_dict_sizes["___ORBLIT_EDITOR_FILESIZES___"] = "${ORBLIT_WEB_FILESIZES()}"
        html = env.Substfile(target="#bin/orblit${PROGSUFFIX}.html", source=html, SUBST_DICT=subst_dict_sizes)
        env.Depends(html, wasm)
        in_files.append(html)
        out_files.append(zip_dir.File(binary_name + ".html"))
        iframe = env.Textfile(
            target="#bin/orblit${PROGSUFFIX}.iframe.html",
            source='<!DOCTYPE html>\n<html lang="en"><head><title></title></head></html>',
        )
        in_files.append(iframe)
        out_files.append(zip_dir.File(binary_name + ".iframe.html"))
        # And logo/favicon
        in_files.append("#dist/html/logo.svg")
        out_files.append(zip_dir.File("logo.svg"))
        in_files.append("#dist/logo/icon.png")
        out_files.append(zip_dir.File("favicon.png"))
        # PWA
        service_worker = env.Substfile(
            target="#bin/orblit${PROGSUFFIX}.service.worker.js",
            source=service_worker,
            SUBST_DICT=subst_dict,
        )
        in_files.append(service_worker)
        out_files.append(zip_dir.File("service.worker.js"))
        in_files.append("#dist/html/manifest.json")
        out_files.append(zip_dir.File("manifest.json"))
        in_files.append("#dist/html/offline.html")
        out_files.append(zip_dir.File("offline.html"))
        in_files.append("#external_libs/fonts/Inter_Regular.woff2")
        out_files.append(zip_dir.File("inter-regular.woff2"))
        in_files.append("#external_libs/fonts/Inter_Bold.woff2")
        out_files.append(zip_dir.File("inter-bold.woff2"))
    else:
        # HTML
        in_files.append("#dist/html/full-size.html")
        out_files.append(zip_dir.File(binary_name + ".html"))
        in_files.append(service_worker)
        out_files.append(zip_dir.File(binary_name + ".service.worker.js"))
        in_files.append("#dist/html/offline-export.html")
        out_files.append(zip_dir.File("orblit.offline.html"))
        in_files.append("#engine/platform/web/dotnet/game.mjs")
        out_files.append(zip_dir.File("orblit.game.mjs"))

    zip_files = env.NoCache(env.InstallAs(out_files, in_files))
    env.NoCache(
        env.Zip(
            "#bin/orblit",
            zip_files,
            ZIPROOT=zip_dir,
            ZIPSUFFIX="${PROGSUFFIX}${ZIPSUFFIX}",
        )
    )


def get_template_zip_path(env):
    return "#bin/.web_zip"


def add_js_libraries(env, libraries):
    env.Append(JS_LIBS=env.File(libraries))


def add_js_pre(env, js_pre):
    env.Append(JS_PRE=env.File(js_pre))


def add_js_post(env, js_post):
    env.Append(JS_POST=env.File(js_post))


def add_js_externs(env, externs):
    env.Append(JS_EXTERNS=env.File(externs))
