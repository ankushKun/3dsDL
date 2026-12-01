#include "homebrew.hpp"

#include "fs_util.hpp"
#include "text.hpp"

#include <algorithm>

namespace homebrew {

std::vector<File> find(const std::string &folder)
{
    const std::string root =
        folder.empty() || folder.back() == '/' ? folder : folder + "/";
    std::vector<File> found;
    const auto take = [&found](const std::string &in, const fs::Entry &entry) {
        if (!entry.folder && text::endsWithNoCase(entry.name, ".3dsx")) {
            found.push_back({in + entry.name,
                             entry.size > 0 ? static_cast<uint64_t>(entry.size) : 0});
        }
    };
    bool ok = false;
    for (const fs::Entry &entry : fs::listEntries(root, &ok, false, false)) {
        if (entry.folder) {
            const std::string inside = root + entry.name + "/";
            for (const fs::Entry &file : fs::listEntries(inside, &ok, false, false)) {
                take(inside, file);
            }
        } else {
            take(root, entry);
        }
    }
    std::sort(found.begin(), found.end(), [](const File &a, const File &b) {
        return text::lower(a.path) < text::lower(b.path);
    });
    return found;
}

} // namespace homebrew
