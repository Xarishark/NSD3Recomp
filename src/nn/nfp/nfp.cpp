// nn::nfp: amiibo.
//
// There is no NFC reader, so the port offers a pretend one (setting amiibo, issue #168). With the
// setting off, no device is ever found, as before. With it on, each controller slot has a reader,
// so the game tells the server the hero "has an NFC device" and the Switch's Legendary Portal
// Device (an item in Switch data only) can be used. Using it opens the scanning portal and the
// game starts looking for a figure; about a second later this file "places" the figure the
// setting names on the reader:
//   goblin  a Loot Goblin amiibo: the game opens a portal to the treasure realm
//   any     any other figure: the game summons a champion or rare pack (not in town)
// The game's own rules still apply, its cooldown between scans included.
//
// The game's reader code (the decomp's X/Client/Console/NX64NFP.cpp) only reads the tag's ID and
// its model info (which character it is); it never reads or writes the figure's saved data, so
// nothing here holds or needs an amiibo dump.
#include "nn/os/os_types.h"
#include "compat/d3_mod_settings.h"

#include <atomic>
#include <chrono>
#include <mutex>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <thread>

namespace nn { namespace os {
void InitializeEvent(EventType * event, bool signaled, EventClearMode mode);
void SignalEvent(EventType * event);
void ClearEvent(EventType * event);
}}

namespace nn { namespace nfp {

// The SDK's types, laid out as the game has them (nn/nfp/nfp_Types.h).
struct DeviceHandle {        // size 0x8
    uint32_t id;
    uint8_t reserved[4];
};
struct TagId {               // size 0x20
    uint8_t uid[10];
    uint8_t length;
    uint8_t reserved[21];
};
struct TagInfo {             // size 0x58
    TagId tagId;
    uint32_t protocol;
    uint32_t type;
    uint8_t reserved[48];
};
struct Date {
    int16_t year;
    int8_t month;
    int8_t day;
};
struct CommonInfo {          // size 0x40
    Date lastWriteDate;
    uint16_t writeCounter;
    uint8_t nfpVersion;
    uint8_t reserved1;
    uint32_t applicationAreaSize;
    uint8_t reserved2[52];
};
struct RegisterInfo {        // size 0x100
    uint8_t miiData[0x58];
    Date registerDate;
    char nickname[41];
    uint8_t fontRegion;
    uint8_t reserved[122];
};
struct ModelInfo {           // size 0x40
    uint8_t characterId[3];
    uint8_t seriesId;
    uint16_t numberingId;
    uint8_t nfpType;
    uint8_t reserved[57];
};
struct ApplicationAreaCreateInfo;
struct AmiiboSettingsStartParam;
static_assert(sizeof(DeviceHandle) == 0x8, "DeviceHandle");
static_assert(sizeof(TagInfo) == 0x58, "TagInfo");
static_assert(sizeof(CommonInfo) == 0x40, "CommonInfo");
static_assert(sizeof(RegisterInfo) == 0x100, "RegisterInfo");
static_assert(sizeof(ModelInfo) == 0x40, "ModelInfo");
enum ModelType { ModelType_Amiibo };
enum DeviceState {
    DeviceState_Init = 0,
    DeviceState_Search = 1,
    DeviceState_Active = 2,
    DeviceState_Deactive = 3,
    DeviceState_Mount = 4,
    DeviceState_Unexpected = 5,
};

}}  // namespace nn::nfp

