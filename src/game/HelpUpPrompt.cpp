#include "game/HelpUpPrompt.h"

#include "core/Files.h"
#include "core/I18n.h"
#include "core/LogSettings.h"
#include "game/Log.h"

#include <SkyPrompt/API.hpp>

#include <algorithm>
#include <array>
#include <atomic>
#include <span>
#include <string>
#include <vector>

namespace ft::game
{
namespace
{

using ft::i18n::Tr;

// Our own SkyPrompt theme, asked for our prompts alone, so the player's
// settings for every other mod's prompts stay as they are:
// SKSE/Plugins/SkyPrompt/themes/<this>.json (assets/SkyPrompt/themes), its
// file name without the extension.
constexpr std::string_view kTheme = "FollowerTactics_HelpUp";

// The key drawn in the ring: an arrow up, "getting up". SkyPrompt draws the
// arrow keys and the d-pad with one picture whatever the device in use, where
// any other key's picture is the keyboard's or the pad's (and the pad's
// circle, a PlayStation's, only with one plugged in). Left empty, SkyPrompt
// draws its first default key, 1, read as a call to press it; its Skyrim
// emblem (kSkyrim) was used before 2026-12-06. A hint blocks no input, so
// the key goes on doing what the game binds it to.
constexpr std::array<std::pair<RE::INPUT_DEVICE, SkyPromptAPI::ButtonID>, 2> kNoKey{{
    {RE::INPUT_DEVICE::kKeyboard, RE::BSKeyboardDevice::Key::kUp},
    {RE::INPUT_DEVICE::kGamepad, SKSE::InputMap::kGamepadButtonOffset_DPAD_UP},
}};

// SkyPrompt keeps the sink's address and asks it for its prompts while it
// draws, so each ring lives in a slot that never moves; as many as can be
// helped up at once in any party worth the name.
constexpr std::size_t kSlots = 8;

// Short of 0 and 1: SkyPrompt reads a hint's ring at either end as finished
// and drops the prompt (kDeclined).
constexpr float kLeast = 0.01f;
constexpr float kMost = 0.99f;

SkyPromptAPI::ClientID g_client = 0;

class Sink final : public SkyPromptAPI::PromptSink
{
  public:
    void ProcessEvent(SkyPromptAPI::PromptEvent event) const override
    {
        // Ended on SkyPrompt's side (shown too long, another mod's prompt
        // took the place): the next tick sends it again.
        switch (event.type)
        {
        case SkyPromptAPI::kAccepted:
        case SkyPromptAPI::kDeclined:
        case SkyPromptAPI::kRemovedByMod:
        case SkyPromptAPI::kTimingOut:
        case SkyPromptAPI::kTimeout:
            ended.store(static_cast<int>(event.type) + 1);
            break;
        default:
            break;
        }
    }

    std::span<const SkyPromptAPI::Prompt> GetPrompts() const override
    {
        return prompts;
    }

    // Written on the game thread, read by SkyPrompt as it draws. The text
    // is set only while nothing is shown; the progress is one aligned float.
    mutable std::array<SkyPromptAPI::Prompt, 1> prompts{SkyPromptAPI::Prompt()};
    // The event that ended it on SkyPrompt's side, +1; 0 for none.
    mutable std::atomic<int> ended{0};
};

struct Slot
{
    std::uint32_t helperId = 0; // 0: free
    std::string text;
    Sink sink;
    bool sentOnce = false;
    bool lastSent = false;
};

std::array<Slot, kSlots> g_slots;

Slot *SlotOf(std::uint32_t helperId)
{
    if (!helperId)
        return nullptr;
    for (Slot &slot : g_slots)
        if (slot.helperId == helperId)
            return &slot;
    return nullptr;
}

// Send, or send again; what SkyPrompt answered is logged at debug only when
// it changes, to learn from play whether a prompt already queued takes the
// new fill (it reads GetPrompts as it draws) or needs sending.
void Send(Slot &slot)
{
    const bool sent = SkyPromptAPI::SendPrompt(&slot.sink, g_client);
    if (!slot.sentOnce || sent != slot.lastSent)
        log::actions.debug("help up ring for {:08X}: SkyPrompt {} it (progress {:.2f})", slot.helperId,
                           sent ? "queued" : "refused", slot.sink.prompts[0].progress);
    slot.sentOnce = true;
    slot.lastSent = sent;
}

void Free(Slot &slot)
{
    if (!slot.helperId)
        return;
    // Before anything about the sink changes: SkyPrompt must let go of it.
    SkyPromptAPI::RemovePrompt(&slot.sink, g_client);
    slot.helperId = 0;
    slot.sentOnce = false;
    slot.lastSent = false;
    slot.sink.ended.store(0);
}

} // namespace

void InstallHelpUpPrompts()
{
    std::vector<std::string> notes;
    const bool wanted =
        ft::log::ParseIniSettings(ft::ReadText("Data/SKSE/Plugins/FollowerTactics.ini"), notes).helpUpRing;
    if (!wanted)
    {
        log::plugin.info("help up ring: off in the ini");
        return;
    }
    g_client = SkyPromptAPI::RequestClientID();
    if (g_client)
    {
        // Its size, and its place over the head rather than beside it.
        const bool themed = SkyPromptAPI::RequestTheme(g_client, kTheme);
        log::plugin.info("help up ring: SkyPrompt client {}, theme {}", g_client,
                         themed ? kTheme : std::string_view{"missing -- SkyPrompt's own"});
    }
    else
        log::plugin.info("help up ring: SkyPrompt not installed (or too old) -- no ring");
}

void ShowHelpUpPrompt(RE::Actor *helper, RE::Actor *target)
{
    if (!g_client || !helper || !target)
        return;
    const std::uint32_t helperId = helper->GetFormID();
    Slot *slot = SlotOf(helperId);
    if (slot)
        Free(*slot); // a new attempt of theirs: the old ring is stale
    else
    {
        const auto free = std::find_if(g_slots.begin(), g_slots.end(), [](const Slot &s) { return !s.helperId; });
        if (free == g_slots.end())
            return;
        slot = &*free;
    }
    slot->helperId = helperId;
    // What is going on, not what to do: "Helping", over the one being helped.
    slot->text = Tr("Helping");
    slot->sink.prompts[0] =
        SkyPromptAPI::Prompt(slot->text, static_cast<SkyPromptAPI::EventID>(slot - g_slots.data()), 0,
                             SkyPromptAPI::kHint, target->GetFormID(), kNoKey, 0xFFFFFFFF, kLeast);
    Send(*slot);
}

void UpdateHelpUpPrompt(std::uint32_t helperId, float progress)
{
    Slot *slot = g_client ? SlotOf(helperId) : nullptr;
    if (!slot)
        return;
    slot->sink.prompts[0].progress = std::clamp(progress, kLeast, kMost);
    if (const int ended = slot->sink.ended.exchange(0))
        log::actions.debug("help up ring for {:08X}: SkyPrompt ended it (event {}); sending again", helperId,
                           ended - 1);
    Send(*slot);
}

void HideHelpUpPrompt(std::uint32_t helperId)
{
    if (Slot *slot = g_client ? SlotOf(helperId) : nullptr)
        Free(*slot);
}

void HideAllHelpUpPrompts()
{
    if (!g_client)
        return;
    for (Slot &slot : g_slots)
        Free(slot);
}

} // namespace ft::game
