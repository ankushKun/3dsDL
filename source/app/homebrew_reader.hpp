#pragma once

#include "homebrew.hpp"
#include "title_meta.hpp"

#include <3ds.h>

#include <atomic>
#include <cstdint>
#include <vector>

// A homebrew app for Titles' Homebrew list.
struct HomebrewApp {
    homebrew::File file;
    titlemeta::Meta meta; // name and icon from its SMDH, once read
    bool read = false;    // meta has been looked for
};

// Finds the .3dsx files in sdmc:/3ds/ on a worker, then reads each one's
// name and icon, so Titles opens at once and its Homebrew row and list fill
// in as they come.
class HomebrewReader {
public:
    HomebrewReader() { LightLock_Init(&lock_); }
    ~HomebrewReader() { stop(); }
    HomebrewReader(const HomebrewReader &) = delete;
    HomebrewReader &operator=(const HomebrewReader &) = delete;

    // Reads again from the start, stopping a read under way.
    void start();
    // Stops reading and waits for the worker; what was read stays.
    void stop();
    // Copies the apps into apps when they changed since generation, which
    // it updates; returns true when it did.
    bool take(std::vector<HomebrewApp> &apps, uint32_t &generation);
    // Every app is found and read.
    bool done() const { return done_; }

private:
    static void run(void *argument);

    Thread thread_ = nullptr;
    std::atomic<bool> stop_ {false};
    std::atomic<bool> done_ {false};
    LightLock lock_;
    std::vector<HomebrewApp> apps_;
    uint32_t generation_ = 1;
};
