// nn::fs: files and directories.
//
// The game names files as "<mount>:/path". Each mount is a folder on the host:
//   MountRom       -> <game>/romfs          (read-only game data)
//   MountSaveData  -> the save folder       (see SaveRoot below)
// Mount names the game invents map to whatever folder they were mounted on.
// A mounted folder holding data.d3pack is read from that archive first (src/host/pack.h).
#include "compat/d3_host_malloc.h"
#include "host/pack.h"
#include "host/startup.h"
#include "host/zar.h"
#include "nn/nn_types.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include <chrono>
#include <condition_variable>
#include <deque>
#include <memory>
#include <new>
#include <atomic>
#include <thread>
#include <filesystem>
#include <map>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

#ifdef D3_IOS
extern "C" void d3_ios_env(void);   // src/host/ios.mm: the app's folders, set once
#endif


// Windows opens files as text unless told otherwise, which would turn the game's binary
// data into something else; elsewhere there is no such mode.
#ifndef O_BINARY
#define O_BINARY 0
#endif

namespace {

// Result values the game tests for: module 2 is the file system.
nn::Result Fail(int description) { return nn::Result{2u | static_cast<uint32_t>(description) << 9}; }
nn::Result PathNotFound() { return Fail(1); }
nn::Result PathAlreadyExists() { return Fail(2); }
nn::Result NotMounted() { return Fail(6001); }
nn::Result Unexpected() { return Fail(5000); }

nn::Result FromErrno()
{
    switch (errno)
    {
    case ENOENT:
    case ENOTDIR:
        return PathNotFound();
    case EEXIST:
    case ENOTEMPTY:
        return PathAlreadyExists();
    default:
        return Unexpected();
    }
}

std::mutex g_mutex;

// Created on first use: the game may call in before this file's own start-up runs.
std::map<std::string, std::string> & Mounts()
{
    static std::map<std::string, std::string> * mounts = new std::map<std::string, std::string>;
    return *mounts;
}

std::string GameRoot()
{
    const char * env = getenv("D3_GAME_DIR");
    return env ? env : D3_DEFAULT_GAME_DIR;
}

std::string SaveRoot()
{
#ifdef D3_IOS
    d3_ios_env();   // src/host/ios.mm
#endif
    const char * env = getenv("D3_SAVE_DIR");
    return env ? env : D3_DEFAULT_SAVE_DIR;
}

void MakeDirs(const std::string & path)
{
    for (size_t i = 1; i <= path.size(); i++)
    {
        if (i == path.size() || path[i] == '/')
        {
            mkdir(path.substr(0, i).c_str(), 0755);
        }
    }
}

// Archives the game folder names but does not hold. Where Windows lets the player make no
// links (symbolic links need Developer Mode, hard links the same drive), tools/ps4/ps4game.py
// leaves the PS4 copy's archives where they are and lists them in <game>/ps4game-files.txt:
// "romfs/CPKs/Act1.cpk<tab>D:/PS4/CUSA00242/CPKs/Act1.cpk", one a line. Opening a listed path
// opens the archive, and a listing of its folder shows it. Keys and lookups use '/'.
std::string Slashes(std::string s)
{
    for (char & c : s)
    {
        if (c == '\\')
        {
            c = '/';
        }
    }
    return s;
}

const std::map<std::string, std::string> & Listed()
{
    static const std::map<std::string, std::string> * listed = [] {
        auto * m = new std::map<std::string, std::string>;
        std::string root = Slashes(GameRoot());
        if (FILE * f = fopen((root + "/ps4game-files.txt").c_str(), "r"))
        {
            char line[2048];
            while (fgets(line, sizeof line, f))
            {
                char * tab = strchr(line, '\t');
                if (line[0] == '#' || !tab)
                {
                    continue;
                }
                *tab = 0;
                std::string src = tab + 1;
                while (!src.empty() && (src.back() == '\n' || src.back() == '\r'))
                {
                    src.pop_back();
                }
                (*m)[root + "/" + Slashes(line)] = src;
            }
            fclose(f);
            fprintf(stderr, "fs: %zu archives read from where they are (ps4game-files.txt)\n", m->size());
        }
        return m;
    }();
    return *listed;
}

#if defined(_WIN32) || defined(__APPLE__)
std::string Lower(std::string s)
{
    for (char & c : s)
    {
        if (c >= 'A' && c <= 'Z')
        {
            c = (char)(c - 'A' + 'a');
        }
    }
    return s;
}

// The listed archive for a path, its letters' case aside. Windows and macOS find files in any
// case, so a copy whose archives were named in another case (common.cpk) played when the game
// folder linked them; the list is looked up the same way (issue 290).
const std::string * ListedAnyCase(const std::string & path)
{
    static const std::map<std::string, std::string> * lower = [] {
        auto * m = new std::map<std::string, std::string>;
        for (const auto & kv : Listed())
        {
            m->emplace(Lower(kv.first), kv.second);
        }
        return m;
    }();
    auto found = lower->find(Lower(path));
    return found == lower->end() ? nullptr : &found->second;
}
#endif

// "data:/a/b" -> "<folder of data>/a/b". False if the mount name is unknown.
bool Resolve(const char * path, std::string * out)
{
    static const bool trace = getenv("D3_FS_TRACE") != nullptr;
    const char * colon = strchr(path, ':');
    if (!colon)
    {
        if (trace)
            fprintf(stderr, "fs: %s  (no mount name)\n", path);
        return false;
    }
    std::lock_guard<std::mutex> lock(g_mutex);
    auto it = Mounts().find(std::string(path, colon - path));
    if (it == Mounts().end())
    {
        if (trace)
            fprintf(stderr, "fs: %s  (not mounted)\n", path);
        return false;
    }
    const char * rest = colon + 1;
    while (*rest == '/')
    {
        rest++;
    }
    *out = it->second + "/" + rest;
    if (!Listed().empty())
    {
        auto found = Listed().find(Slashes(*out));
        if (found != Listed().end())
        {
            *out = found->second;
        }
#if defined(_WIN32) || defined(__APPLE__)
        else if (const std::string * src = ListedAnyCase(Slashes(*out)))
        {
            *out = *src;
        }
#endif
    }
    return true;
}

void Mount(const char * name, const std::string & folder)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    Mounts()[name] = folder;
}

