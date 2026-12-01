#include "homebrew_reader.hpp"

#include "file_types.hpp"
#include "tasks.hpp"

#include <string>

void HomebrewReader::start()
{
    stop();
    LightLock_Lock(&lock_);
    apps_.clear();
    ++generation_;
    LightLock_Unlock(&lock_);
    stop_ = false;
    done_ = false;
    thread_ = tasks::startWorker(run, this, "homebrew");
    if (thread_ == nullptr) {
        done_ = true;
    }
}

void HomebrewReader::stop()
{
    stop_ = true;
    if (thread_ != nullptr) {
        threadJoin(thread_, U64_MAX);
        threadFree(thread_);
        thread_ = nullptr;
    }
}

bool HomebrewReader::take(std::vector<HomebrewApp> &apps, uint32_t &generation)
{
    LightLock_Lock(&lock_);
    const bool changed = generation != generation_;
    if (changed) {
        apps = apps_;
        generation = generation_;
    }
    LightLock_Unlock(&lock_);
    return changed;
}

void HomebrewReader::run(void *argument)
{
    HomebrewReader &reader = *static_cast<HomebrewReader *>(argument);
    // The files first, so the count shows while their names are read.
    const std::vector<homebrew::File> files = homebrew::find("sdmc:/3ds/");
    LightLock_Lock(&reader.lock_);
    for (const homebrew::File &file : files) {
        HomebrewApp app;
        app.file = file;
        reader.apps_.push_back(app);
    }
    ++reader.generation_;
    LightLock_Unlock(&reader.lock_);
    for (size_t index = 0; index < files.size() && !reader.stop_; ++index) {
        titlemeta::Meta meta;
        std::string error;
        titlemeta::read(files[index].path, filetype::Kind::Homebrew, meta, error);
        LightLock_Lock(&reader.lock_);
        reader.apps_[index].meta = std::move(meta);
        reader.apps_[index].read = true;
        ++reader.generation_;
        LightLock_Unlock(&reader.lock_);
    }
    reader.done_ = !reader.stop_;
}
