#pragma once

#include "archives.hpp"
#include "cia.hpp"
#include "download_engine.hpp"
#include "file_index.hpp"
#include "file_types.hpp"
#include "homebrew_reader.hpp"
#include "library.hpp"
#include "savedata.hpp"
#include "platform.hpp"
#include "receive_log.hpp"
#include "records.hpp"
#include "update.hpp"

#include <3ds.h>

#include <atomic>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

// The screens of 3dsDL and the flow between them.
class App {
public:
    App();
    ~App();
    void run();

private:
    enum class Action {
        None,
        Scan,
        EnterUrl,
        History,
        Files,
        Titles,
        Queue,
        Receive,
        Folder,
        Settings,
        Exit
    };

    Action home();

    enum class Start { Cancelled, Done, Queued };
    // Asks to confirm, then downloads, or adds the link to the queue.
    Start startDownload(const std::string &address, std::string folder);
    enum class Confirm { Cancel, Download, Queue };
    Confirm confirmDownload(const std::string &address, std::string &folder);
    // Installs a CIA from the internet without saving it, for a full SD card
    // and for FBI's tools. quiet leaves out the screens that say how it
    // went, for a caller that shows that itself; message then says why it
    // failed. Returns Installed, Failed or Cancelled.
    HistoryStatus installDirectly(const std::string &address,
                                  bool quiet = false,
                                  std::string *message = nullptr);
    void finishDownload(const std::string &address, const std::string &folder,
                        const net::Result &result);
    // How offerExtraction takes an archive a sender asked to extract
    // (remote::sentExtraction): known is the listing as options will place
    // it, which is shown and checked for clashes, and listing is the
    // archive's own, which the extractors read. It goes into folder only,
    // with no New Folder; the question starts on Not Now unless the console
    // said yes before the download, and extracting runs once it is chosen.
    // A sender never overwrites: what is already there is kept, and an app
    // the archive updates goes in beside the old one, then replaceSent asks
    // about it.
    struct SentExtraction {
        archives::Options options;
        archives::Listing listing;
        bool agreed = false;
        // Called with true as extracting starts and false once it ends.
        std::function<void(bool)> extracting;
        std::string host;   // where the archive came from
        std::string sender; // who sent it, as Receive names them
    };
    // Asks where to extract an archive, then extracts it. known is a
    // listing already read, such as the archive viewer's.
    void offerExtraction(const std::string &path, const std::string &folder,
                         const std::string &summary,
                         const std::string &title =
                             "Download complete. Extract the archive?",
                         const archives::Listing *known = nullptr,
                         const SentExtraction *sent = nullptr);

    // cia::readInfo, with a busy screen while a .zcia without Azahar's copy
    // of its name and icon decompresses its end for them. False with error
    // empty when stopped there.
    bool readCia(const std::string &path, cia::Info &info, std::string &error);
    // Asks what to do with a CIA that just finished downloading.
    void offerInstall(const std::string &path, const std::string &address,
                      const std::string &summary);
    // Which of installCia's dialogs show. Its questions (replacing what is
    // installed, a title only the New 3DS starts) are always asked.
    enum class InstallDialogs {
        All,      // how it went, and what can be done next
        Failures, // one of several in a row: only why one did not go in
        None,     // one of a batch that names each failure itself, from why
    };
    // Installs the CIA at path after the checks and questions that come
    // first. address is the download it came from, or "" for a file picked
    // on the SD card. Returns true when it was installed.
    // True once the CIA's title is installed, including when the same
    // version already was and the person chose to keep it; alreadyInstalled
    // then says so. why, when given, is set to the reason it was not
    // installed, or to why nothing went in when it was already, for
    // whoever asked from elsewhere (the Receive page, a batch's summary).
    // stopped, when given, says the person stopped the install as it ran,
    // which ends a batch.
    bool installCia(const std::string &path, const cia::Info &info,
                    bool deleteAfter, const std::string &address,
                    InstallDialogs dialogs = InstallDialogs::All,
                    bool *alreadyInstalled = nullptr, std::string *why = nullptr,
                    bool *stopped = nullptr);
    // Puts an older version of the running app (3dsDL itself), or the same
    // one again, in its place: the CIA goes in uncommitted to check it goes
    // in whole, that copy is dropped, the running one is removed, then the
    // CIA is installed. Only that last install can leave it uninstalled, with
    // a file AM has just taken whole. It starts again afterwards. kept, when
    // given, is set when the same version was asked about and kept. Failures
    // have dialogs unless dialogs is InstallDialogs::None.
    bool replaceRunning(const std::string &path, const cia::Info &info,
                        uint16_t installed, bool deleteAfter, std::string *why,
                        InstallDialogs dialogs, bool *kept = nullptr);
    void markInstalled(const std::string &address, const std::string &path,
                       const std::string &message);

