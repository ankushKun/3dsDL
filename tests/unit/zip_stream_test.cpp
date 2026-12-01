#include "../check.hpp"
#include "../support.hpp"

#include "fs_util.hpp"
#include "zip.hpp"
#include "zip_stream.hpp"

#include <string>
#include <vector>

namespace {

struct Quiet : archives::Observer {
    bool cancelRequested() override { return false; }
    void onProgress(const archives::Progress &) override {}
};

// Every byte of writer, read room bytes at a time.
std::string drain(zipstream::Writer &writer, size_t room)
{
    std::string out;
    std::vector<char> buffer(room);
    size_t got = 0;
    while ((got = writer.read(buffer.data(), buffer.size())) > 0) {
        out.append(buffer.data(), got);
    }
    return out;
}

std::string pattern(size_t size)
{
    std::string data(size, '\0');
    for (size_t index = 0; index < size; ++index) {
        data[index] = static_cast<char>(index * 13 + index / 251);
    }
    return data;
}

} // namespace

TEST("zip stream: a folder and a file, every byte where the size said")
{
    TempDir root;
    const std::string card = root.path() + "card/";
    const std::string big = pattern(300 * 1024 + 3);
    CHECK(fs::makeDirectories(card + "Checkpoint/saves/empty/"));
    CHECK(fs::writeFile(card + "Checkpoint/config.json", "{\"x\":1}"));
    CHECK(fs::writeFile(card + "Checkpoint/saves/Pok\xc3\xa9mon.sav", big));
    CHECK(fs::writeFile(card + "Checkpoint/.hidden", "h"));
    CHECK(fs::writeFile(card + "loose.txt", "loose"));

    std::vector<zipstream::Entry> entries;
    std::string error;
    CHECK(zipstream::collect({card + "Checkpoint/", card + "loose.txt"}, false,
                             entries, error));
    std::vector<std::string> names;
    for (const zipstream::Entry &entry : entries) {
        names.push_back(entry.name);
    }
    CHECK(names == std::vector<std::string>({"Checkpoint/", "Checkpoint/saves/",
                                             "Checkpoint/saves/empty/",
                                             "Checkpoint/saves/Pok\xc3\xa9mon.sav",
                                             "Checkpoint/config.json", "loose.txt"}));

    for (const size_t room : {static_cast<size_t>(7), static_cast<size_t>(65536)}) {
        zipstream::Writer writer(entries, 1764547200); // 2025-12-01
        const std::string bytes = drain(writer, room);
        CHECK(!writer.failed());
        CHECK(!writer.zip64());
        CHECK_EQ(static_cast<uint64_t>(bytes.size()), writer.size());

        const std::string zipPath = root.path() + "out.zip";
        CHECK(fs::writeFile(zipPath, bytes));
        zip::Archive archive;
        CHECK(zip::readArchive(zipPath, archive, error));
        CHECK_EQ(archive.entries.size(), static_cast<size_t>(6));
        const std::string out = root.path() + "out/";
        CHECK(fs::makeDirectories(out));
        Quiet quiet;
        archives::Options options;
        const archives::Result result = zip::extract(zipPath, archive, out, options, quiet);
        CHECK(result.ok); // every CRC checked
        std::string back;
        CHECK(fs::readFile(out + "Checkpoint/saves/Pok\xc3\xa9mon.sav", back) && back == big);
        CHECK(fs::readFile(out + "loose.txt", back) && back == "loose");
        CHECK(fs::directoryExists(out + "Checkpoint/saves/empty"));
        CHECK(!fs::fileExists(out + "Checkpoint/.hidden"));
    }
}

TEST("zip stream: ZIP64 only past what a plain ZIP holds")
{
    // Sizes alone decide the layout; nothing here is read.
    const auto sized = [](size_t files, uint64_t each) {
        std::vector<zipstream::Entry> entries;
        for (size_t index = 0; index < files; ++index) {
            entries.push_back({"f" + std::to_string(index), "/nowhere", each});
        }
        return entries;
    };
    // Each file: a 30-byte local header, its name, its data and a 16-byte
    // descriptor; then a 46-byte central record and its name; then the end.
    zipstream::Writer small(sized(2, 100), 0);
    CHECK(!small.zip64());
    CHECK_EQ(small.size(), static_cast<uint64_t>(2 * (30 + 2 + 100 + 16) + 2 * (46 + 2) + 22));

    zipstream::Writer many(sized(70000, 0), 0);
    CHECK(many.zip64());
    // Three big files: the third starts past 4 GiB, so its offset and the
    // central directory's need ZIP64.
    zipstream::Writer far(sized(3, 0xF0000000ull), 0);
    CHECK(far.zip64());
    CHECK_EQ(far.size(), static_cast<uint64_t>(3 * (30 + 2 + 0xF0000000ull + 16) +
                                               3 * (46 + 2) + 12 + 56 + 20 + 22));
    // A file too big for FAT, and so for a plain size field, is refused.
    zipstream::Writer huge(sized(1, 0x100000000ull), 0);
    CHECK(huge.failed());
}

TEST("zip stream: a file that changes while it goes out ends the ZIP")
{
    TempDir root;
    CHECK(fs::writeFile(root.path() + "a.bin", "12345678"));
    std::vector<zipstream::Entry> entries;
    std::string error;
    CHECK(zipstream::collect({root.path() + "a.bin"}, false, entries, error));
    CHECK(fs::writeFile(root.path() + "a.bin", "123")); // shorter now
    zipstream::Writer shorter(entries, 0);
    const std::string bytes = drain(shorter, 4096);
    CHECK(shorter.failed());
    CHECK(static_cast<uint64_t>(bytes.size()) < shorter.size());

    CHECK(fs::writeFile(root.path() + "a.bin", "123456789")); // longer now
    zipstream::Writer longer(entries, 0);
    drain(longer, 4096);
    CHECK(longer.failed());

    CHECK(!zipstream::collect({root.path() + "missing"}, false, entries, error));
}
