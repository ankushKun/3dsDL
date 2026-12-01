#pragma once

#include <cstdint>
#include <string>
#include <vector>

// Homebrew apps on the SD card, as the Homebrew Launcher finds them.
namespace homebrew {

struct File {
    std::string path; // "sdmc:/3ds/ftpd/ftpd.3dsx"
    uint64_t size = 0;
};

// The .3dsx files in folder ("sdmc:/3ds/") and in its folders one level
// down, sorted by path ignoring case. Hidden entries are left out. Each
// folder is listed once, with the sizes its listing gives.
std::vector<File> find(const std::string &folder);

} // namespace homebrew
