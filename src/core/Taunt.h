#pragma once
// A follower drawing nearby enemies' attention onto themself (core/Rule.h,
// Taunt). No Skyrim.
//
// Skyrim has no threat table (dev/ACTIONS.md 10): an enemy's own target
// selector scores whom it knows and goes for the best -- the nearest one
// it has detected, mostly -- and once it has chosen anew it holds that
// choice for three seconds before it looks again. A taunt borrows exactly
// that: for each enemy it turns, the selector is left remembering that it
// chose the taunter just now, with a short hold. The engine's own update
// then points the enemy at them through its own setter, and when the hold
// is over the engine chooses again by its own score, where a taunter who
// stays close keeps them and one who walks away loses them. Nothing is
// forbidden to the enemy and nothing is held past a few seconds.
//
// Who is turned: enemies within reach whose own fight knows the taunter
// and whom the taunter can see, not already on them, those pressing
// someone else of the party first, then the nearest, a few at most. A taunt
// aimed at one enemy turns that one alone; aimed at one of the party, it
// guards them: only those on them, or on whoever of the party is helping
// them up, so the one kneeling by a fallen friend is covered too.

#include "Snapshot.h"

#include <cstdint>
#include <span>
#include <vector>

namespace ft
{

// The tuning a player can change one day (a Settings page, a follower's
// traits); the defaults are the ones decided 2026-12-04, the cap and the
// cooldown lowered after play on 2026-12-05 (three a taunt every 8 s drew
// the whole fight), and the cap and the holds set again 2026-12-06 with
// the cooldown at 20 s: three for 4 s each, or one alone for 8 s.
struct TauntStyle
{
    // How near an enemy must be to hear it: about a room's width.
    float reach{800.0f};
    // How many enemies a taunt at no one enemy turns at most: around the
    // taunter, or off one of the party they guard.
    int most{3};
    // How long each turned enemy's selector holds the taunter before it
    // chooses again by its own score. The engine's own hold after a new
    // choice is 3 s. Several drawn at once are held this long each.
    float holdSeconds{4.0f};
    // One enemy called out alone (a taunt aimed at an Enemy or Attacker)
    // is held longer: the taunt is narrower, so it is stronger. Decided
    // 2026-12-06: 8 s for one against 4 s each for up to three, where
    // every taunt had been 5 s for up to two.
    float singleHoldSeconds{8.0f};
    // What a taunt costs: this share of the taunter's maximum stamina.
    float staminaCost{0.20f};
    // An enemy this far from the taunter while the hold lasts is let go:
    // its selector is told to choose again at once.
    float letGoDistance{1600.0f};

    static constexpr float kReachMin = 200.0f, kReachMax = 2000.0f;
    static constexpr int kMostMin = 1, kMostMax = 8;
    static constexpr float kHoldMin = 1.0f, kHoldMax = 10.0f;
    static constexpr float kCostMin = 0.0f, kCostMax = 1.0f;

    [[nodiscard]] TauntStyle Clamped() const noexcept;
    [[nodiscard]] bool operator==(const TauntStyle &) const = default;
};

enum class TauntFocus : std::uint8_t;
// How long a taunt of this focus holds each enemy it turns
// (TauntStyle::singleHoldSeconds for one enemy, holdSeconds otherwise).
[[nodiscard]] float TauntHoldFor(const TauntStyle &style, TauntFocus focus) noexcept;

// Why a taunt turns no one, or Turns when it turns someone.
enum class TauntWhy : std::uint8_t
{
    Turns,      // at least one enemy to turn
    NoneNear,   // no enemy within reach
    AllOnUs,    // every enemy within reach is on the taunter already
    CannotTurn, // enemies within reach, none whose fight knows the taunter or in sight
    NoneOnThem  // guarding one of the party: no enemy within reach on them or their helper
};

// What a taunt is aimed at, from the rule's target: Around (the taunter
// themself), one enemy (an Enemy or Attacker target), or one of the party
// to guard (Ally, Player, Follower).
enum class TauntFocus : std::uint8_t
{
    Around,
    Enemy,
    Guard
};

struct TauntAim
{
    TauntFocus focus{TauntFocus::Around};
    ActorId who{0};
};

// The aim of a taunt by `self` at the rule's resolved `target`: an enemy
// among `enemies` is that enemy, one of `allies` (the player among them)
// is a guard, anything else -- themself -- is Around.
[[nodiscard]] TauntAim AimTaunt(ActorId self, ActorId target, std::span<const ActorView> allies,
                                std::span<const ActorView> enemies);

struct TauntPlan
{
    TauntWhy why{TauntWhy::NoneNear};
    // The enemies to turn, in order: those on someone else of the party
    // first, then the nearest. At most TauntStyle::most.
    std::vector<ActorId> enemies;
};

// Whom a taunt by `self` turns, from the views of the party and the
// enemies (Snapshot's allies and enemies; ActorView::taunt is the game's
// reading of each enemy).
[[nodiscard]] TauntPlan PlanTaunt(ActorId self, std::span<const ActorView> allies, std::span<const ActorView> enemies,
                                  float reach, int most, TauntAim aim = {});

[[nodiscard]] const char *ToString(TauntWhy why) noexcept;

} // namespace ft