struct Directory {
    std::vector<std::pair<std::string, int64_t>> entries;   // name, size (-1 for a folder)
    size_t next = 0;
};

}  // namespace

// The save folder, for host code outside nn::fs (the Cheats mod keeps its files there).
// Kept in a plain buffer, not a std::string: the mods' settings ask for it while the game's
// allocator may still be setting itself up (src/host/mod_settings.cpp).
extern "C" const char * d3_save_dir(void)
{
    static char root[4096];
    static std::once_flag once;
    std::call_once(once, [] {
#ifdef D3_IOS
        d3_ios_env();   // src/host/ios.mm: this can be asked for before main has set it
#endif
        const char * env = getenv("D3_SAVE_DIR");
        snprintf(root, sizeof root, "%s", env ? env : D3_DEFAULT_SAVE_DIR);
    });
    return root;
}

// Whether the game folder has a file (romfs/CPKs/enUS_Common.cpk): on disk, or listed in
// ps4game-files.txt. Asked before the game mounts anything (src/nn/oe/oe.cpp, its language).
extern "C" bool d3_game_has_file(const char * relative)
{
    std::string full = GameRoot() + "/" + relative;
    if (Listed().count(Slashes(full)))
    {
        return true;
    }
    struct stat st;
    return stat(full.c_str(), &st) == 0;
}

// The game could not open one of its first archives (SNOFiles.cpp sReportMpqOpenError, patched
// in cmake/DecompSources.cmake), and stops next with "Game check failed: line 7982": which
// archive, and where it was looked for, so the log says what to fix (issue 290).
void d3_report_archive_error(const char * path)
{
    // The game names it with backslashes (data:\CPKs\Common.cpk); the list's keys use '/'.
    const std::string named = Slashes(path ? path : "");
    std::string resolved;
    if (!path || !Resolve(named.c_str(), &resolved))
    {
        fprintf(stderr, "fs: could not open the game's archive %s (no such folder mounted)\n", path ? path : "?");
        return;
    }
    struct stat st;
    const bool there = stat(resolved.c_str(), &st) == 0;
    fprintf(stderr, "fs: could not open the game's archive %s: %s %s\n", path, resolved.c_str(),
            there ? "is there but could not be read (an incomplete or damaged copy?)" : "is missing");
    if (!there && !Listed().empty())
    {
        size_t missing = 0;
        for (const auto & kv : Listed())
        {
            missing += stat(kv.second.c_str(), &st) != 0 && kv.second.find(".zar") == std::string::npos;
        }
        fprintf(stderr, "fs: %zu of the %zu archives ps4game-files.txt lists are not where it says: your copy was "
                        "moved or deleted after setup. Put it back, or run the setup again from where it is now.\n",
                missing, Listed().size());
    }
    fflush(stderr);
}

// Whether the copy has a language's archives (ptBR -> romfs/CPKs/ptBR_Common.cpk), for the
// game's text language (cmake/DecompSources.cmake, SNOFilesInitialize).
bool D3LocaleInstalled(const char * code)
{
    return code && d3_game_has_file((std::string("romfs/CPKs/") + code + "_Common.cpk").c_str());
}

// Mods mount extra host folders under names of their own (src/mods/loose_files.cpp: "d3loose").
extern "C" void d3_fs_mount(const char * name, const char * folder)
{
    Mount(name, folder);
    d3_pack_add_folder(folder);
}

