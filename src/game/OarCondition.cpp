#include "game/OarCondition.h"

#include "game/Gesture.h"
#include "game/Log.h"

#include <API/OpenAnimationReplacerAPI-Conditions.h>

#include <atomic>

namespace ft::game
{
namespace
{

std::atomic_bool g_ready{false};

// True for an actor reaching out with a potion. OAR asks it on the
// animation threads, when a graph starts the offset layer's clip.
class HandingOverPotion : public ::Conditions::CustomCondition
{
  public:
    static constexpr std::string_view CONDITION_NAME{kOarConditionName};

    [[nodiscard]] RE::BSString GetName() const override
    {
        // The constant the view was made from: a C string, ended as one.
        return kOarConditionName;
    }

    [[nodiscard]] RE::BSString GetDescription() const override
    {
        return "Follower Tactics: true while this actor is reaching out to hand a potion over.";
    }

    // OAR checks the loaded Follower Tactics is at least this.
    [[nodiscard]] REL::Version GetRequiredVersion() const override
    {
        return {0, 5, 0};
    }

    [[nodiscard]] RE::BSString GetCurrent(RE::TESObjectREFR *refr) const override
    {
        return Reaching(refr) ? "reaching out with a potion" : "not handing anything over";
    }

  protected:
    bool EvaluateImpl(RE::TESObjectREFR *refr, RE::hkbClipGenerator *, void *) const override
    {
        return Reaching(refr);
    }

  private:
    static bool Reaching(const RE::TESObjectREFR *refr)
    {
        return refr && ReachingAnyThread(refr->GetFormID());
    }
};

} // namespace

void RegisterOarCondition()
{
    if (!OAR_API::Conditions::GetAPI(OAR_API::Conditions::InterfaceVersion::Latest))
    {
        log::plugin.info("Open Animation Replacer not found: potions are handed over without the gesture");
        return;
    }
    using OAR_API::Conditions::APIResult;
    const APIResult result = OAR_API::Conditions::AddCustomCondition<HandingOverPotion>();
    // Already there is ours from an earlier call; fine either way.
    const bool ok = result == APIResult::OK || result == APIResult::AlreadyRegistered;
    g_ready.store(ok, std::memory_order_relaxed);
    if (ok)
        log::plugin.info("Open Animation Replacer: condition {} registered", kOarConditionName);
    else
        log::plugin.warn("Open Animation Replacer refused condition {} ({}): no hand-over gesture", kOarConditionName,
                         static_cast<int>(result));
}

bool OarConditionReady()
{
    return g_ready.load(std::memory_order_relaxed);
}

} // namespace ft::game