    // Files, in files.cpp. Paths of entries never end with '/'; folders
    // being browsed always do.
    // Files, then saves the index if it changed. select, when given, is the
    // entry to open Files on, highlighted in its folder.
    void filesScreen(const std::string &select = "");
    // The .3dsx apps in sdmc:/3ds/ (issue #30), from homebrewReader_, and
    // what can be done with one.
    void homebrewScreen();
    void homebrewPage(const HomebrewApp &app);
    void browseFiles(const std::string &select = "");
    // Stars path (see favorites.hpp) or takes its star away, and says so.
    void toggleFavorite(const std::string &path);
    // The starred folders and files. True when one was chosen: Files is
    // to open it (filesFolder_, with filesLandOn_ for a file).
    bool favoritesScreen();
    // folder, when given, is the whole folder path is in, already read and
    // sorted, for the picture viewer's previous and next.
    void openFile(const std::string &path,
                  const std::vector<fs::Entry> *folder = nullptr);
    // Picks how Files orders folders and whether hidden files show;
    // changes apply as they are picked. folder is shown on the top screen
    // when given. True when the order changed.
    bool sortScreen(const std::string &folder);
    void ciaOptions(const std::string &path);
    // The options sheet: a page for paths (the marked entries, or the
    // highlighted one; none for an empty folder) and one for the folder,
    // opening on the folder's when onFolder. Returns true when the
    // folder's contents may have changed. entries is the folder as read so
    // far, complete once all of it is; options that need every entry wait
    // for that.
    bool fileOptions(const std::string &folder,
                     const std::vector<std::string> &paths,
                     std::vector<std::string> &marked,
                     const std::vector<fs::Entry> &entries, bool complete,
                     bool onFolder);
    void textEditor(const std::string &path);
    void hexViewer(const std::string &path);
    void pictureViewer(const std::vector<std::string> &pictures,
                       size_t index);
    // folderCover is shown for songs without a cover of their own.
    void songViewer(const std::vector<std::string> &songs, size_t index,
                    const std::string &folderCover);
    void archiveViewer(const std::string &path);
    void titleDetails(const std::string &path, filetype::Kind kind);
    void showProperties(const std::vector<std::string> &paths);
    void showChecksum(const std::string &path);
    void installTicketFile(const std::string &path);
    bool renameEntry(const std::string &path);
    bool deleteEntries(const std::vector<std::string> &paths);
    bool pasteInto(const std::string &folder);
    bool createFolder(const std::string &folder);
    bool createFile(const std::string &folder);
    void installCias(const std::vector<std::string> &paths, bool deleteAfter);

    bool chooseFolder(std::string &folder);
    bool browseFolders(std::string &folder);
    bool typeFolder(std::string &folder);
    void changeDefaultFolder();

    void historyScreen();
    bool confirmClearHistory();
    // Forgets the browsers Receive's Always Allow lets in, once asked.
    void confirmForgetDevices();
    void settingsScreen();
    void aboutScreen();
    // Where to report a problem, as QR codes to scan, in report.cpp.
    void reportScreen();