// Every file under a host folder, by its path relative to the folder ('/' between names), for
// a mod that would otherwise ask the system about each file one at a time (the Loose Files
// mod, src/mods/loose_files.cpp). Returns the number listed.
extern "C" int d3_fs_list_files(const char * folder, void (*found)(const char * relative, void * context), void * context)
{
    std::error_code error;
    std::filesystem::path root = std::filesystem::u8path(folder);
    int count = 0;
    // Linked folders are followed (as asking for each file did), and an unreadable folder is
    // skipped rather than ending the list.
    const auto options = std::filesystem::directory_options::follow_directory_symlink |
                         std::filesystem::directory_options::skip_permission_denied;
    for (std::filesystem::recursive_directory_iterator it(root, options, error), end; !error && it != end; it.increment(error))
    {
        std::error_code typeError;
        if (it->is_regular_file(typeError))
        {
            std::string relative = it->path().lexically_relative(root).generic_u8string();
            found(relative.c_str(), context);
            count++;
        }
    }
    return count;
}

// A mod may change the first 16 bytes of a file the game opens without changing the file:
// the Loose Files mod gives a PS4 data file the Switch's SNO header (src/mods/loose_files.cpp).
// The hook is asked once per open with the game's path and the file's first 16 bytes, and
// returns true when it changed them; reads of those bytes then see the changed copy.
typedef bool (*D3HeaderFixup)(const char * path, unsigned char header[16]);
static D3HeaderFixup g_headerFixup;
static std::mutex g_headerMutex;
struct HostFile;
static std::map<const HostFile *, std::vector<unsigned char>> g_headers;  // file -> changed first 16 bytes

extern "C" void d3_fs_set_header_fixup(D3HeaderFixup fixup)
{
    g_headerFixup = fixup;
}

namespace nn { namespace fs {

struct FileHandle { void * handle; };
struct DirectoryHandle { void * handle; };
struct WriteOption { int flags; };

struct DirectoryEntry {
    char name[769];
    char reserved1[3];
    int8_t directoryEntryType;      // 0 folder, 1 file
    char reserved2[3];
    int64_t fileSize;
};
static_assert(sizeof(DirectoryEntry) == 0x310, "DirectoryEntry");

// ---- mounting ----

Result QueryMountRomCacheSize(unsigned long * size)
{
    *size = 0;
    return ResultSuccess();
}

Result MountRom(const char * name, void *, unsigned long)
{
    Mount(name, GameRoot() + "/romfs");
    d3_pack_add_folder((GameRoot() + "/romfs").c_str());
    return ResultSuccess();
}

// One save folder per user id.
static std::string SaveFolder(const account::Uid & user)
{
    char id[40];
    snprintf(id, sizeof id, "%016llx%016llx", static_cast<unsigned long long>(user.data[1]),
             static_cast<unsigned long long>(user.data[0]));
    return SaveRoot() + "/" + id;
}

Result EnsureSaveData(const account::Uid & user)
{
    MakeDirs(SaveFolder(user));
    return ResultSuccess();
}

bool IsSaveDataExisting(const account::Uid & user)
{
    struct stat st;
    return stat(SaveFolder(user).c_str(), &st) == 0;
}

Result MountSaveData(const char * name, const account::Uid & user)
{
    MakeDirs(SaveFolder(user));
    Mount(name, SaveFolder(user));
    return ResultSuccess();
}

// Writes go straight to the host's files, so there is nothing to commit.
Result Commit(const char *)
{
    return ResultSuccess();
}

void Unmount(const char * name)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    Mounts().erase(name);
}

// Add-on content is not supported: there is none to mount.
Result QueryMountAddOnContentCacheSize(unsigned long * size, int)
{
    *size = 0;
    return ResultSuccess();
}

Result MountAddOnContent(const char *, int, void *, unsigned long)
{
    return PathNotFound();
}

// ---- files ----

}}  // namespace nn::fs

// An open file: a host file of its own, a stretch of a shared archive (src/host/pack.h), or a
// file inside the PS4 copy's .zar (src/host/zar.h).
struct HostFile {
    int fd;
    bool packed;        // fd is the archive's: not closed here, and only [base, base + size) is read
    long long base, size;
    void * zar;         // a file in a .zar (fd unused); size is its size
    struct PreloadBytes * memory;     // read ahead (d3_fs_preload): its bytes (held); size is theirs
};

