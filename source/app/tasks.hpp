#pragma once

#include "archives.hpp"
#include "download_engine.hpp"
#include "file_ops.hpp"
#include "installer.hpp"

#include <3ds.h>

#include <atomic>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

// Runs long jobs on a worker thread while the main thread keeps drawing the
// progress screen and reading the cancel button. Downloads, extractions,
// installs and file jobs hold the console awake (awake::Hold), so closing the
// lid never stops them.
namespace tasks {

// step is shown after the title, e.g. "2 of 5" in a queue. direct says the
// data goes straight into an install (request.write) instead of a file.
net::Result download(const net::Request &request,
                     const std::string &step = "", bool direct = false);

// Extracts into folder with a progress screen. When the listing is not
// complete, progress follows how far into the archive file it has read.
archives::Result extract(const std::string &path,
                         const archives::Listing &listing,
                         const std::string &folder,
                         const archives::Options &options);

// Installs the CIA at path. name is shown while it runs. Without commit it
// is left as an unfinished install (installer::installCia). Without
// stoppable it has no Cancel and HOME waits until it ends: pass that once
// the software it replaces has been removed, as a stop would leave none.
installer::Result install(const std::string &path, uint64_t titleId,
                          const std::string &name,
                          const std::vector<uint16_t> &icon = {},
                          bool commit = true, bool stoppable = true);

// Runs a copy, move or delete on the worker thread with a progress screen.
// total is what the observer's done counts towards: bytes, or files when
// countsFiles is true. folder is shown on the bottom screen.
fileops::Result fileOperation(
    const std::string &header, const std::string &title,
    const std::string &folder, uint64_t total, bool countsFiles,
    const std::function<fileops::Result(fileops::Observer &)> &work);

// Gets link ready to download while the person decides whether to
// (net::warmUp): a GitHub release file is followed to its first byte, any
// other link only connected to, so one that works once still works. One at
// a time; starting another stops the one before.
void warmUp(const std::string &link);
// Stops the warm-up without waiting for it, or with wait until it has
// ended, which has to happen before the network service goes.
void stopWarmUp(bool wait = false);

// Starts entry on a worker thread the way every job here runs: on the New
// 3DS's third core when there is one, otherwise just below the main thread.
// name, a literal, is the thread's in crash.txt. Returns nullptr when no
// thread could be made.
Thread startWorker(ThreadFunc entry, void *argument, const char *name);

// Held by a loop that runs several downloads or installs, from the main
// thread. While it is active, stopping one asks Skip This One or Stop All,
// and stopAll() says which the last stop was.
class Batch {
public:
    explicit Batch(bool active = true);
    ~Batch();
    Batch(const Batch &) = delete;
    Batch &operator=(const Batch &) = delete;
    bool stopAll() const { return stopAll_; }

private:
    friend bool confirmStop(const std::string &what);
    Batch *outer_ = nullptr;
    bool active_ = false;
    bool stopAll_ = false;
};

// Runs a short job that cannot be cancelled while showing a "please wait"
// screen.
void busy(const std::string &header, const std::string &title,
          const std::function<void()> &work);

// What a busy job shares with its "please wait" screen.
struct Busy {
    // Set when the user cancels (or 3dsDL is closing); the job should
    // notice soon and return early.
    std::atomic<bool> cancel {false};
    // done of total items, or bytes when bytes is set; a bar shows once
    // total is above zero, and done alone shows as a running count.
    std::atomic<uint64_t> done {0};
    std::atomic<uint64_t> total {0};
    std::atomic<bool> bytes {false};
};

// The same, with a Busy the job reports progress through. When cancellable,
// B or the Cancel button sets busy.cancel. Returns false when the job was
// asked to stop.
bool busy(const std::string &header, const std::string &title,
          const std::function<void(Busy &)> &work, bool cancellable);

} // namespace tasks
