#!/usr/bin/env python3
"""Makes the Ray Path Tracer plugin's Fab submission (1.0.0-rc4), and checks it against Fab's
technical requirements for code plugins (https://www.fab.com/technical-requirements, section
4.3.6 and 4.3.7, last updated 2026-09-21):

    integrations/unreal/make_fab_package.py --plugin <RayRenderer folder with RayCore staged>
        --engine 5.8 --version <tag> --out <zip>

The plugin folder is the release's (ray-<tag>-unreal-plugin.zip, RayCore built for Linux, Win64
and Mac) or a checkout's after stage_raycore.sh. The zip holds RayRenderer/ only: the descriptor
with "EngineVersion" (4.3.6.a) and the release's version, Resources/Icon128.png, and Source/ with
the module and RayCore under Source/ThirdParty with its licenses (4.3.7.3.d); no Binaries,
Intermediate or other local folders (4.3.7.3.a). It refuses to write the zip if a source or header
file lacks the publisher's copyright notice (4.3.6.1.b), a module lacks a PlatformAllowList
(4.3.6.b), a path is longer than 170 characters (4.3.7.3.c), the package holds an .exe or .msi
(4.3.6.1.e), or RayCore's licenses are missing. "FabURL" (4.3.6.c) is only known once the product
is made in the publisher portal: pass it with --fab-url for later versions.

Fab builds the binaries itself from this source with RunUAT BuildPlugin, for the engine versions
the product lists; check that it compiles without warnings with --build-with <engine dir>, which
runs BuildPlugin on the package (for the platforms that engine can build here).
"""
import argparse
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import zipfile

PUBLISHER = "Jeffrey R. Naujok"
NOTICE = re.compile(r"Copyright (19|20)\d\d " + re.escape(PUBLISHER))
ALLOWED_TOP = {"Config", "Content", "Resources", "Source", "RayRenderer.uplugin"}
LOCAL_FOLDERS = {"Binaries", "Build", "Intermediate", "Saved", "DerivedDataCache"}


def fail(problems):
    for problem in problems:
        print("fab: " + problem, file=sys.stderr)
    sys.exit(1)


def copy_plugin(source, target):
    def ignore(folder, names):
        return [n for n in names if n in LOCAL_FOLDERS or n.startswith(".")]
    shutil.copytree(source, target, ignore=ignore, symlinks=False)