// ---- reading ahead ----
// A mod can ask for a file to be read on a thread of its own, so that the game's thread that
// opens it later finds its bytes in memory instead of waiting on the drive (the Loose Files
// mod's files, src/mods/loose_files.cpp, which the game would otherwise read as it needs
// them). The bytes are kept until the mod lets them go (d3_fs_preload_drop).
//
// The bytes live on the host's heap (d3_host_malloc), not the game's: the game's heap is
// sized for the game and runs out if hundreds of megabytes of read-ahead land on it. At most
// PreloadMaxBytes() are held at once; the reading threads wait for the mod to let some go.
// A file the game needs at once and not yet begun is read by the game's own thread
// (d3_fs_preload_wait).
struct PreloadBytes {
    std::atomic<int> refs;
    long long size;
    char * data;
};

static PreloadBytes * PreloadBytesNew(long long size)
{
    void * p = d3_host_malloc(sizeof(PreloadBytes));
    char * data = static_cast<char *>(d3_host_malloc(size > 0 ? static_cast<size_t>(size) : 1));
    if (!p || !data)
    {
        d3_host_free(p);
        d3_host_free(data);
        return nullptr;
    }
    PreloadBytes * b = new (p) PreloadBytes;
    b->refs.store(1);
    b->size = size;
    b->data = data;
    return b;
}

static PreloadBytes * PreloadBytesHold(PreloadBytes * b)
{
    if (b)
    {
        b->refs.fetch_add(1);
    }
    return b;
}

static void PreloadBytesLetGo(PreloadBytes * b)
{
    if (b && b->refs.fetch_sub(1) == 1)
    {
        d3_host_free(b->data);
        b->~PreloadBytes();
        d3_host_free(b);
    }
}

struct Preload {
    bool started = false;
    bool done = false;
    long long counted = 0;          // bytes it adds to g_preloadHeld
    PreloadBytes * bytes = nullptr;   // null when the file could not be read
};
// At most 256 MB read ahead are held at once (D3_READ_AHEAD_MB changes it, for testing).
static long long PreloadMaxBytes()
{
    static const long long max = [] {
        const char * env = getenv("D3_READ_AHEAD_MB");
        long long mb = env && *env ? atoll(env) : 0;
        return (mb > 0 ? mb : 256) << 20;
    }();
    return max;
}
static std::mutex g_preloadLock;
static std::condition_variable g_preloadWake;      // reading threads: more to read, or room
static std::condition_variable g_preloadDone;      // waiters: a file was read
static std::map<std::string, Preload> g_preloads;    // by host path
static std::deque<std::string> g_preloadQueue;
static long long g_preloadHeld = 0;

static bool PreloadMayRead()
{
    if (g_preloadQueue.empty())
    {
        return false;
    }
    return g_preloadHeld < PreloadMaxBytes();
}

static void PreloadForget(std::map<std::string, Preload>::iterator it)
{
    g_preloadHeld -= it->second.counted;
    PreloadBytesLetGo(it->second.bytes);
    g_preloads.erase(it);
    g_preloadWake.notify_all();
}

static void PreloadThread()
{
    for (;;)
    {
        std::string host;
        {
            std::unique_lock<std::mutex> lock(g_preloadLock);
            g_preloadWake.wait(lock, PreloadMayRead);
            host = g_preloadQueue.front();
            g_preloadQueue.pop_front();
            auto it = g_preloads.find(host);
            if (it == g_preloads.end())
            {
                continue;
            }
            it->second.started = true;
        }
        HostFile file = {-1, false, 0, 0, nullptr, nullptr};
        bool packed = d3_pack_find(host.c_str(), &file.fd, &file.base, &file.size) != 0;
        file.packed = packed;
        if (!packed)
        {
            file.fd = open(host.c_str(), O_RDONLY | O_BINARY);
            struct stat st;
            file.size = file.fd >= 0 && fstat(file.fd, &st) == 0 ? st.st_size : -1;
        }
        PreloadBytes * bytes = nullptr;
        if (file.fd >= 0 && file.size >= 0)
        {
            {
                std::lock_guard<std::mutex> lock(g_preloadLock);
                auto it = g_preloads.find(host);
                if (it != g_preloads.end())
                {
                    it->second.counted = file.size;
                    g_preloadHeld += file.size;
                }
            }
            const auto began = std::chrono::steady_clock::now();
            bytes = PreloadBytesNew(file.size);
            long long done = 0;
            while (bytes && done < file.size)
            {
                unsigned long want = static_cast<unsigned long>(file.size - done);
                long long n = packed ? d3_pack_read(file.fd, file.base, file.size, done, bytes->data + done, want)
                                     : pread(file.fd, bytes->data + done, want, done);
                if (n <= 0)
                {
                    break;
                }
                done += n;
            }
            if (bytes && done != file.size)
            {
                PreloadBytesLetGo(bytes);
                bytes = nullptr;
            }
            d3_startup_add(D3_STARTUP_READS, std::chrono::duration<double>(std::chrono::steady_clock::now() - began).count(),
                           bytes ? file.size : 0);
        }
        if (!packed && file.fd >= 0)
        {
            close(file.fd);
        }
        std::lock_guard<std::mutex> lock(g_preloadLock);
        auto it = g_preloads.find(host);
        if (it != g_preloads.end())
        {
            it->second.done = true;
            it->second.bytes = bytes;
            if (!bytes)
            {
                g_preloadHeld -= it->second.counted;
                it->second.counted = 0;
            }
        }
        else
        {
            PreloadBytesLetGo(bytes);
        }
        g_preloadDone.notify_all();
        g_preloadWake.notify_all();
    }
}

