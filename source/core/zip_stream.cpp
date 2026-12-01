#include "zip_stream.hpp"

#include "fs_util.hpp"

#include <zlib.h>

#include <algorithm>
#include <cstring>
#include <ctime>

namespace zipstream {
namespace {

constexpr uint32_t Max32 = 0xFFFFFFFFu;
constexpr uint16_t FlagSizesAfter = 0x0008; // CRC and sizes follow the data
constexpr uint16_t FlagUtf8 = 0x0800;
constexpr size_t LocalHeader = 30;
constexpr size_t Descriptor = 16;
constexpr size_t CentralHeader = 46;
constexpr size_t Zip64Offset = 12; // the extra field with just the offset
constexpr size_t Zip64End = 56;
constexpr size_t Zip64Locator = 20;
constexpr size_t End = 22;

void put16(std::string &out, uint16_t value)
{
    out += static_cast<char>(value & 0xFF);
    out += static_cast<char>(value >> 8);
}

void put32(std::string &out, uint32_t value)
{
    put16(out, static_cast<uint16_t>(value & 0xFFFF));
    put16(out, static_cast<uint16_t>(value >> 16));
}

void put64(std::string &out, uint64_t value)
{
    put32(out, static_cast<uint32_t>(value & Max32));
    put32(out, static_cast<uint32_t>(value >> 32));
}

bool isFolder(const Entry &entry)
{
    return !entry.name.empty() && entry.name.back() == '/';
}

bool walk(const std::string &folder, const std::string &prefix, bool hidden,
          std::vector<Entry> &entries, std::string &error)
{
    bool ok = false;
    const std::vector<fs::Entry> listed = fs::listEntries(folder, &ok, hidden, false);
    if (!ok) {
        error = "Could not read " + folder + ".";
        return false;
    }
    for (const fs::Entry &item : listed) {
        if (item.folder) {
            entries.push_back({prefix + item.name + "/", "", 0});
            if (!walk(folder + item.name + "/", prefix + item.name + "/", hidden,
                      entries, error)) {
                return false;
            }
        } else {
            entries.push_back({prefix + item.name, folder + item.name,
                               item.size > 0 ? static_cast<uint64_t>(item.size) : 0});
        }
    }
    return true;
}

} // namespace

bool collect(const std::vector<std::string> &paths, bool hidden,
             std::vector<Entry> &entries, std::string &error)
{
    entries.clear();
    for (std::string path : paths) {
        while (path.size() > 1 && path.back() == '/') {
            path.pop_back();
        }
        const std::string name = path.substr(path.find_last_of('/') + 1);
        if (fs::directoryExists(path)) {
            entries.push_back({name + "/", "", 0});
            if (!walk(path + "/", name + "/", hidden, entries, error)) {
                return false;
            }
            continue;
        }
        const int64_t size = fs::fileSize(path);
        if (size < 0) {
            error = name + " is not there any more.";
            return false;
        }
        entries.push_back({name, path, static_cast<uint64_t>(size)});
    }
    return true;
}

Writer::Writer(std::vector<Entry> entries, int64_t time)
    : entries_(std::move(entries)), crcs_(entries_.size(), 0)
{
    const std::time_t seconds = static_cast<std::time_t>(time);
    std::tm parts {};
    if (gmtime_r(&seconds, &parts) != nullptr && parts.tm_year >= 80) {
        dosTime_ = static_cast<uint16_t>((parts.tm_hour << 11) | (parts.tm_min << 5) |
                                         (parts.tm_sec / 2));
        dosDate_ = static_cast<uint16_t>(((parts.tm_year - 80) << 9) |
                                         ((parts.tm_mon + 1) << 5) | parts.tm_mday);
    } else {
        dosDate_ = (1 << 5) | 1; // 1980-01-01
    }
    // Where everything goes, worked out before anything is sent.
    uint64_t at = 0;
    for (const Entry &entry : entries_) {
        if (entry.size >= Max32) {
            fail(entry.name + " is too big for a ZIP of this kind.");
        }
        offsets_.push_back(at);
        at += LocalHeader + entry.name.size();
        if (!isFolder(entry)) {
            at += entry.size + Descriptor;
        }
    }
    centralStart_ = at;
    for (size_t index = 0; index < entries_.size(); ++index) {
        centralSize_ += CentralHeader + entries_[index].name.size() +
                        (offsets_[index] >= Max32 ? Zip64Offset : 0);
    }
    zip64_ = entries_.size() >= 0xFFFF || centralStart_ >= Max32 ||
             centralSize_ >= Max32;
    size_ = centralStart_ + centralSize_ + (zip64_ ? Zip64End + Zip64Locator : 0) + End;
}

Writer::~Writer()
{
    if (file_ != nullptr) {
        std::fclose(file_);
    }
}

void Writer::fail(const std::string &why)
{
    if (error_.empty()) {
        error_ = why;
    }
    if (file_ != nullptr) {
        std::fclose(file_);
        file_ = nullptr;
    }
    phase_ = Phase::Done;
}

size_t Writer::read(char *out, size_t room)
{
    size_t done = 0;
    while (done < room && !failed()) {
        if (pendingAt_ < pending_.size()) {
            const size_t take = std::min(room - done, pending_.size() - pendingAt_);
            std::memcpy(out + done, pending_.data() + pendingAt_, take);
            pendingAt_ += take;
            done += take;
            written_ += take;
            continue;
        }
        pending_.clear();
        pendingAt_ = 0;
        if (phase_ == Phase::Local) {
            if (index_ == entries_.size()) {
                phase_ = Phase::Central;
                index_ = 0;
                continue;
            }
            const Entry &entry = entries_[index_];
            const bool folder = isFolder(entry);
            const uint16_t flags = FlagUtf8 | (folder ? 0 : FlagSizesAfter);
            put32(pending_, 0x04034b50);
            put16(pending_, 20);
            put16(pending_, flags);
            put16(pending_, 0); // stored
            put16(pending_, dosTime_);
            put16(pending_, dosDate_);
            // The CRC comes after the data; the sizes are known already,
            // which readers that go through in order can use.
            put32(pending_, 0);
            put32(pending_, static_cast<uint32_t>(entry.size));
            put32(pending_, static_cast<uint32_t>(entry.size));
            put16(pending_, static_cast<uint16_t>(entry.name.size()));
            put16(pending_, 0);
            pending_ += entry.name;
            if (folder) {
                ++index_;
                continue;
            }
            file_ = std::fopen(entry.path.c_str(), "rb");
            if (file_ == nullptr) {
                fail("Could not open " + entry.path + ".");
                break;
            }
            fileRead_ = 0;
            crc_ = static_cast<uint32_t>(crc32(0L, Z_NULL, 0));
            phase_ = Phase::Data;
            continue;
        }
        if (phase_ == Phase::Data) {
            const Entry &entry = entries_[index_];
            if (fileRead_ < entry.size) {
                const size_t want = static_cast<size_t>(
                    std::min<uint64_t>(room - done, entry.size - fileRead_));
                const size_t got = std::fread(out + done, 1, want, file_);
                if (got == 0) {
                    fail(entry.path + " got shorter while it was sent.");
                    break;
                }
                crc_ = static_cast<uint32_t>(
                    crc32(crc_, reinterpret_cast<const Bytef *>(out + done),
                          static_cast<uInt>(got)));
                fileRead_ += got;
                done += got;
                written_ += got;
                continue;
            }
            if (std::fgetc(file_) != EOF) {
                fail(entry.path + " got longer while it was sent.");
                break;
            }
            std::fclose(file_);
            file_ = nullptr;
            crcs_[index_] = crc_;
            put32(pending_, 0x08074b50);
            put32(pending_, crc_);
            put32(pending_, static_cast<uint32_t>(entry.size));
            put32(pending_, static_cast<uint32_t>(entry.size));
            ++index_;
            phase_ = Phase::Local;
            continue;
        }
        if (phase_ == Phase::Central) {
            if (index_ == entries_.size()) {
                phase_ = Phase::Trailer;
                continue;
            }
            const Entry &entry = entries_[index_];
            const bool folder = isFolder(entry);
            const bool far = offsets_[index_] >= Max32;
            put32(pending_, 0x02014b50);
            put16(pending_, far ? 45 : 20); // made by MS-DOS, this version
            put16(pending_, far ? 45 : 20);
            put16(pending_, FlagUtf8 | (folder ? 0 : FlagSizesAfter));
            put16(pending_, 0);
            put16(pending_, dosTime_);
            put16(pending_, dosDate_);
            put32(pending_, crcs_[index_]);
            put32(pending_, static_cast<uint32_t>(entry.size));
            put32(pending_, static_cast<uint32_t>(entry.size));
            put16(pending_, static_cast<uint16_t>(entry.name.size()));
            put16(pending_, far ? static_cast<uint16_t>(Zip64Offset) : 0);
            put16(pending_, 0); // comment
            put16(pending_, 0); // disk
            put16(pending_, 0); // internal attributes
            put32(pending_, folder ? 0x10 : 0); // MS-DOS folder attribute
            put32(pending_, far ? Max32 : static_cast<uint32_t>(offsets_[index_]));
            pending_ += entry.name;
            if (far) {
                put16(pending_, 0x0001);
                put16(pending_, 8);
                put64(pending_, offsets_[index_]);
            }
            ++index_;
            continue;
        }
        if (phase_ == Phase::Trailer) {
            const uint64_t count = entries_.size();
            if (zip64_) {
                const uint64_t record = centralStart_ + centralSize_;
                put32(pending_, 0x06064b50);
                put64(pending_, Zip64End - 12);
                put16(pending_, 45);
                put16(pending_, 45);
                put32(pending_, 0);
                put32(pending_, 0);
                put64(pending_, count);
                put64(pending_, count);
                put64(pending_, centralSize_);
                put64(pending_, centralStart_);
                put32(pending_, 0x07064b50);
                put32(pending_, 0);
                put64(pending_, record);
                put32(pending_, 1);
            }
            put32(pending_, 0x06054b50);
            put16(pending_, 0);
            put16(pending_, 0);
            const uint16_t shortCount =
                count >= 0xFFFF ? 0xFFFF : static_cast<uint16_t>(count);
            put16(pending_, shortCount);
            put16(pending_, shortCount);
            put32(pending_, centralSize_ >= Max32 ? Max32
                                                  : static_cast<uint32_t>(centralSize_));
            put32(pending_, centralStart_ >= Max32 ? Max32
                                                   : static_cast<uint32_t>(centralStart_));
            put16(pending_, 0);
            phase_ = Phase::Done;
            continue;
        }
        break; // Done
    }
    return done;
}

} // namespace zipstream
