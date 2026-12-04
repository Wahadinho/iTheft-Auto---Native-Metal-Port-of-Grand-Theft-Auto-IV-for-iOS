#!/usr/bin/env python3
"""Packs the engine bundle for reliberty-builder (issue #75; run by container-build.sh --bundle).

The bundle is everything the player's machine needs besides a compiler and the game files: the
engine and its libraries, the code-generation tools, the recomp configuration, the headers the
generated code includes, and manifest.toml with the command templates to compile the generated
code and link the game. Both templates come from the build's own commands (compile_commands.json
for the placeholder recomp/bundle_probe.cpp, `ninja -t commands` for the never-built executable),
with build-tree paths replaced by placeholders:

  {bundle}   this bundle            {gen}      the code generated from the player's default.xex
  {source}   one generated file     {object}   its object file
  {objects}  all object files       {output}   the executable

Paths the rewriting does not know stop the script, so a change to the build is noticed here.
"""
import argparse
import json
import os
import shlex
import shutil
import subprocess
import sys

parser = argparse.ArgumentParser()
parser.add_argument("--build", required=True, help="the RELIBERTY_ENGINE_BUNDLE build directory")
parser.add_argument("--out", required=True)
parser.add_argument("--preset", required=True)
parser.add_argument("--host-bin", required=True, help="XenonRecomp, XenosRecomp, xex_tool, reliberty-builder")
parser.add_argument("--dxc", required=True, help="XenosRecomp's dxc-bin directory")
parser.add_argument("--src", required=True, help="the repository")
args = parser.parse_args()

build = os.path.abspath(args.build)
out = os.path.abspath(args.out)
src = os.path.abspath(args.src)
windows = args.preset.startswith("windows-")


def fail(message):
    sys.exit(f"make_bundle.py: {message}")


def copy(source, target):
    target = os.path.join(out, target)
    os.makedirs(os.path.dirname(target), exist_ok=True)
    shutil.copy2(source, target)


def copy_headers(source_dir, target_dir):
    for root, _, files in os.walk(source_dir):
        for name in files:
            if name.endswith(".h"):
                path = os.path.join(root, name)
                copy(path, os.path.join(target_dir, os.path.relpath(path, source_dir)))


shutil.rmtree(out, ignore_errors=True)
os.makedirs(out)

# --- Compile template: the placeholder's command, with the generated directory and the headers
# it includes mapped into the bundle.
probe = [e for e in json.load(open(os.path.join(build, "compile_commands.json"))) if e["file"].endswith("recomp/bundle_probe.cpp")]
if len(probe) != 1:
    fail("no compile command for recomp/bundle_probe.cpp")
includes = {
    os.path.join(build, "recomp/bundle-generated"): "{gen}",
    os.path.join(src, "recomp"): "{bundle}/include/recomp",
    os.path.join(src, "recomp/shader"): "{bundle}/include/recomp/shader",
    os.path.join(src, "tools/XenonRecomp/thirdparty/simde"): "{bundle}/include/simde",
}
compile_args = shlex.split(probe[0]["command"])
compile_command = [os.path.basename(compile_args[0])]
i = 1
while i < len(compile_args):
    arg = compile_args[i]
    if arg in ("-o", "-c", "-MF", "-MT", "-MQ"):
        i += 2
        continue
    if arg in ("-MD", "-MMD"):
        i += 1
        continue
    if arg.startswith("-I"):
        path = os.path.normpath(arg[2:])
        if path not in includes:
            fail(f"unknown include directory in the compile command: {path}")
        arg = "-I" + includes[path]
    elif src in arg or build in arg:
        fail(f"build-tree path in the compile command: {arg}")
    compile_command.append(arg)
    i += 1
compile_command += ["-c", "{source}", "-o", "{object}"]
copy(os.path.join(src, "recomp/shader/shader_cache.h"), "include/recomp/shader/shader_cache.h")
copy_headers(os.path.join(src, "tools/XenonRecomp/thirdparty/simde"), "include/simde")

# --- Link template: the executable's command; archives from the build tree go into lib/.
commands = subprocess.run(["ninja", "-C", build, "-t", "commands", "src/" + ("reliberty.exe" if windows else "reliberty")],
                          check=True, capture_output=True, text=True).stdout.splitlines()
link_args = shlex.split(commands[-1])
if link_args[:2] == [":", "&&"]:
    link_args = link_args[2:]
if link_args[-2:] == ["&&", ":"]:
    link_args = link_args[:-2]
