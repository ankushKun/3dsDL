#pragma once

#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

// A ZIP of files on the SD card, made as it is sent: stored, not compressed,
// so the console only reads, with each CRC worked out on the way and put
// after its file. Its exact size is known before the first byte, for a
// download's Content-Length.
namespace zipstream {

struct Entry {
    std::string name; // in the ZIP, '/'-separated; a folder's ends in '/'
    std::string path; // on the card; "" for a folder
    uint64_t size = 0;
};

// What a ZIP of paths holds: each file, and each folder with everything in
// it, named from its own name down. Names starting with '.' only with
// hidden. False, with error, when a path cannot be read.
bool collect(const std::vector<std::string> &paths, bool hidden,
             std::vector<Entry> &entries, std::string &error);

class Writer {
public:
    // time (seconds since 1970, as the console's clock counts) dates every
    // entry, as finding each file's own time would cost a folder search.
    Writer(std::vector<Entry> entries, int64_t time);
    ~Writer();
    Writer(const Writer &) = delete;
    Writer &operator=(const Writer &) = delete;

    uint64_t size() const { return size_; }
    bool zip64() const { return zip64_; }
    // Puts up to room of the next bytes in out. 0 once everything is out,
    // or when it failed: a file could not be read or no longer has the
    // size it was listed with.
    size_t read(char *out, size_t room);
    bool failed() const { return !error_.empty(); }
    const std::string &error() const { return error_; }

private:
    enum class Phase { Local, Data, Central, Trailer, Done };
    void fail(const std::string &why);

    std::vector<Entry> entries_;
    std::vector<uint64_t> offsets_; // each entry's local header
    std::vector<uint32_t> crcs_;
    uint16_t dosTime_ = 0;
    uint16_t dosDate_ = 0;
    uint64_t centralStart_ = 0;
    uint64_t centralSize_ = 0;
    uint64_t size_ = 0;
    bool zip64_ = false;

    Phase phase_ = Phase::Local;
    size_t index_ = 0;
    std::string pending_; // a header on its way out
    size_t pendingAt_ = 0;
    std::FILE *file_ = nullptr;
    uint64_t fileRead_ = 0;
    uint32_t crc_ = 0;
    uint64_t written_ = 0;
    std::string error_;
};

} // namespace zipstream