// Starts reading a file the game will open (its game path, such as d3loose:/Appearance/1.app).
extern "C" void d3_fs_preload(const char * path);
// 1 when its bytes are in memory (or it could not be read), 0 while it is being read, -1 when
// it was not asked for.
extern "C" int d3_fs_preloaded(const char * path);
// For a file about to be opened: waits while a reading thread has it; one not begun yet is
// taken off the list, so that opening it reads it from the drive at once.
extern "C" void d3_fs_preload_wait(const char * path);
// Lets its bytes go.
extern "C" void d3_fs_preload_drop(const char * path);
// 1 while a reading thread has begun it (and not finished), 0 otherwise.
extern "C" int d3_fs_preload_begun(const char * path);

// ---- small files kept in memory ----
// The small files of a folder (the sound banks: about 300 bytes each, which the game
// opens by the hundred on arriving in an area, one per sound group, only to read a header)
// are read once on a thread of their own, and opened from memory from then on. One opened
// before that thread reaches it is read from the drive, as before.
static std::mutex g_keptLock;
static std::unordered_map<std::string, PreloadBytes *> g_kept;  // by KeptKey(host path)
static std::atomic<bool> g_keptAny{false};

static std::string KeptKey(std::string host)
{
    for (char & c : host)
    {
        if (c == '\\')
        {
            c = '/';
        }
#if defined(_WIN32) || defined(__APPLE__)
        else if (c >= 'A' && c <= 'Z')
        {
            c = static_cast<char>(c - 'A' + 'a');
        }
#endif
    }
    return host;
}

static PreloadBytes * KeptFind(const std::string & host)
{
    if (!g_keptAny.load(std::memory_order_acquire))
    {
        return nullptr;
    }
    std::lock_guard<std::mutex> lock(g_keptLock);
    auto it = g_kept.find(KeptKey(host));
    return it == g_kept.end() ? nullptr : PreloadBytesHold(it->second);
}

extern "C" void d3_fs_keep_small_files(const char * folder, const char * suffix, long long maxFile, long long maxAll);