def check(plugin):
    problems = []
    for name in os.listdir(plugin):
        if name not in ALLOWED_TOP:
            problems.append(f"{name} is not allowed at the plugin's top (4.3.7.3.a, b)")
    descriptor = json.load(open(os.path.join(plugin, "RayRenderer.uplugin")))
    if not re.fullmatch(r"5\.\d+\.0", descriptor.get("EngineVersion", "")):
        problems.append("the descriptor needs EngineVersion 5.x.0 (4.3.6.a)")
    for module in descriptor.get("Modules", []):
        if "PlatformAllowList" not in module and "PlatformDenyList" not in module:
            problems.append(f"module {module.get('Name')} has no PlatformAllowList (4.3.6.b)")
    root = os.path.dirname(plugin)
    third_party = os.path.join(plugin, "Source", "ThirdParty")
    for folder, _, files in os.walk(plugin):
        for name in files:
            path = os.path.join(folder, name)
            relative = os.path.relpath(path, root)
            if len(relative) > 170:
                problems.append(f"{relative} is longer than 170 characters (4.3.7.3.c)")
            if name.lower().endswith((".exe", ".msi")):
                problems.append(f"{relative}: no .exe or .msi (4.3.6.1.e)")
            if path.startswith(third_party):
                continue
            if name.endswith((".cpp", ".h", ".cs", ".inl")):
                with open(path, encoding="utf-8") as source:
                    head = source.read(400)
                if not NOTICE.search(head):
                    problems.append(f"{relative} has no copyright notice for {PUBLISHER} (4.3.6.1.b)")
    licenses = os.path.join(third_party, "RayCore", "licenses")
    for name in ("Ray_LICENSE.txt", "OpenImageDenoise_LICENSE.txt"):
        if not os.path.isfile(os.path.join(licenses, name)):
            problems.append(f"Source/ThirdParty/RayCore/licenses/{name} is missing (4.3.7.3.d)")
    lib = os.path.join(third_party, "RayCore", "lib")
    platforms = sorted(os.listdir(lib)) if os.path.isdir(lib) else []
    if not platforms:
        problems.append("no RayCore library is staged under Source/ThirdParty/RayCore/lib")
    if not os.path.isfile(os.path.join(plugin, "Resources", "Icon128.png")):
        problems.append("Resources/Icon128.png is missing")
    return problems, platforms


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--plugin", required=True, help="the RayRenderer folder, with RayCore staged")
    parser.add_argument("--engine", default="5.8", help="the engine version it is for (5.8)")
    parser.add_argument("--version", required=True, help="the release's version name (1.0.0-rc4)")
    parser.add_argument("--fab-url", default="", help="com.epicgames.launcher://ue/Fab/product/<id>, once known")
    parser.add_argument("--out", required=True, help="the zip to write")
    parser.add_argument("--require", default="", help="platforms whose RayCore must be there (Linux,Win64,Mac)")
    parser.add_argument("--build-with", default="", help="an engine folder to run BuildPlugin with")
    args = parser.parse_args()

    work = tempfile.mkdtemp(prefix="ray-fab-")
    try:
        plugin = os.path.join(work, "RayRenderer")
        copy_plugin(args.plugin, plugin)
        path = os.path.join(plugin, "RayRenderer.uplugin")
        descriptor = json.load(open(path))
        descriptor["VersionName"] = args.version
        descriptor["EngineVersion"] = args.engine + ".0"
        if args.fab_url:
            descriptor["FabURL"] = args.fab_url
        descriptor["DocsURL"] = "https://github.com/jnaujok/Ray/blob/main/docs/guide/unreal.md"
        descriptor["SupportURL"] = "https://github.com/jnaujok/Ray/issues"
        with open(path, "w") as out:
            json.dump(descriptor, out, indent="\t")
            out.write("\n")

        problems, platforms = check(plugin)
        for wanted in filter(None, args.require.split(",")):
            if wanted not in platforms:
                problems.append(f"RayCore for {wanted} is not staged")
        if problems:
            fail(problems)

        if args.build_with:
            package = os.path.join(work, "BuildPlugin")
            uat = os.path.join(args.build_with, "Engine", "Build", "BatchFiles", "RunUAT.sh")
            log = os.path.join(work, "buildplugin.log")
            with open(log, "w") as out:
                result = subprocess.run([uat, "BuildPlugin", "-Plugin=" + path, "-Package=" + package,
                                         "-HostPlatforms=Linux", "-TargetPlatforms=Linux", "-NoUBA"],
                                        stdout=out, stderr=subprocess.STDOUT)
            text = open(log, errors="replace").read()
            warnings = sorted({line.strip() for line in text.splitlines()
                               if re.search(r"(warning|error)( [A-Z]+\d+)?:", line) and "RayRenderer" in line})
            if result.returncode != 0 or warnings:
                print("\n".join(warnings[:40]) or text[-4000:], file=sys.stderr)
                fail([f"BuildPlugin failed or warned (exit {result.returncode}); log kept at {log}"])
            print(f"BuildPlugin built the package for Linux with {args.build_with}, no warnings")

        os.makedirs(os.path.dirname(os.path.abspath(args.out)), exist_ok=True)
        with zipfile.ZipFile(args.out, "w", zipfile.ZIP_DEFLATED) as archive:
            for folder, _, files in os.walk(plugin):
                for name in sorted(files):
                    full = os.path.join(folder, name)
                    archive.write(full, os.path.relpath(full, work))
        print(f"wrote {args.out}: RayRenderer for Unreal Engine {args.engine}, RayCore for {', '.join(platforms)}")
        shutil.rmtree(work, ignore_errors=True)
    except SystemExit:
        if not args.build_with:
            shutil.rmtree(work, ignore_errors=True)
        raise


if __name__ == "__main__":
    main()
