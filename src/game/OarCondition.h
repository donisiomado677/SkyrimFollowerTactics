#pragma once
// Open Animation Replacer's condition for the hand-over (game/Gesture.h).
//
// GP Offset Movement Animation plays one clip on its offset layer,
// GPMAOffsetAnimation.hkx, for every mod that uses it. The hand-over clip
// ships as an OAR submod (assets/OAR/), and OAR puts it in that slot only
// where this condition says yes: a giver reaching with a potion. Anyone
// else -- the player, another mod's offset -- keeps the slot as it was.
//
// Registered with OAR at SKSE's post-load message, the latest OAR takes a
// custom condition. No OAR, no condition, and no gesture: the potion is
// handed over at once (GestureReady).

namespace ft::game
{

// The condition's name, as the submod's config.json gives it.
inline constexpr const char *kOarConditionName = "FT_HandingOverPotion";

// At SKSE's post-load message.
void RegisterOarCondition();

// Whether OAR took the condition.
[[nodiscard]] bool OarConditionReady();

} // namespace ft::game