namespace {
using nn::nfp::DeviceState;

// Module 115 (nfp). Description 64: no NFC device; 96: the tag was taken away.
nn::Result NfpResult(unsigned description) { return nn::Result{115u | description << 9}; }
nn::Result NoDevice() { return NfpResult(64); }
nn::Result TagGone() { return NfpResult(96); }

// One reader per controller slot (nn::hid's NpadId No1-No4 are 0-3; src/nn/hid/hid.cpp).
const int kReaders = 4;
// How long after the game starts looking the figure is placed, so the portal is seen opening.
const auto kPlaceDelay = std::chrono::milliseconds(1200);

enum Figure { Figure_None, Figure_Any, Figure_Goblin };

struct Reader {
    nn::os::SystemEventType * activate = nullptr;
    nn::os::SystemEventType * deactivate = nullptr;
    DeviceState state = nn::nfp::DeviceState_Init;
    bool placeDue = false;
    std::chrono::steady_clock::time_point placeAt;
    Figure placed = Figure_None;
};

std::mutex g_lock;
Reader g_readers[kReaders];
nn::os::SystemEventType * g_availability = nullptr;
Figure g_listed = Figure_None;      // the figure setting when the game last listed devices
std::thread g_thread;
std::atomic<bool> g_running{false};

void Log(const char * text, int reader)
{
    fprintf(stderr, "amiibo: %s (controller %d)\n", text, reader + 1);
}

Figure ChosenFigure()
{
    const char * value = d3_mod_str("amiibo");
    if (strcmp(value, "goblin") == 0)
    {
        return Figure_Goblin;
    }
    return d3_mod_on("amiibo") ? Figure_Any : Figure_None;
}

void NeverSignalled(nn::os::SystemEventType * event)
{
    memset(event, 0, sizeof(*event));
    nn::os::InitializeEvent(&event->event, false, nn::os::EventClearMode_ManualClear);
}

// The reader a handle names, or null (g_lock held by the caller).
Reader * Find(const nn::nfp::DeviceHandle & handle)
{
    return handle.id < static_cast<uint32_t>(kReaders) ? &g_readers[handle.id] : nullptr;
}

// Places the figure on readers that are due, and tells the game when the setting changes so it
// lists the readers again (a reader appears or goes away). Runs while nfp is initialized.
void Loop()
{
    while (g_running)
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        std::lock_guard<std::mutex> guard(g_lock);
        Figure figure = ChosenFigure();
        if (g_availability != nullptr && (figure == Figure_None) != (g_listed == Figure_None))
        {
            g_listed = figure;
            nn::os::SignalEvent(&g_availability->event);
        }
        auto now = std::chrono::steady_clock::now();
        for (int i = 0; i < kReaders; i++)
        {
            Reader & reader = g_readers[i];
            if (reader.placeDue && now >= reader.placeAt && reader.state == nn::nfp::DeviceState_Search)
            {
                reader.placeDue = false;
                if (figure == Figure_None)
                {
                    continue;
                }
                reader.placed = figure;
                reader.state = nn::nfp::DeviceState_Active;
                Log(figure == Figure_Goblin ? "Loot Goblin figure placed" : "figure placed", i);
                if (reader.activate != nullptr)
                {
                    nn::os::SignalEvent(&reader.activate->event);
                }
            }
        }
    }
}

}  // namespace