namespace nn { namespace fs {

static HostFile * File(FileHandle file)
{
    return static_cast<HostFile *>(file.handle);
}

static long long ReadAt(const HostFile * f, void * buffer, unsigned long size, long long at)
{
    if (f->memory)
    {
        if (at >= f->size)
        {
            return 0;
        }
        long long n = f->size - at < static_cast<long long>(size) ? f->size - at : static_cast<long long>(size);
        memcpy(buffer, f->memory->data + at, static_cast<size_t>(n));
        return n;
    }
    if (f->zar)
    {
        return d3_zar_read(f->zar, at, buffer, size);
    }
    return f->packed ? d3_pack_read(f->fd, f->base, f->size, at, buffer, size) : pread(f->fd, buffer, size, at);
}

Result OpenFile(FileHandle * out, const char * path, int mode)
{
    std::string host;
    if (!Resolve(path, &host))
    {
        return NotMounted();
    }
    d3_startup_keepalive();
    const auto began = std::chrono::steady_clock::now();
    HostFile file = {-1, false, 0, 0, nullptr, nullptr};
    if (!(mode & 2))
    {
        std::lock_guard<std::mutex> lock(g_preloadLock);
        auto it = g_preloads.find(host);
        if (it != g_preloads.end() && it->second.done && it->second.bytes)
        {
            file.memory = PreloadBytesHold(it->second.bytes);
            file.size = file.memory->size;
            file.fd = 0;
        }
    }
    if (!(mode & 2) && !file.memory)
    {
        file.memory = KeptFind(host);
        if (file.memory)
        {
            file.size = file.memory->size;
            file.fd = 0;
        }
    }
    if (file.memory)
    {
    }
    else if (!(mode & 2) && d3_zar_path(host.c_str()))
    {
        // An archive the setup listed inside the player's .zar (ps4game-files.txt).
        file.zar = d3_zar_open(host.c_str(), &file.size);
        file.fd = file.zar ? 0 : -1;
    }
    else if (!(mode & 2) && d3_pack_find(host.c_str(), &file.fd, &file.base, &file.size))
    {
        file.packed = true;
    }
    else
    {
        file.fd = open(host.c_str(), ((mode & 2) ? O_RDWR : O_RDONLY) | O_BINARY);
        d3_startup_add(D3_STARTUP_OPENS, std::chrono::duration<double>(std::chrono::steady_clock::now() - began).count(), 0);
    }
    // D3_FS_TRACE=1 lists every file the game opens, and which ones were not there.
    static const bool trace = getenv("D3_FS_TRACE") != nullptr;
    if (trace)
    {
        fprintf(stderr, "fs: open %s%s\n", path,
                file.fd < 0 ? "  (not found)" : file.memory ? "  (read ahead)" : file.zar ? "  (.zar)" : file.packed ? "  (archive)" : "");
    }
    if (file.fd < 0)
    {
        return FromErrno();
    }
    HostFile * f = new HostFile(file);
    out->handle = f;
    if (g_headerFixup && !(mode & 2))
    {
        unsigned char header[16];
        if (ReadAt(f, header, sizeof header, 0) == static_cast<long long>(sizeof header) && g_headerFixup(path, header))
        {
            std::lock_guard<std::mutex> lock(g_headerMutex);
            g_headers[f].assign(header, header + sizeof header);
        }
    }
    return ResultSuccess();
}

void CloseFile(FileHandle file)
{
    HostFile * f = File(file);
    if (g_headerFixup)
    {
        std::lock_guard<std::mutex> lock(g_headerMutex);
        g_headers.erase(f);
    }
    if (f->memory)
    {
        PreloadBytesLetGo(f->memory);
    }
    else if (f->zar)
    {
        d3_zar_close(f->zar);
    }
    else if (!f->packed)
    {
        close(f->fd);
    }
    delete f;
}

Result GetFileSize(long * out, FileHandle file)
{
    const HostFile * f = File(file);
    if (f->packed || f->zar || f->memory)
    {
        *out = static_cast<long>(f->size);
        return ResultSuccess();
    }
    struct stat st;
    if (fstat(f->fd, &st) != 0)
    {
        return FromErrno();
    }
    *out = st.st_size;
    return ResultSuccess();
}

Result ReadFile(unsigned long * out, FileHandle file, long offset, void * buffer, unsigned long size)
{
    d3_startup_keepalive();
    const auto began = std::chrono::steady_clock::now();
    const HostFile * f = File(file);
    size_t done = 0;
    while (done < size)
    {
        long long n = ReadAt(f, static_cast<char *>(buffer) + done, size - done, offset + static_cast<long long>(done));
        if (n < 0)
        {
            return FromErrno();
        }
        if (n == 0)
        {
            break;
        }
        done += n;
    }
    if (g_headerFixup && offset < 16 && done)
    {
        std::lock_guard<std::mutex> lock(g_headerMutex);
        auto it = g_headers.find(f);
        if (it != g_headers.end())
        {
            for (size_t i = 0; offset + i < 16 && i < done; i++)
            {
                static_cast<unsigned char *>(buffer)[i] = it->second[offset + i];
            }
        }
    }
    if (!f->memory)     // (bytes read ahead were counted when the reading thread read them)
    {
        d3_startup_add(D3_STARTUP_READS, std::chrono::duration<double>(std::chrono::steady_clock::now() - began).count(),
                       static_cast<long long>(done));
    }
    *out = done;
    return ResultSuccess();
}

Result WriteFile(FileHandle file, long offset, const void * buffer, unsigned long size, const WriteOption &)
{
    size_t done = 0;
    while (done < size)
    {
        ssize_t n = pwrite(File(file)->fd, static_cast<const char *>(buffer) + done, size - done, offset + done);
        if (n < 0)
        {
            return FromErrno();
        }
        done += n;
    }
    return ResultSuccess();
}

Result CreateFile(const char * path, long size)
{
    std::string host;
    if (!Resolve(path, &host))
    {
        return NotMounted();
    }
    int fd = open(host.c_str(), O_RDWR | O_CREAT | O_EXCL | O_BINARY, 0644);
    if (fd < 0)
    {
        return FromErrno();
    }
    if (size > 0)
    {
        ftruncate(fd, size);
    }
    close(fd);
    return ResultSuccess();
}

Result DeleteFile(const char * path)
{
    std::string host;
    if (!Resolve(path, &host))
    {
        return NotMounted();
    }
    return unlink(host.c_str()) == 0 ? ResultSuccess() : FromErrno();
}

Result RenameFile(const char * from, const char * to)
{
    std::string hostFrom, hostTo;
    if (!Resolve(from, &hostFrom) || !Resolve(to, &hostTo))
    {
        return NotMounted();
    }
    struct stat st;
    if (stat(hostTo.c_str(), &st) == 0)
    {
        return PathAlreadyExists();
    }
    return rename(hostFrom.c_str(), hostTo.c_str()) == 0 ? ResultSuccess() : FromErrno();
}

// ---- directories ----

Result CreateDirectory(const char * path)
{
    std::string host;
    if (!Resolve(path, &host))
    {
        return NotMounted();
    }
    return mkdir(host.c_str(), 0755) == 0 ? ResultSuccess() : FromErrno();
}

Result DeleteDirectory(const char * path)
{
    std::string host;
    if (!Resolve(path, &host))
    {
        return NotMounted();
    }
    return rmdir(host.c_str()) == 0 ? ResultSuccess() : FromErrno();
}

static bool RemoveTree(const std::string & folder)
{
    DIR * dir = opendir(folder.c_str());
    if (!dir)
    {
        return false;
    }
    while (dirent * e = readdir(dir))
    {
        if (strcmp(e->d_name, ".") == 0 || strcmp(e->d_name, "..") == 0)
        {
            continue;
        }
        std::string child = folder + "/" + e->d_name;
        struct stat st;
        if (lstat(child.c_str(), &st) == 0 && S_ISDIR(st.st_mode))
        {
            RemoveTree(child);
        }
        else
        {
            unlink(child.c_str());
        }
    }
    closedir(dir);
    return rmdir(folder.c_str()) == 0;
}

Result DeleteDirectoryRecursively(const char * path)
{
    std::string host;
    if (!Resolve(path, &host))
    {
        return NotMounted();
    }
    return RemoveTree(host) ? ResultSuccess() : FromErrno();
}

Result OpenDirectory(DirectoryHandle * out, const char * path, int mode)
{
    std::string host;
    if (!Resolve(path, &host))
    {
        return NotMounted();
    }
    DIR * dir = opendir(host.c_str());
    if (getenv("D3_FS_TRACE"))
    {
        fprintf(stderr, "fs: folder %s -> %s%s\n", path, host.c_str(), dir ? "" : "  (not found)");
    }
    if (!dir)
    {
        return FromErrno();
    }
    Directory * d = new Directory;
    while (dirent * e = readdir(dir))
    {
        if (e->d_name[0] == '.')        // ".", ".." and host clutter such as .DS_Store
        {
            continue;
        }
        struct stat st;
        if (stat((host + "/" + e->d_name).c_str(), &st) != 0)
        {
            continue;
        }
        bool folder = S_ISDIR(st.st_mode);
        if ((folder && (mode & 1)) || (!folder && (mode & 2)))
        {
            d->entries.emplace_back(e->d_name, folder ? -1 : static_cast<int64_t>(st.st_size));
        }
    }
    closedir(dir);
    // The archives ps4game-files.txt lists in this folder (see Listed()).
    if ((mode & 2) && !Listed().empty())
    {
        std::string prefix = Slashes(host);
        while (!prefix.empty() && prefix.back() == '/')
        {
            prefix.pop_back();
        }
        prefix += "/";
        for (const auto & kv : Listed())
        {
            struct stat st;
            long long zarSize = 0;
            bool zar = d3_zar_path(kv.second.c_str());
            if (kv.first.compare(0, prefix.size(), prefix) == 0 && kv.first.find('/', prefix.size()) == std::string::npos
                && (zar ? d3_zar_size(kv.second.c_str(), &zarSize) == 0 : stat(kv.second.c_str(), &st) == 0))
            {
                if (zar)
                {
                    st.st_size = static_cast<decltype(st.st_size)>(zarSize);
                }
                std::string name = kv.first.substr(prefix.size());
                bool have = false;
                for (const auto & e : d->entries)
                {
                    have = have || e.first == name;
                }
                if (!have)
                {
                    d->entries.emplace_back(name, static_cast<int64_t>(st.st_size));
                }
            }
        }
    }
    out->handle = d;
    return ResultSuccess();
}

void CloseDirectory(DirectoryHandle handle)
{
    delete static_cast<Directory *>(handle.handle);
}

Result GetDirectoryEntryCount(long * out, DirectoryHandle handle)
{
    *out = static_cast<long>(static_cast<Directory *>(handle.handle)->entries.size());
    return ResultSuccess();
}

Result ReadDirectory(long * outCount, DirectoryEntry * entries, DirectoryHandle handle, long count)
{
    Directory * d = static_cast<Directory *>(handle.handle);
    long n = 0;
    while (n < count && d->next < d->entries.size())
    {
        const auto & e = d->entries[d->next++];
        memset(&entries[n], 0, sizeof(DirectoryEntry));
        strncpy(entries[n].name, e.first.c_str(), sizeof(entries[n].name) - 1);
        entries[n].directoryEntryType = e.second < 0 ? 0 : 1;
        entries[n].fileSize = e.second < 0 ? 0 : e.second;
        n++;
    }
    *outCount = n;
    return ResultSuccess();
}

}}  // namespace nn::fs