link_command = [os.path.basename(link_args[0])]
libraries = {}
i = 1
while i < len(link_args):
    arg = link_args[i]
    nxt = link_args[i + 1] if i + 1 < len(link_args) else ""
    if arg == "-Xlinker" and nxt.startswith("--dependency-file="):
        i += 2
        continue
    if arg == "-o":
        link_command += ["-o", "{output}"]
        i += 2
        continue
    if arg.endswith("reliberty.cpp.o") or arg.endswith("reliberty.cpp.obj"):
        i += 1
        continue
    if os.path.basename(arg) in ("libreliberty_recomp.a", "reliberty_recomp.lib"):
        link_command.append("{objects}")
        i += 1
        continue
    if arg.endswith(".a") or arg.endswith(".lib"):
        path = arg if os.path.isabs(arg) else os.path.join(build, arg)
        if not path.startswith(build):
            fail(f"archive outside the build tree in the link command: {arg}")
        name = os.path.basename(path)
        if name in libraries and libraries[name] != path:
            fail(f"two archives named {name}")
        libraries[name] = path
        copy(path, os.path.join("lib", name))
        link_command.append("{bundle}/lib/" + name)
        i += 1
        continue
    if os.path.isabs(arg) and ".so" in os.path.basename(arg):
        # A system library by path (CMake's find_package): by name, so the player's own copy is used.
        name = os.path.basename(arg)
        link_command.append("-l" + name[3:name.index(".so")])
        i += 1
        continue
    if src in arg or build in arg:
        fail(f"build-tree path in the link command: {arg}")
    link_command.append(arg)
    i += 1
if "{objects}" not in link_command:
    fail("reliberty_recomp is not in the link command")

# --- Tools, recomp configuration, the engine's ppc_config.h (the ABI check).
host_bin = os.path.abspath(args.host_bin)
exe = ".exe" if windows else ""
for tool in ("XenonRecomp", "XenosRecomp", "xex_tool"):
    copy(os.path.join(host_bin, tool + exe), os.path.join("tools", tool + exe))
copy(os.path.join(host_bin, "reliberty-builder" + exe), "reliberty-builder" + exe)
dxc = os.path.abspath(args.dxc)
for name in ("libdxcompiler.so", "libdxil.so"):
    copy(os.path.join(dxc, "lib/x64", name), os.path.join("tools/lib", name))
copy(os.path.join(src, "recomp/config/gta4.toml"), "recomp/gta4.toml")
copy(os.path.join(src, "recomp/config/gta4_switch_tables.toml"), "recomp/gta4_switch_tables.toml")
copy(os.path.join(src, "tools/XenonRecomp/XenonUtils/ppc_context.h"), "recomp/ppc_context.h")
copy(os.path.join(src, "tools/XenosRecomp/XenosRecomp/shader_common.h"), "recomp/shader_common.h")
copy(os.path.join(src, "recomp/config/ppc_config.h"), "include/ppc/ppc_config.h")

xex_sha1 = [line.strip() for line in open(os.path.join(src, "recomp/config/supported-xex.txt"))
            if line.strip() and not line.startswith("#")]
commit = subprocess.run(["git", "-C", src, "describe", "--always", "--dirty"], capture_output=True, text=True).stdout.strip()


def toml_array(items):
    return "[\n" + "".join(f"    {json.dumps(item)},\n" for item in items) + "]"


manifest = f"""# reliberty engine bundle (tools/build/make_bundle.py). Paths are relative to this folder.
[bundle]
preset = {json.dumps(args.preset)}
commit = {json.dumps(commit)}

[game]
xex_sha1 = {toml_array(xex_sha1)}

[compile]
command = {toml_array(compile_command)}

[link]
output = {json.dumps("reliberty" + exe)}
command = {toml_array(link_command)}

[files]
xenon_recomp = "tools/XenonRecomp{exe}"
xenos_recomp = "tools/XenosRecomp{exe}"
xex_tool = "tools/xex_tool{exe}"
tool_libraries = "tools/lib"
recomp_config = "recomp/gta4.toml"
switch_tables = "recomp/gta4_switch_tables.toml"
context_template = "recomp/ppc_context.h"
shader_common = "recomp/shader_common.h"
ppc_config = "include/ppc/ppc_config.h"
"""
open(os.path.join(out, "manifest.toml"), "w").write(manifest)

size = sum(os.path.getsize(os.path.join(root, name)) for root, _, files in os.walk(out) for name in files)
print(f"make_bundle.py: {out} ({size / 1e6:.0f} MB, {len(libraries)} archives)")
