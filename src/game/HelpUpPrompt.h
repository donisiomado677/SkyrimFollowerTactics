#pragma once
// The look of a help up (game/HelpUp.h): a ring over the fallen that fills
// for as long as the helper stays by them, and empties when they are knocked
// about or pushed away (core's HelpUpProgress). Drawn by SkyPrompt, another
// SKSE plugin, through its header-only API (extern/SkyPrompt, MIT): a hint
// prompt anchored to the fallen's reference, its ring filled by `progress`.
// Nothing of it is in the save or the actor: without SkyPrompt, or with
// `[Interface] helpUpRing = false`, nothing shows and a help up raises the
// same. A prompt whose key is shown and does nothing is the price of the
// ring: SkyPrompt draws every prompt with a key.

#include <cstdint>

namespace RE
{
class Actor;
} // namespace RE

namespace ft::game
{

// Once, after data is loaded (SkyPrompt's header looks its DLL up on the
// first call and keeps the answer): asks SkyPrompt for a client id, if the
// ini allows and it is installed.
void InstallHelpUpPrompts();

// An attempt begun: `helper` raising `target`. Shows the ring over `target`,
// empty, if a slot is free.
void ShowHelpUpPrompt(RE::Actor *helper, RE::Actor *target);

// Each tick while it lasts: the ring filled to `progress`, 0 to 1.
void UpdateHelpUpPrompt(std::uint32_t helperId, float progress);

// The attempt over, however it ended: the ring goes.
void HideHelpUpPrompt(std::uint32_t helperId);

// Every ring goes: the save message, a load.
void HideAllHelpUpPrompts();

} // namespace ft::game
