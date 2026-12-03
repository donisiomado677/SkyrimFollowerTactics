#pragma once
// A follower handing a potion over with a gesture: the left arm reaches out
// with the bottle in the fist while the rest of them goes on running and
// fighting. The arm is GP Offset Movement Animation's offset layer
// (game/Gesture.h); what is decided here is when it begins, when the
// bottle changes hands and when the arm is let go, and what the ini says
// of it. No Skyrim.
//
// The clip is one reach, not a loop: up, held, down. The bottle is given
// at the held frame and the layer is stopped as the clip ends, so the arm
// comes down by the clip's own frames and the layer never wraps round.

#include <array>
#include <string>
#include <string_view>
#include <vector>

namespace ft
{

// `[Gesture]` in Data/SKSE/Plugins/FollowerTactics.ini.
struct GestureIni
{
    // Off, potions change hands at once, as before; on, only where GP
    // Offset Movement Animation is in the behaviour graphs (bGPMAInstalled).
    bool enabled{true};
    // The clip's frames: the one the arm is out at, where the bottle is
    // given, and how many there are in all, at so many a second.
    int handFrame{20};
    int frames{45};
    double fps{30.0};
    // The bottle shown in the fist, whatever potion is given: one model for
    // every giver, so its place below is set once. Under Data\Meshes.
    std::string bottle{"Clutter\\Potions\\PotionHealthLesser.nif"};
    // The bottle in the left fist, in the hand bone's own space: game
    // units, degrees about X, Y and Z (in that order), and a scale.
    // Set by eye in play on the default bottle (2026-12-03).
    std::array<float, 3> offset{9.7f, -2.5f, 6.7f};
    std::array<float, 3> rotation{-180.0f, 93.0f, -11.0f};
    float scale{1.08f};
    // What the left hand holds -- a shield, a second blade, a torch -- out
    // of sight while the arm is out, so the fist holds the bottle alone.
    bool hideLeftHand{true};
    // The Settings page's block for all of the above, live; off, the page
    // stays as it was and the ini is the only way in.
    bool showSettings{false};

    [[nodiscard]] double HandAt() const noexcept; // seconds from the start to the held frame
    [[nodiscard]] double Length() const noexcept; // seconds of the whole clip
};

// The text of the ini, as read; only `[Gesture]` is looked at. A value that
// does not read keeps the default and says so in `notes`; the frames are
// held to sense (the held frame within the clip, a clip of at least two).
[[nodiscard]] GestureIni ParseGestureIni(std::string_view text, std::vector<std::string> &notes);

// The ini's text with its `[Gesture]` section replaced by `ini` -- or one
// added at the end if it had none -- and every other line as it was: what
// the panel's Save writes back.
[[nodiscard]] std::string WithGestureSection(std::string_view text, const GestureIni &ini);

// The page's ranges for the bottle's place in the fist.
inline constexpr float kGestureOffsetLimit = 30.0f; // units each way
inline constexpr float kGestureScaleMin = 0.2f, kGestureScaleMax = 3.0f;
inline constexpr int kGestureFramesMax = 120;

// While walking over: begin the reach when the giver will be within a
// hand's reach by the time the arm is out, at the pace they have been
// keeping, so the bottle is given as they arrive and not before or long
// after. A pace too slow to read is taken as a walk's.
inline constexpr float kGestureSlowestPace = 110.0f; // units a second: blocking, drinking on the way
[[nodiscard]] bool GestureShouldBegin(float distance, float reach, float pace, double handAt) noexcept;

// A reach begun on the way whose giver is still not there this long after
// the arm was out is let go -- the arm comes down by the layer's own blend
// -- and may begin again, not before kGestureRetrySeconds, once they are
// near: the clip is not left to wrap round.
inline constexpr double kGestureGraceSeconds = 0.35;
inline constexpr double kGestureRetrySeconds = 1.0;
[[nodiscard]] bool GestureOverdue(double age, double handAt) noexcept;

} // namespace ft
