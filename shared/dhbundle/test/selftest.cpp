// dhbundle_selftest [LIBRARY]: the bundle rule on paths; the test library copied into a fake VST3 bundle and
// loaded, finding that bundle's resources folder from its own code; the program itself (not in a bundle)
// finding none; FileFolder reading, keeping and refusing files. Exit status 1 on a failure.
#include "DhBundle.h"

#include <climits>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dlfcn.h>
#include <fstream>
#include <string>
#include <sys/stat.h>
#include <unistd.h>

namespace
{
int failures = 0;

void check (bool ok, const std::string& what)
{
    std::printf ("  %s %s\n", ok ? "ok  " : "FAIL", what.c_str());
    if (! ok)
        ++failures;
}

bool copyFile (const std::string& from, const std::string& to)
{
    std::ifstream in (from, std::ios::binary);
    if (! in.is_open())
        return false;
    std::ofstream out (to, std::ios::binary);
    out << in.rdbuf();
    return out.good();
}

void writeFile (const std::string& path, const std::string& text)
{
    std::ofstream (path, std::ios::binary) << text;
}

std::string real (const std::string& p)
{
    char r[PATH_MAX];
    return realpath (p.c_str(), r) != nullptr ? std::string (r) : p;
}
} // namespace

int main (int argc, char** argv)
{
#ifdef DHBUNDLE_TESTLIB
    const std::string library = argc > 1 ? argv[1] : DHBUNDLE_TESTLIB;
#else
    if (argc != 2)
    {
        std::printf ("usage: dhbundle_selftest TEST_LIBRARY\n");
        return 2;
    }
    const std::string library = argv[1];
#endif
    std::printf ("dhbundle self-test\n");

    // The rule on paths.
    using dhbundle::resourcesFolderForBinary;
    check (resourcesFolderForBinary ("/L/Audio/Plug-Ins/VST3/C.vst3/Contents/MacOS/C") == "/L/Audio/Plug-Ins/VST3/C.vst3/Contents/Resources",
           "a macOS VST3's binary: its bundle's Contents/Resources");
    check (resourcesFolderForBinary ("/L/Components/C.component/Contents/MacOS/C") == "/L/Components/C.component/Contents/Resources",
           "an AU's binary: its own bundle's Contents/Resources");
    check (resourcesFolderForBinary ("/home/u/.vst3/C.vst3/Contents/x86_64-linux/C.so") == "/home/u/.vst3/C.vst3/Contents/Resources",
           "a Linux VST3's binary: its bundle's Contents/Resources");
    check (resourcesFolderForBinary ("/usr/bin/tool").empty() && resourcesFolderForBinary ("C").empty()
               && resourcesFolderForBinary ("/x/MacOS/C").empty() && resourcesFolderForBinary ("/x/Contents/lib/C").empty(),
           "a binary outside a bundle: none");

    // The program itself is not in a bundle.
    check (dhbundle::resourcesFolderOf (reinterpret_cast<const void*> (&main)).empty(), "this program, not in a bundle: none");
    check (dhbundle::resourcesFolderOf (nullptr).empty(), "no address: none");

    // The library in a fake bundle.
    char tmpl[] = "/tmp/dhbundle.XXXXXX";
    const char* tmp = mkdtemp (tmpl);
    if (tmp == nullptr)
    {
        std::printf ("FAIL: no temporary folder\n");
        return 1;
    }
    const std::string bundle = std::string (tmp) + "/Fake.vst3";
#if defined(__APPLE__)
    const std::string codeFolder = bundle + "/Contents/MacOS";
    const std::string binary = codeFolder + "/Fake";
#else
    const std::string codeFolder = bundle + "/Contents/x86_64-linux";
    const std::string binary = codeFolder + "/Fake.so";
#endif
    mkdir (bundle.c_str(), 0755);
    mkdir ((bundle + "/Contents").c_str(), 0755);
    mkdir (codeFolder.c_str(), 0755);
    mkdir ((bundle + "/Contents/Resources").c_str(), 0755);
    mkdir ((bundle + "/Contents/Resources/presets").c_str(), 0755);
    check (copyFile (library, binary), "the test library copied into " + binary);
    writeFile (bundle + "/Contents/Resources/presets/a.bake.pack", "PACK-A");
    writeFile (bundle + "/Contents/Resources/presets/empty.bake.pack", "");
    void* lib = dlopen (binary.c_str(), RTLD_NOW | RTLD_LOCAL);
    check (lib != nullptr, std::string ("the library loads") + (lib == nullptr ? std::string (": ") + dlerror() : std::string()));
    std::string where;
    if (lib != nullptr)
        if (auto* fn = reinterpret_cast<const char* (*) ()> (dlsym (lib, "dhbundle_test_where")))
            where = fn();
    check (where == real (bundle + "/Contents/Resources"), "its code finds its bundle's resources folder: \"" + where + "\"");

    // FileFolder.
    dhbundle::FileFolder folder (where + "/presets");
    std::size_t n = 99;
    const void* a = folder.find ("a.bake.pack", n);
    check (a != nullptr && n == 6 && std::memcmp (a, "PACK-A", 6) == 0, "a file's bytes and size");
    writeFile (bundle + "/Contents/Resources/presets/a.bake.pack", "CHANGED");
    std::size_t n2 = 0;
    const void* a2 = folder.find ("a.bake.pack", n2);
    check (a2 == a && n2 == 6, "asked again: the same bytes, kept (read once)");
    std::size_t ne = 99;
    const void* e = folder.find ("empty.bake.pack", ne);
    check (e != nullptr && ne == 0, "an empty file: a pointer and size 0");
    std::size_t nm = 99;
    check (folder.find ("missing.bake.pack", nm) == nullptr && nm == 0, "a missing file: null, size 0");
    std::size_t nr = 99;
    check (folder.find ("../presets/a.bake.pack", nr) == nullptr && folder.find ("..", nr) == nullptr && folder.find ("", nr) == nullptr
               && nr == 0,
           "a name with a folder, \"..\" or nothing: refused");
    dhbundle::FileFolder none ("");
    std::size_t nn = 99;
    check (none.find ("a.bake.pack", nn) == nullptr && nn == 0, "an empty folder path: no files");

    if (lib != nullptr)
        dlclose (lib);
    std::remove ((bundle + "/Contents/Resources/presets/a.bake.pack").c_str());
    std::remove ((bundle + "/Contents/Resources/presets/empty.bake.pack").c_str());
    std::remove (binary.c_str());
    for (const auto& d : { bundle + "/Contents/Resources/presets", bundle + "/Contents/Resources", codeFolder, bundle + "/Contents", bundle,
                           std::string (tmp) })
        rmdir (d.c_str());

    std::printf (failures == 0 ? "dhbundle self-test: every check passed\n" : "dhbundle self-test: %d FAILED\n", failures);
    return failures == 0 ? 0 : 1;
}