namespace nn { namespace nfp {

void Initialize()
{
    std::lock_guard<std::mutex> guard(g_lock);
    for (Reader & reader : g_readers)
    {
        reader = Reader();
    }
    if (!g_running)
    {
        g_running = true;
        g_thread = std::thread(Loop);
    }
}

void Finalize()
{
    if (g_running)
    {
        g_running = false;
        g_thread.join();
    }
    std::lock_guard<std::mutex> guard(g_lock);
    g_availability = nullptr;
}

Result ListDevices(DeviceHandle * handles, int * count, int max)
{
    std::lock_guard<std::mutex> guard(g_lock);
    // The game only tries the event (never clears it), and each listing tells the server the
    // reader was lost: clear it here, or it lists every frame and the scanning portal goes.
    if (g_availability != nullptr)
    {
        nn::os::ClearEvent(&g_availability->event);
    }
    g_listed = ChosenFigure();
    *count = 0;
    if (g_listed == Figure_None)
    {
        return NoDevice();
    }
    for (int i = 0; i < kReaders && i < max; i++)
    {
        memset(&handles[i], 0, sizeof(handles[i]));
        handles[i].id = static_cast<uint32_t>(i);
        (*count)++;
    }
    return ResultSuccess();
}

Result GetNpadId(unsigned int * npadId, const DeviceHandle & handle)
{
    std::lock_guard<std::mutex> guard(g_lock);
    if (Find(handle) == nullptr)
    {
        return NoDevice();
    }
    *npadId = handle.id;
    return ResultSuccess();
}

void AttachAvailabilityChangeEvent(os::SystemEventType * event)
{
    NeverSignalled(event);
    std::lock_guard<std::mutex> guard(g_lock);
    g_availability = event;
}

Result AttachActivateEvent(os::SystemEventType * event, const DeviceHandle & handle)
{
    NeverSignalled(event);
    std::lock_guard<std::mutex> guard(g_lock);
    Reader * reader = Find(handle);
    if (reader == nullptr)
    {
        return NoDevice();
    }
    reader->activate = event;
    return ResultSuccess();
}

Result AttachDeactivateEvent(os::SystemEventType * event, const DeviceHandle & handle)
{
    NeverSignalled(event);
    std::lock_guard<std::mutex> guard(g_lock);
    Reader * reader = Find(handle);
    if (reader == nullptr)
    {
        return NoDevice();
    }
    reader->deactivate = event;
    return ResultSuccess();
}

DeviceState GetDeviceState(const DeviceHandle & handle)
{
    std::lock_guard<std::mutex> guard(g_lock);
    Reader * reader = Find(handle);
    return reader != nullptr && ChosenFigure() != Figure_None ? reader->state : DeviceState_Init;
}

Result StartDetection(const DeviceHandle & handle)
{
    std::lock_guard<std::mutex> guard(g_lock);
    Reader * reader = Find(handle);
    if (reader == nullptr || ChosenFigure() == Figure_None)
    {
        return NoDevice();
    }
    reader->state = DeviceState_Search;
    reader->placed = Figure_None;
    reader->placeDue = true;
    reader->placeAt = std::chrono::steady_clock::now() + kPlaceDelay;
    Log("looking for a figure", static_cast<int>(handle.id));
    return ResultSuccess();
}

// Stopping takes the figure away again, ready for the next scan.
Result StopDetection(const DeviceHandle & handle)
{
    std::lock_guard<std::mutex> guard(g_lock);
    Reader * reader = Find(handle);
    if (reader == nullptr)
    {
        return NoDevice();
    }
    bool hadFigure = reader->placed != Figure_None;
    reader->state = DeviceState_Init;
    reader->placeDue = false;
    reader->placed = Figure_None;
    if (hadFigure && reader->deactivate != nullptr)
    {
        nn::os::SignalEvent(&reader->deactivate->event);
    }
    return ResultSuccess();
}

Result Mount(const DeviceHandle & handle, ModelType)
{
    std::lock_guard<std::mutex> guard(g_lock);
    Reader * reader = Find(handle);
    if (reader == nullptr)
    {
        return NoDevice();
    }
    if (reader->placed == Figure_None)
    {
        return TagGone();
    }
    reader->state = DeviceState_Mount;
    return ResultSuccess();
}

Result Unmount(const DeviceHandle & handle)
{
    std::lock_guard<std::mutex> guard(g_lock);
    Reader * reader = Find(handle);
    if (reader == nullptr)
    {
        return NoDevice();
    }
    if (reader->state == DeviceState_Mount)
    {
        reader->state = DeviceState_Active;
    }
    return ResultSuccess();
}

Result GetTagInfo(TagInfo * info, const DeviceHandle & handle)
{
    std::lock_guard<std::mutex> guard(g_lock);
    Reader * reader = Find(handle);
    if (reader == nullptr)
    {
        return NoDevice();
    }
    if (reader->placed == Figure_None)
    {
        return TagGone();
    }
    // A made-up 7-byte ID (an NTAG215's length), different for each figure kind and reader.
    memset(info, 0, sizeof(*info));
    static const uint8_t kUid[7] = {0x04, 0xD3, 0x16, 0x8A, 0x00, 0x00, 0x00};
    memcpy(info->tagId.uid, kUid, sizeof(kUid));
    info->tagId.uid[5] = static_cast<uint8_t>(reader->placed);
    info->tagId.uid[6] = static_cast<uint8_t>(handle.id);
    info->tagId.length = sizeof(kUid);
    info->protocol = 1u << 1;   // type A
    info->type = 1u << 1;       // type 2 tag
    return ResultSuccess();
}

Result GetModelInfo(ModelInfo * info, const DeviceHandle & handle)
{
    std::lock_guard<std::mutex> guard(g_lock);
    Reader * reader = Find(handle);
    if (reader == nullptr)
    {
        return NoDevice();
    }
    if (reader->placed == Figure_None)
    {
        return TagGone();
    }
    memset(info, 0, sizeof(*info));
    if (reader->placed == Figure_Goblin)
    {
        // The game's Loot Goblin check (NX64NFP.cpp anCharacterIdList): character 0x38C0, variant 0.
        info->characterId[0] = 0x38;
        info->characterId[1] = 0xC0;
        info->characterId[2] = 0x00;
    }
    else
    {
        // Any other character; the game treats every one alike.
        info->characterId[0] = 0x00;
        info->characterId[1] = 0x01;
        info->characterId[2] = 0x00;
    }
    info->nfpType = 0;   // a figure
    return ResultSuccess();
}

Result GetCommonInfo(CommonInfo * info, const DeviceHandle & handle)
{
    std::lock_guard<std::mutex> guard(g_lock);
    Reader * reader = Find(handle);
    if (reader == nullptr || reader->placed == Figure_None)
    {
        return reader == nullptr ? NoDevice() : TagGone();
    }
    memset(info, 0, sizeof(*info));
    info->lastWriteDate = Date{2019, 1, 1};
    info->nfpVersion = 0;
    info->applicationAreaSize = 0xd8;
    return ResultSuccess();
}

Result GetRegisterInfo(RegisterInfo * info, const DeviceHandle & handle)
{
    std::lock_guard<std::mutex> guard(g_lock);
    Reader * reader = Find(handle);
    if (reader == nullptr || reader->placed == Figure_None)
    {
        return reader == nullptr ? NoDevice() : TagGone();
    }
    memset(info, 0, sizeof(*info));
    info->registerDate = Date{2019, 1, 1};
    snprintf(info->nickname, sizeof(info->nickname), "%s", reader->placed == Figure_Goblin ? "Goblin" : "amiibo");
    return ResultSuccess();
}

// The figure's own saved data: the game's reading path never asks for it, and there is none.
Result CreateApplicationArea(const DeviceHandle &, const ApplicationAreaCreateInfo &) { return NoDevice(); }
Result OpenApplicationArea(const DeviceHandle &, unsigned int) { return NoDevice(); }
Result GetApplicationArea(void *, unsigned long *, const DeviceHandle &, unsigned long) { return NoDevice(); }
Result SetApplicationArea(const DeviceHandle &, const void *, unsigned long) { return NoDevice(); }
Result Flush(const DeviceHandle &) { return NoDevice(); }
Result Restore(const DeviceHandle &) { return NoDevice(); }
Result StartNicknameAndOwnerSettings(DeviceHandle *, bool *, RegisterInfo *, const AmiiboSettingsStartParam &, const TagInfo &) { return NoDevice(); }
Result StartGameDataEraser(DeviceHandle *, const AmiiboSettingsStartParam &, const TagInfo &) { return NoDevice(); }
Result StartRestorer(DeviceHandle *, const AmiiboSettingsStartParam &, const TagInfo &) { return NoDevice(); }

}}  // namespace nn::nfp
