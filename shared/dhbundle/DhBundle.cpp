#include "DhBundle.h"

#include <cstdio>
#include <cstdlib>

#if defined(__APPLE__) || defined(__linux__)
    #include <climits>
    #include <dlfcn.h>
#endif

namespace dhbundle
{

namespace
{
std::string parentOf (const std::string& path)
{
    const auto slash = path.find_last_of ('/');
    return slash == std::string::npos ? std::string() : path.substr (0, slash);
}

std::string nameOf (const std::string& path)
{
    const auto slash = path.find_last_of ('/');
    return slash == std::string::npos ? path : path.substr (slash + 1);
}

bool endsWith (const std::string& s, const std::string& tail)
{
    return s.size() >= tail.size() && s.compare (s.size() - tail.size(), tail.size(), tail) == 0;
}
} // namespace

std::string resourcesFolderForBinary (const std::string& binaryPath)
{
    // <bundle>/Contents/MacOS/<name> (macOS) or <bundle>/Contents/<arch>-linux/<name>.so (Linux VST3).
    const std::string codeFolder = parentOf (binaryPath);
    const std::string contents = parentOf (codeFolder);
    const std::string codeName = nameOf (codeFolder);
    if (codeFolder.empty() || contents.empty() || nameOf (contents) != "Contents")
        return {};
    if (codeName != "MacOS" && ! endsWith (codeName, "-linux"))
        return {};
    return contents + "/Resources";
}

std::string resourcesFolderOf (const void* addressInCode)
{
#if defined(__APPLE__) || defined(__linux__)
    Dl_info info {};
    if (addressInCode == nullptr || dladdr (addressInCode, &info) == 0 || info.dli_fname == nullptr)
        return {};
    std::string path (info.dli_fname);
    // The path the binary was loaded by: made absolute and without symlinks where it can be.
    char resolved[PATH_MAX];
    if (realpath (path.c_str(), resolved) != nullptr)
        path = resolved;
    return resourcesFolderForBinary (path);
#else
    (void) addressInCode;
    return {};
#endif
}

FileFolder::FileFolder (std::string f) : folder (std::move (f)) {}

const void* FileFolder::find (const std::string& name, std::size_t& size)
{
    size = 0;
    if (folder.empty() || name.empty() || name == "." || name == ".." || name.find_first_of ("/\\") != std::string::npos)
        return nullptr;
    const std::lock_guard<std::mutex> guard (lock);
    auto it = files.find (name);
    if (it == files.end())
    {
        std::shared_ptr<const std::vector<std::uint8_t>> bytes;
        if (std::FILE* f = std::fopen ((folder + "/" + name).c_str(), "rb"))
        {
            std::vector<std::uint8_t> data;
            std::uint8_t buffer[65536];
            std::size_t n = 0;
            bool failed = false;
            while ((n = std::fread (buffer, 1, sizeof buffer, f)) > 0)
                data.insert (data.end(), buffer, buffer + n);
            failed = std::ferror (f) != 0;
            std::fclose (f);
            if (! failed)
                bytes = std::make_shared<const std::vector<std::uint8_t>> (std::move (data));
        }
        it = files.emplace (name, std::move (bytes)).first;
    }
    if (it->second == nullptr)
        return nullptr;
    size = it->second->size();
    // An empty file: a valid pointer, size 0.
    static const std::uint8_t none = 0;
    return it->second->empty() ? &none : it->second->data();
}

} // namespace dhbundle
