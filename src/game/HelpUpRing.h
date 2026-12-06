#pragma once
// A probe (2026-12-07): the ring of a help up drawn by us, over the fallen's
// head, through the menu framework's HUD callback and its ImGui draw list
// -- the framework the panel is already built on -- where HelpUpPrompt.h
// draws it through SkyPrompt, another plugin, with a key that does nothing.
// Same four calls as HelpUpPrompt.h, from the same places (HelpUp.cpp).
// Nothing of it is in the save or on the actor.

#include <cstdint>

namespace RE
{
class Actor;
} // namespace RE

namespace ft::game
{

// Once, after the framework is loaded: registers the HUD callback, where
// the installed framework exports one. Without it nothing is drawn.
void InstallHelpUpRings();

// An attempt begun: `helper` raising `target`. An empty ring over `target`.
void ShowHelpUpRing(RE::Actor *helper, RE::Actor *target);

// Each tick while it lasts: the ring filled to `progress`, 0 to 1.
void UpdateHelpUpRing(std::uint32_t helperId, float progress);

// The attempt over, however it ended: the ring goes.
void HideHelpUpRing(std::uint32_t helperId);

// Every ring goes: the save message, a load.
void HideAllHelpUpRings();

} // namespace ft::game