    // Installed software and its data, in titles_screens.cpp.
    void titlesScreen();
    // What is installed is read in the background into library_ (see
    // library::Loader); startLibrary reads it again from scratch, and
    // pollLibrary, run every frame, takes what has arrived.
    void startLibrary();
    void pollLibrary();
    // Reads again and waits for all of it with a progress bar, for screens
    // that need the whole picture; false, after saying why, when it could
    // not be read.
    bool reloadLibrary();
    // Something at path on the SD card was written, moved or removed by
    // 3dsDL: the index forgets it and what holds it.
    void sdChanged(const std::string &path);
    // Before using the index: forgets every folder total when the card may
    // have changed without 3dsDL saying where.
    void checkSdIndex();
    // The index is saved between runs in sdmc:/3ds/3dsDL/index.bin: read on
    // a worker at start, taken in by the frame hook, saved when Files closes
    // and when 3dsDL does.
    void startIndexLoad();
    // Deletes unfinished downloads that nothing can resume, and uploads that
    // never finished, which would otherwise take room unseen.
    void sweepPartials();
    void pollIndex();
    void saveIndex();
    // Waits, with a progress bar, until everything is read; false, after
    // saying why, when it could not be.
    bool waitForLibrary();
    // The Titles list's rows as the library stands, named; folders are
    // Checkpoint's, for naming what is gone (see softwareName).
    std::vector<titles::Group> titleGroups(const titles::Index &index,
                                           const std::vector<std::string> &folders) const;
    // Order (saved) and what the list shows (until 3dsDL closes).
    void titleSortScreen();
    // One row's page: what can be done with it, deleting last. key names
    // the row (titleKey); the page closes when nothing of it is left.
    void titlePage(const std::string &key, const std::vector<std::string> &folders);
    // The jobs for all titles: unfinished installs, unused and deleted
    // tickets, seeds.
    void titlesOptions();
    // Deletes tickets of software that is not installed, after asking,
    // saving each first or saying it cannot be.
    void deleteTickets(const std::vector<uint64_t> &tickets, const std::string &name);
    void deleteUnusedTickets();
    // A name for software that may be gone: installed, remembered from when
    // it was (knownNames_), or from a Checkpoint backup folder in folders;
    // "" when none is known.
    std::string softwareName(uint64_t titleId, const titles::Index &index,
                             const std::vector<std::string> &folders) const;
    // Asks whether to delete tickets that cannot be saved first, showing
    // what each belonged to, whether it was bought on this console and a CIA
    // that would bring it back. True for yes, with what was shown about each
    // in shown, for library::deleteTicket's log. Stopping the look at them
    // counts as no.
    bool confirmUnsavedTickets(const std::vector<uint64_t> &tickets,
                               const std::string &why,
                               std::map<uint64_t, library::TicketFacts> &shown);
    void importSeeds();

    // Save data and extra data, in saves_screens.cpp.
    void saveDataScreen(const savedata::Target &target,
                        const std::vector<uint16_t> &icon);
    void dataBrowser(const savedata::Target &target);