extern "C" void d3_fs_preload(const char * path)
{
    std::string host;
    if (!path || !Resolve(path, &host))
    {
        return;
    }
    static std::once_flag started;
    std::call_once(started, [] {
        for (int i = 0; i < 2; i++)
        {
            std::thread(PreloadThread).detach();
        }
    });
    std::lock_guard<std::mutex> lock(g_preloadLock);
    if (g_preloads.emplace(host, Preload()).second)
    {
        g_preloadQueue.push_back(host);
        g_preloadWake.notify_one();
    }
}

extern "C" int d3_fs_preloaded(const char * path)
{
    std::string host;
    if (!path || !Resolve(path, &host))
    {
        return -1;
    }
    std::lock_guard<std::mutex> lock(g_preloadLock);
    auto it = g_preloads.find(host);
    return it == g_preloads.end() ? -1 : it->second.done ? 1 : 0;
}

extern "C" void d3_fs_preload_drop(const char * path)
{
    std::string host;
    if (!path || !Resolve(path, &host))
    {
        return;
    }
    std::lock_guard<std::mutex> lock(g_preloadLock);
    auto it = g_preloads.find(host);
    if (it != g_preloads.end() && it->second.done)
    {
        PreloadForget(it);
    }
}

extern "C" void d3_fs_preload_wait(const char * path)
{
    std::string host;
    if (!path || !Resolve(path, &host))
    {
        return;
    }
    std::unique_lock<std::mutex> lock(g_preloadLock);
    auto it = g_preloads.find(host);
    if (it == g_preloads.end() || it->second.done)
    {
        return;
    }
    if (!it->second.started)
    {
        // Not begun: the caller reads it itself (as with no read-ahead), rather than wait for a
        // reading thread that may be busy, or slow on a busy machine. (Its place in the queue
        // stays; a reading thread skips it.)
        PreloadForget(it);
        return;
    }
    g_preloadDone.wait(lock, [&] {
        auto found = g_preloads.find(host);
        return found == g_preloads.end() || found->second.done;
    });
}

