#include "../check.hpp"
#include "../support.hpp"

#include "fs_util.hpp"
#include "homebrew.hpp"

#include <string>
#include <vector>

TEST("homebrew: the .3dsx files the Homebrew Launcher lists")
{
    TempDir root;
    const std::string apps = root.path() + "3ds/";
    CHECK(fs::makeDirectories(apps + "Checkpoint/"));
    CHECK(fs::makeDirectories(apps + "ftpd/deeper/"));
    CHECK(fs::makeDirectories(apps + ".hidden/"));
    CHECK(fs::writeFile(apps + "loose.3dsx", "123"));
    CHECK(fs::writeFile(apps + "Checkpoint/Checkpoint.3DSX", "4567"));
    CHECK(fs::writeFile(apps + "Checkpoint/config.json", "{}"));
    CHECK(fs::writeFile(apps + "ftpd/ftpd.3dsx", "89"));
    // Two folders down, hidden, or not an app: none of these.
    CHECK(fs::writeFile(apps + "ftpd/deeper/old.3dsx", "x"));
    CHECK(fs::writeFile(apps + ".hidden/secret.3dsx", "x"));
    CHECK(fs::writeFile(apps + "._loose.3dsx", "x"));
    CHECK(fs::writeFile(apps + "notes.txt", "x"));

    const std::vector<homebrew::File> found = homebrew::find(apps);
    CHECK_EQ(found.size(), static_cast<size_t>(3));
    std::vector<std::string> paths;
    for (const homebrew::File &file : found) {
        paths.push_back(file.path);
    }
    CHECK(paths == std::vector<std::string>({apps + "Checkpoint/Checkpoint.3DSX",
                                             apps + "ftpd/ftpd.3dsx",
                                             apps + "loose.3dsx"}));
    CHECK_EQ(found[0].size, static_cast<uint64_t>(4));
    CHECK(homebrew::find(root.path() + "missing/").empty());
}