    // The download queue and receiving links over the network, in
    // queue.cpp.
    struct QueuedLink {
        enum class State { Waiting, Failed, Stopped };
        uint64_t id = 0;
        std::string url;
        std::string folder;
        // The folder came from the link's sender (remote::SendOptions), so
        // only what remote::sentFileAllowed allows is saved there, and only
        // from host.
        bool sent = false;
        // Where the link led when Receive checked it before asking
        // (net::whereTo); "" when it was not checked or could not be.
        std::string host;
        // Sent by a site other than 3dsDL's own page, so its download may
        // not reach this network (remote::addressRefused).
        bool foreign = false;
        State state = State::Waiting;
        std::string message; // why it failed
    };
    void addToQueue(const std::vector<std::string> &links,
                    const std::string &folder, bool announce,
                    bool sent = false);
    // Whether a sender's archive may go into its folder in /3ds/ (shown is
    // the archive as placed): yes when that folder is not there yet or is
    // empty, or when a 3dsx in the archive is the same app (remote::sameApp)
    // as one in the folder or a folder in it. Each is taken out to a scratch
    // file to compare, once the person chose Extract. Otherwise a sender
    // could add files to another app's folder. NoRoom when the card cannot
    // hold that scratch file; Stopped when the person stopped it.
    enum class SameApp { Yes, No, Stopped, NoRoom };
    SameApp sentFolderHoldsSameApp(const std::string &archive,
                                   const SentExtraction &sent,
                                   const archives::Listing &shown);
    // Whether newer, which a sender's link or archive put beside older,
    // takes its place: asked only for an update to the same app
    // (remote::sameApp), starting on Keep Both; any other file keeps both
    // without a question. True when newer replaced older.
    bool replaceSent(const std::string &newer, const std::string &older,
                     const std::string &host, const std::string &sender);
    void queueScreen();
    // How one link of a queue run went: Saved, Installed, Failed or
    // Cancelled.
    struct QueueResult {
        std::string url;
        HistoryStatus status = HistoryStatus::Failed;
        std::string name;    // the file's name, once known
        std::string path;    // where it was saved, when it was
        uint64_t bytes = 0;
        std::string message; // why it failed
        // The name the server gave it (name is what it was saved as, which
        // differs after a clash), and its host after redirects.
        std::string filename;
        std::string host;
    };
    // Downloads the queued links in order, or only those in ids when given,
    // without stopping to ask. Finished ones leave the queue. With results,
    // how each went goes there instead of into a summary at the end.
    void runQueue(const std::vector<uint64_t> *ids = nullptr,
                  std::vector<QueueResult> *results = nullptr);
    void receiveScreen();
    // A row of Receive's list, opened: its facts, and what can be done with
    // it. address is the console's, for the top screen.
    void receivedOptions(net::ReceiveLog::Row row, const std::string &address);

    // Software updates, in software_update.cpp.
    void softwareUpdateScreen();
    void showReleaseNotes(const update::Release &release);
    void installUpdate(const update::Release &release);
    // Runs every frame: notices when the background check finishes and
    // shows the notification once.
    void pollUpdate();

    // Compares the console clock with internet time and offers to set it.
    // Returns true when the clock was set.
    bool clockScreen();
    // utcNowSeconds < 0 when the real time is unknown.
    bool chooseTimeZone(int64_t utcNowSeconds);

    void record(HistoryEntry entry);
    void persistSettings();

    Settings settings_;
    std::vector<HistoryEntry> history_;
    // Names of software once seen installed, so what is left behind can
    // still be named.
    titles::Names knownNames_;
    int homeSelection_ = 2; // Scan QR Code
    std::string filesFolder_;
    // An entry for Files to highlight in filesFolder_ once it is read.
    std::string filesLandOn_;
    // Copied or cut entries waiting to be pasted.
    std::vector<std::string> clipboard_;
    bool clipboardCut_ = false;
    library::Snapshot library_;
    library::Loader libraryLoader_;
    HomebrewReader homebrewReader_; // while Titles is open
    // Goes up each time library_ changes, so screens know to look again.
    uint32_t libraryGeneration_ = 0;
    // What Files has read of the SD card this session.
    fileindex::Index fileIndex_;
    int64_t sdFreeSeen_ = -1; // free space when the index was last checked
    std::atomic<bool> sdMayHaveChanged_ {false};
    // Set while Receive is open: hands over what the page changed on the
    // SD card since the last call, already given to sdChanged, so Files
    // opened from Receive can read its folder again.
    std::function<std::deque<std::string>()> takePageChanges_;
    aptHookCookie aptCookie_ {};
    uint64_t indexCard_ = 0; // platform::sdCardId when it was loaded
    Thread indexLoader_ = nullptr;
    std::unique_ptr<fileindex::Index> loadingIndex_;
    std::atomic<bool> indexLoaded_ {false};
    titles::Show softwareShow_ = titles::Show::All;
    std::vector<QueuedLink> queue_;
    uint64_t nextQueueId_ = 1;
    // What Receive has taken in and sent out since 3dsDL started.
    net::ReceiveLog receiveLog_;
    bool updateAvailable_ = false;
    bool updateNoticeShown_ = false;
    uint32_t updateGeneration_ = 0;
    // Set when 3dsDL should close, e.g. to restart into an update.
    bool quit_ = false;
};