extern "C" int d3_fs_preload_begun(const char * path)
{
    std::string host;
    if (!path || !Resolve(path, &host))
    {
        return 0;
    }
    std::lock_guard<std::mutex> lock(g_preloadLock);
    auto it = g_preloads.find(host);
    return it != g_preloads.end() && it->second.started && !it->second.done ? 1 : 0;
}

extern "C" void d3_fs_keep_small_files(const char * folder, const char * suffix, long long maxFile, long long maxAll)
{
    std::string root;
    if (!folder || !Resolve(folder, &root))
    {
        return;
    }
    std::thread([root, name = std::string(folder), ending = std::string(suffix ? suffix : ""), maxFile, maxAll] {
        const auto began = std::chrono::steady_clock::now();
        // (Only the folder's own files: below it may be many large ones, such as the sounds.)
        std::vector<std::string> names;
        std::error_code error;
        for (std::filesystem::directory_iterator it(std::filesystem::u8path(root), error), end; !error && it != end;
             it.increment(error))
        {
            std::error_code typeError;
            std::string file = it->path().filename().generic_u8string();
            if (it->is_regular_file(typeError) && file.size() >= ending.size() &&
                KeptKey(file.substr(file.size() - ending.size())) == KeptKey(ending))
            {
                names.push_back(file);
            }
        }
        long long all = 0;
        int kept = 0;
        for (const std::string & relative : names)
        {
            const std::string host = root + "/" + relative;
            int fd = open(host.c_str(), O_RDONLY | O_BINARY);
            if (fd < 0)
            {
                continue;
            }
            struct stat st;
            PreloadBytes * bytes = nullptr;
            if (fstat(fd, &st) == 0 && st.st_size <= maxFile && all + st.st_size <= maxAll)
            {
                bytes = PreloadBytesNew(st.st_size);
                long long done = 0;
                while (bytes && done < st.st_size)
                {
                    long long n = pread(fd, bytes->data + done, static_cast<unsigned long>(st.st_size - done), done);
                    if (n <= 0)
                    {
                        break;
                    }
                    done += n;
                }
                if (bytes && done != st.st_size)
                {
                    PreloadBytesLetGo(bytes);
                    bytes = nullptr;
                }
            }
            close(fd);
            if (bytes)
            {
                all += bytes->size;
                kept++;
                std::lock_guard<std::mutex> lock(g_keptLock);
                PreloadBytes *& slot = g_kept[KeptKey(host)];
                PreloadBytesLetGo(slot);
                slot = bytes;
                g_keptAny.store(true, std::memory_order_release);
            }
        }
        fprintf(stderr, "fs: kept %d small files (%.1f MB) of %s in memory, read in %.0f ms\n", kept, all / 1048576.0,
                name.c_str(), std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - began).count());
    }).detach();
}
