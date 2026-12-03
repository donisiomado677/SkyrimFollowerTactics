#pragma once
// The hand-over gesture (core/Gesture.h): the left arm out with the bottle
// in the fist, on GP Offset Movement Animation's offset layer, so the rest
// of the giver runs and fights on. The clip on that layer is the hand-over
// only through Open Animation Replacer (OarCondition.h), and only for a
// giver reaching. Without either mod -- bGPMAInstalled false, or no OAR --
// or with `[Gesture] enabled = false`, nothing here does anything and
// potions change hands at once, as before.
//
// A gesture is a request in flight, as a walk is: the giver's other rules
// wait while it lasts (Tactics.cpp, MidRequest). What it changes on the
// giver -- the offset layer, the left hand hidden, a bottle in the fist --
// is put back when it ends, however it ends: the clip's end, a load, the
// save message. Game thread.

#include "core/Gesture.h"
#include "game/Actions.h"

#include <cstdint>

namespace RE
{
class Actor;
} // namespace RE

namespace ft::game
{

// Read [Gesture] from the ini; once, at the data load.
void LoadGestureSettings();

// Whether `giver` can reach out with a bottle now: the gesture on, the
// offset layer in their graph, their 3D loaded, and no gesture of theirs
// already under way.
[[nodiscard]] bool GestureReady(RE::Actor *giver);

// Whether a gesture of `actor`'s is under way, and how long since it began.
[[nodiscard]] bool Gesturing(const RE::Actor *actor);
[[nodiscard]] double GestureAge(const RE::Actor *actor, double now);
[[nodiscard]] double GestureHandAt();

// Whether `actorId` is reaching, asked from any thread: Open Animation
// Replacer's condition (OarCondition.h) asks from the animation threads.
[[nodiscard]] bool ReachingAnyThread(std::uint32_t actorId);

// Begin the reach: the left hand's own load out of sight, the potion's
// model in the fist, the arm out. The bottle is not given yet.
// `holdSeconds`, for a try from the panel, keeps it up that long, the clip
// going round; otherwise it ends with the clip.
void BeginGesture(RE::Actor *giver, std::uint32_t potionForm, double now, double holdSeconds = 0.0);

// The giver is within reach: hand the potion to `targetId` at the held
// frame -- now, if the arm is out already -- and let the arm come down by
// the clip's frames. Begins the reach first if it was not under way.
// Requested; the hand-over itself is logged as any is (potion.given).
[[nodiscard]] ActionResult GiveWithGesture(RE::Actor *giver, std::uint32_t potionForm, std::uint32_t targetId,
                                           double now);

// Let the reach go before anything was given: the arm comes down by the
// layer's own blend, the hand is put back as it was.
void CancelGesture(RE::Actor *giver, const char *why);

// Every short tick while any gesture is under way: hand over on the held
// frame, put everything back at the clip's end.
void TickGestures(double now);
[[nodiscard]] bool AnyGestureInFlight();

// The panel's (Settings page, game/ui/Menu.cpp): the ini's [Gesture] as
// it stands, changed live -- a bottle in a fist moves at once -- written
// back to the ini, and a try on one follower that keeps the arm up a while
// with a bottle of theirs (or the player's) in the fist and gives nothing.
// Any thread; the game is touched from a task.
inline constexpr double kTrySeconds = 8.0;
[[nodiscard]] ft::GestureIni GestureSettings();
void SetGestureSettings(const ft::GestureIni &ini);
[[nodiscard]] bool SaveGestureSettings();
void TryGesture(std::uint32_t actorId);

// Put everything back now: the save message (nothing of ours in the file).
void EndAllGestures(const char *why);
// Forget every gesture: a load, where the 3D is built anew.
void ResetGestures();

} // namespace ft::game
