// The hand-over gesture's timing and its ini (core/Gesture.h). No Skyrim.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "core/Gesture.h"

#include <string>
#include <vector>

using namespace ft;
using Catch::Approx;

TEST_CASE("the gesture's defaults are the clip it was made with", "[gesture]")
{
    const GestureIni ini;
    REQUIRE(ini.enabled);
    REQUIRE(ini.hideLeftHand);
    // 45 frames at 30 a second, the arm out at the 20th.
    REQUIRE(ini.HandAt() == Approx(20.0 / 30.0));
    REQUIRE(ini.Length() == Approx(1.5));
    // The bottle's place, as set by eye in play.
    REQUIRE(ini.offset == std::array<float, 3>{9.7f, -2.5f, 6.7f});
    REQUIRE(ini.rotation == std::array<float, 3>{-180.0f, 93.0f, -11.0f});
    REQUIRE(ini.scale == 1.08f);
    // The page's block is off unless the ini asks for it.
    REQUIRE_FALSE(ini.showSettings);
    // One red health potion for every giver and every potion.
    REQUIRE(ini.bottle == "Clutter\\Potions\\PotionHealthLesser.nif");
}

TEST_CASE("the ini's [Gesture] section is read, and only it", "[gesture]")
{
    std::vector<std::string> notes;
    const GestureIni ini = ParseGestureIni(R"([Log]
level = debug
handFrame = 99

[Gesture]
enabled = false   ; for a while
handFrame = 18
frames = 40
fps = 30
offset = 1.5 -2 0
rotation = 90, 0, -45
scale = 0.8
bottle = Clutter\Potions\PotionMagicka01.nif
hideLeftHand = off
showSettings = yes
)",
                                           notes);
    REQUIRE(notes.empty());
    REQUIRE_FALSE(ini.enabled);
    REQUIRE(ini.handFrame == 18);
    REQUIRE(ini.frames == 40);
    REQUIRE(ini.offset == std::array<float, 3>{1.5f, -2.0f, 0.0f});
    REQUIRE(ini.rotation == std::array<float, 3>{90.0f, 0.0f, -45.0f});
    REQUIRE(ini.scale == 0.8f);
    REQUIRE(ini.bottle == "Clutter\\Potions\\PotionMagicka01.nif");
    REQUIRE_FALSE(ini.hideLeftHand);
    REQUIRE(ini.showSettings);
}

TEST_CASE("a value that does not read keeps the default, and says so", "[gesture]")
{
    std::vector<std::string> notes;
    const GestureIni ini = ParseGestureIni("[Gesture]\nfps = fast\noffset = 1 2\nenabled = yse\n", notes);
    REQUIRE(notes.size() == 3);
    REQUIRE(ini.fps == 30.0);
    REQUIRE(ini.offset == GestureIni{}.offset);
    REQUIRE(ini.enabled);

    // The held frame must be within the clip.
    notes.clear();
    const GestureIni outside = ParseGestureIni("[Gesture]\nhandFrame = 50\nframes = 45\n", notes);
    REQUIRE(notes.size() == 1);
    REQUIRE(outside.handFrame == 22);
}

TEST_CASE("the reach begins so the arm is out as they arrive", "[gesture]")
{
    const double handAt = 20.0 / 30.0; // 0.67 s
    constexpr float kReach = 256.0f;
    // Already within a hand's reach: at once.
    REQUIRE(GestureShouldBegin(200.0f, kReach, 0.0f, handAt));
    // Running at 250 a second: 0.67 s is 167 units out from the reach.
    REQUIRE(GestureShouldBegin(256.0f + 160.0f, kReach, 250.0f, handAt));
    REQUIRE_FALSE(GestureShouldBegin(256.0f + 200.0f, kReach, 250.0f, handAt));
    // A pace too slow to read is taken as the slowest walk, not as standing still.
    REQUIRE(GestureShouldBegin(256.0f + 70.0f, kReach, 0.0f, handAt));
    REQUIRE_FALSE(GestureShouldBegin(256.0f + 100.0f, kReach, 0.0f, handAt));
}

TEST_CASE("a reach whose giver is not there in time is let go before the clip wraps", "[gesture]")
{
    const double handAt = 20.0 / 30.0;
    REQUIRE_FALSE(GestureOverdue(0.5, handAt));
    REQUIRE_FALSE(GestureOverdue(handAt + 0.3, handAt));
    REQUIRE(GestureOverdue(handAt + 0.4, handAt));
    // Let go before the clip's 1.5 s, so the layer never starts it again.
    REQUIRE(handAt + kGestureGraceSeconds < 1.5);
}

TEST_CASE("the panel's save rewrites the [Gesture] section and nothing else", "[gesture]")
{
    GestureIni tuned;
    tuned.offset = {1.5f, -2.0f, 0.25f};
    tuned.rotation = {90.0f, 0.0f, -45.0f};
    tuned.scale = 0.8f;
    tuned.handFrame = 18;
    tuned.hideLeftHand = false;
    tuned.bottle = "Clutter\\Potions\\PotionStamina01.nif";

    const std::string before = "; top\n[Log]\nlevel = info\n\n[Gesture]\noffset = 9 9 9\n; old note\n\n[Interface]\n"
                               "language = auto\n";
    const std::string after = WithGestureSection(before, tuned);
    // The other sections, as they were, in their places.
    REQUIRE(after.find("[Log]\nlevel = info\n") != std::string::npos);
    REQUIRE(after.find("[Interface]\nlanguage = auto\n") != std::string::npos);
    REQUIRE(after.find("9 9 9") == std::string::npos);
    REQUIRE(after.find("old note") == std::string::npos);
    REQUIRE(after.find("[Gesture]") < after.find("[Interface]"));

    std::vector<std::string> notes;
    const GestureIni back = ParseGestureIni(after, notes);
    REQUIRE(notes.empty());
    REQUIRE(back.offset == tuned.offset);
    REQUIRE(back.rotation == tuned.rotation);
    REQUIRE(back.scale == tuned.scale);
    REQUIRE(back.handFrame == 18);
    REQUIRE(back.bottle == tuned.bottle);
    REQUIRE_FALSE(back.hideLeftHand);

    // No section yet: added at the end. No file at all: the section alone.
    REQUIRE_FALSE(back.showSettings);
    const std::string added = WithGestureSection("[Log]\nlevel = info", tuned);
    REQUIRE(added.rfind("[Log]\nlevel = info\n\n[Gesture]\n", 0) == 0);
    REQUIRE(WithGestureSection("", tuned).rfind("[Gesture]\n", 0) == 0);
}
