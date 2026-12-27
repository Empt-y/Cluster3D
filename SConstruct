#!/usr/bin/env python
import os

ARGUMENTS.setdefault("api_version", "4.6")
env = SConscript("godot-cpp/SConstruct")

env.Append(CPPPATH=["src/"])
sources = Glob("src/*.cpp")

# Add the test suite to debug builds. See tests/tests.h
if env["target"] != "template_release":
    env.Append(CPPPATH=["tests/"])
    env.Append(CPPDEFINES=["CLUSTER3D_TESTS"])
    sources += Glob("tests/*.cpp")

cache_path = os.environ.get("SCONS_CACHE")
if cache_path:
    CacheDir(cache_path)

# Put the class reference in the editor's help
if env["target"] in ["editor", "template_debug"]:
    sources.append(env.GodotCPPDocData("src/gen/doc_data.gen.cpp", source=Glob("doc_classes/*.xml")))

bin_path = "project/addons/cluster_3d/bin"
target = "release" if env["target"] == "template_release" else "debug"
if env["platform"] == "macos":
    path = "{0}/libcluster_3d.macos.{1}.framework/cluster_3d.macos.{1}".format(bin_path, target)
else:
    path = "{}/libcluster_3d.{}.{}.{}{}".format(bin_path, env["platform"], target, env["arch"], env["SHLIBSUFFIX"])
Default(env.SharedLibrary(path, source=sources))
