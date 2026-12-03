#include "game/Gesture.h"

#include "core/Files.h"
#include "core/Gesture.h"
#include "core/Snapshot.h"
#include "game/Approach.h"
#include "game/Bag.h"
#include "game/Log.h"
#include "game/OarCondition.h"
#include "game/Util.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <fstream>
#include <mutex>
#include <numbers>
#include <shared_mutex>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace ft::game
{
namespace
{

// GP Offset Movement Animation's own names (its Nexus page): the variable
// its patch puts in the graph, the events that start and stop the layer,
// and which arms it moves -- 2 is the left alone, the game keeping the
// right arm and the body.
constexpr const char *kInstalledVar = "bGPMAInstalled";
constexpr const char *kStartEvent = "OffsetGPMA";
constexpr const char *kStopEvent = "OffsetGPMAStop";
constexpr const char *kTypeVar = "iGPMAOffsetType";
constexpr std::int32_t kLeftArmOnly = 2;
constexpr std::int32_t kBothArms = 0;

// The skeleton's nodes: the left hand's bone, and where the engine puts
// what is held in the left hand -- a shield, a left-hand weapon, a torch.
constexpr const char *kLeftHandBone = "NPC L Hand [LHnd]";
constexpr const char *kLeftHandItem = "SHIELD";
constexpr const char *kBottleName = "FT Give Bottle";
// What the left hand's load is shrunk to: too small to see, not zero.
constexpr float kShrunk = 0.001f;

// Read on the game thread, set by the panel on the render thread.
std::mutex g_iniLock;
ft::GestureIni g_iniShared;
ft::GestureIni Ini()
{
    std::lock_guard lock(g_iniLock);
    return g_iniShared;
}
constexpr const char *kIniPath = "Data/SKSE/Plugins/FollowerTactics.ini";

enum class Phase : std::uint8_t
{
    Reaching, // the arm going out; nothing to give yet
    Giving,   // within reach: the bottle goes at the held frame
    Lowering  // given, or let go: the arm coming down
};

struct Gesture
{
    RE::ActorHandle giver;
    std::uint32_t giverId = 0;
    std::uint32_t potion = 0;
    std::uint32_t targetId = 0;
    double startedAt = 0.0;
    double endsAt = 0.0; // when the layer is stopped and the hand put back
    Phase phase = Phase::Reaching;
    // The left hand's own load -- what hangs under its SHIELD node -- made
    // too small to see, with the scale each had. Not culled: the engine
    // shows a weapon node again every frame as it sees fit, a scale it
    // leaves alone.
    std::vector<std::pair<RE::NiPointer<RE::NiAVObject>, float>> shrunk;
    RE::NiPointer<RE::NiAVObject> bottle; // in the fist: this giver's own copy
    RE::NiPointer<RE::NiNode> hand;
};

// Game thread; the count for the ticker's thread.
std::vector<Gesture> g_gestures;
std::atomic_int g_inFlight{0};

// Who is reaching, for Open Animation Replacer's condition (OarCondition.h),
// which the animation threads ask while a graph picks its clip: a copy of
// the givers' ids, under a lock of its own.
std::shared_mutex g_reachingLock;
std::vector<std::uint32_t> g_reaching;

void Counted()
{
    g_inFlight.store(static_cast<int>(g_gestures.size()), std::memory_order_relaxed);
    std::unique_lock lock(g_reachingLock);
    g_reaching.clear();
    for (const Gesture &g : g_gestures)
        g_reaching.push_back(g.giverId);
}

std::vector<Gesture>::iterator Find(std::uint32_t giverId)
{
    return std::find_if(g_gestures.begin(), g_gestures.end(),
                        [giverId](const Gesture &g) { return g.giverId == giverId; });
}

RE::NiAVObject *Node(RE::Actor *actor, const char *name)
{
    auto *root = actor ? actor->Get3D(false) : nullptr;
    return root ? root->GetObjectByName(name) : nullptr;
}

// One bottle for every giver and every potion: the ini's model (a red
// health potion by default), so its place in the fist is set once. Each
// giver has a copy of their own, made once and hung on their hand for each
// gesture: copies of the model's shapes under a plain node of ours, the
// engine's cached model untouched -- its root is a BSFadeNode, which
// nothing fades in under a skeleton, and carries the collision. Dropped on
// a load.
std::unordered_map<std::uint32_t, RE::NiPointer<RE::NiAVObject>> g_bottles;

RE::NiPointer<RE::NiAVObject> MakeBottle(const std::string &path)
{
    RE::NiPointer<RE::NiNode> model;
    RE::BSModelDB::DBTraits::ArgsType args{};
    if (RE::BSModelDB::Demand(path.c_str(), model, args) != RE::BSResource::ErrorCode::kNone || !model)
    {
        const std::string meshes = "Meshes\\" + path;
        if (RE::BSModelDB::Demand(meshes.c_str(), model, args) != RE::BSResource::ErrorCode::kNone || !model)
        {
            log::actions.warn("gesture: the bottle {} did not load", path);
            return nullptr;
        }
    }
    // The engine's own model is left as it is: it is the cache's, shared by
    // every bottle of its kind in the world. Its visible shapes are copied
    // one by one; its collision (bhk..., on the root) is not -- the deep
    // copy through a stream crashed on it (2026-12-03, bhkConvexVerticesShape).
    auto *holder = RE::NiNode::Create(0);
    if (!holder)
        return nullptr;
    RE::NiPointer<RE::NiNode> keepHolder(holder);
    std::size_t shapes = 0;
    auto &children = model->GetChildren();
    for (decltype(children.capacity()) i = 0; i < children.capacity(); ++i)
    {
        const auto &child = children[i];
        if (!child)
            continue;
        // A shape, or a node of shapes; anything else on the root (an
        // extra, a light) is left behind.
        auto *copy = child->Clone();
        const RE::NiPointer<RE::NiObject> keepCopy(copy); // freed if not kept below
        RE::NiAVObject *object = nullptr;
        if (auto *shape = copy ? copy->AsGeometry() : nullptr)
            object = shape;
        else if (auto *node = copy ? copy->AsNode() : nullptr)
            object = node;
        if (!object)
            continue;
        object->SetAppCulled(false);
        holder->AttachChild(object, true);
        ++shapes;
    }
    holder->name = kBottleName;
    log::actions.debug("gesture: a bottle made from {}: {} shape(s), at {}", path, shapes,
                       static_cast<const void *>(holder));
    if (shapes == 0)
        return nullptr;
    return RE::NiPointer<RE::NiAVObject>(holder);
}

RE::NiPointer<RE::NiAVObject> BottleFor(std::uint32_t giverId, const std::string &path)
{
    if (const auto it = g_bottles.find(giverId); it != g_bottles.end() && it->second)
        return it->second;
    auto bottle = MakeBottle(path);
    if (bottle)
        g_bottles[giverId] = bottle;
    return bottle;
}

void PlaceBottle(RE::NiAVObject &bottle)
{
    const ft::GestureIni ini = Ini();
    constexpr float kDeg = std::numbers::pi_v<float> / 180.0f;
    bottle.local.translate = {ini.offset[0], ini.offset[1], ini.offset[2]};
    bottle.local.rotate.SetEulerAnglesXYZ(ini.rotation[0] * kDeg, ini.rotation[1] * kDeg, ini.rotation[2] * kDeg);
    bottle.local.scale = ini.scale;
    bottle.name = kBottleName;
}

void UpdateNode(RE::NiAVObject *node)
{
    if (!node)
        return;
    RE::NiUpdateData data{};
    node->Update(data);
}

void DropBottle(Gesture &g)
{
    if (g.bottle && g.hand)
        g.hand->DetachChild(g.bottle.get());
    g.bottle.reset();
    g.hand.reset();
}

// Everything the gesture changed on them, as it was.
void PutBack(Gesture &g, RE::Actor *giver, bool stopLayer)
{
    DropBottle(g);
    for (auto &[object, scale] : g.shrunk)
        if (object)
        {
            object->local.scale = scale;
            UpdateNode(object.get());
        }
    g.shrunk.clear();
    if (giver && stopLayer)
    {
        giver->NotifyAnimationGraph(kStopEvent);
        giver->SetGraphVariableInt(kTypeVar, kBothArms);
    }
}

// The bottle goes to them, if it still should: someone there to take it,
// the bottle still in the bag, and no one else having given them one this
// moment (game/Approach.h).
ActionResult HandOverAtFrame(Gesture &g, RE::Actor *giver)
{
    auto *target = g.targetId ? RE::TESForm::LookupByID<RE::Actor>(g.targetId) : nullptr;
    if (!giver || !target || target->IsDead())
        return ActionResult::NoTarget;
    if (GiveClaimOn(g.targetId, TacticsSeconds()).justGiven)
    {
        log::actions.info("{} lets the bottle go back: {:08X} was just given one", Describe(giver), g.targetId);
        return ActionResult::NoTarget;
    }
    return HandOver(giver, g.potion, g.targetId);
}

} // namespace

void LoadGestureSettings()
{
    std::vector<std::string> notes;
    const ft::GestureIni ini = ft::ParseGestureIni(ft::ReadText(kIniPath), notes);
    {
        std::lock_guard lock(g_iniLock);
        g_iniShared = ini;
    }
    for (const std::string &note : notes)
        log::actions.warn("{}", note);
    log::actions.info("gesture: {}; the bottle given at frame {} of {} ({:.2f} s of {:.2f} s), left hand {}",
                      ini.enabled ? "on where GP Offset Movement Animation is" : "off", ini.handFrame, ini.frames,
                      ini.HandAt(), ini.Length(), ini.hideLeftHand ? "emptied" : "as it is");
}

bool GestureReady(RE::Actor *giver)
{
    // Without Open Animation Replacer the slot plays whatever GPMA itself
    // put there, not the hand-over: no gesture, the potion goes at once.
    if (!Ini().enabled || !OarConditionReady() || !giver || giver->IsPlayerRef() || !giver->Is3DLoaded() ||
        Gesturing(giver))
        return false;
    bool installed = false;
    return giver->GetGraphVariableBool(kInstalledVar, installed) && installed;
}

bool Gesturing(const RE::Actor *actor)
{
    return actor && Find(actor->GetFormID()) != g_gestures.end();
}

bool ReachingAnyThread(std::uint32_t actorId)
{
    std::shared_lock lock(g_reachingLock);
    return std::find(g_reaching.begin(), g_reaching.end(), actorId) != g_reaching.end();
}

double GestureAge(const RE::Actor *actor, double now)
{
    if (!actor)
        return 0.0;
    const auto it = Find(actor->GetFormID());
    return it != g_gestures.end() ? now - it->startedAt : 0.0;
}

double GestureHandAt()
{
    return Ini().HandAt();
}

void BeginGesture(RE::Actor *giver, std::uint32_t potionForm, double now, double holdSeconds)
{
    if (!giver || Gesturing(giver))
        return;
    const ft::GestureIni ini = Ini();
    Gesture g;
    g.giver = giver->GetHandle();
    g.giverId = giver->GetFormID();
    g.potion = potionForm;
    g.startedAt = now;
    // Reaching with nothing to give is let go by the walk (GestureOverdue);
    // this is the backstop, at the clip's end.
    g.endsAt = now + (holdSeconds > 0.0 ? holdSeconds : ini.Length());

    // Only with the weapons out is anything in the left hand; sheathed, the
    // shield's node is on their back and stays in sight.
    const auto *state = giver->AsActorState();
    const bool drawn = state && state->IsWeaponDrawn();
    if (ini.hideLeftHand && drawn)
        if (auto *held = Node(giver, kLeftHandItem); held && held->AsNode())
        {
            auto &children = held->AsNode()->GetChildren();
            for (decltype(children.capacity()) i = 0; i < children.capacity(); ++i)
                if (const auto &child = children[i])
                {
                    g.shrunk.emplace_back(child, child->local.scale);
                    child->local.scale = kShrunk;
                    UpdateNode(child.get());
                }
            log::actions.debug("gesture: {} left hand: {} thing(s) under {} made small", Describe(giver),
                               g.shrunk.size(), held->name.c_str());
        }
    if (auto *hand = Node(giver, kLeftHandBone); hand && hand->AsNode())
        if (auto bottle = BottleFor(g.giverId, ini.bottle))
        {
            if (bottle->parent)
                bottle->parent->DetachChild(bottle.get());
            PlaceBottle(*bottle);
            g.hand.reset(hand->AsNode());
            g.hand->AttachChild(bottle.get(), true);
            g.bottle = std::move(bottle);
            UpdateNode(g.bottle.get());
            const auto &at = g.bottle->world.translate;
            const auto &bone = hand->world.translate;
            log::actions.debug("gesture: bottle {} at ({:.0f}, {:.0f}, {:.0f}), the hand at ({:.0f}, {:.0f}, {:.0f})",
                               static_cast<const void *>(g.bottle.get()), at.x, at.y, at.z, bone.x, bone.y, bone.z);
        }

    // Reaching before the graph hears of it: the clip is picked when the
    // layer starts, and the condition has to say yes by then.
    {
        std::unique_lock lock(g_reachingLock);
        g_reaching.push_back(g.giverId);
    }
    giver->SetGraphVariableInt(kTypeVar, kLeftArmOnly);
    const bool started = giver->NotifyAnimationGraph(kStartEvent);
    log::actions.event(log::Level::Info, "give.gesture", giver,
                       {{"potionFormId", log::Id(potionForm)}, {"started", started}, {"bottle", g.bottle != nullptr}},
                       "{} reaches out with {} {}{}", Describe(giver), log::NameOf(RE::TESForm::LookupByID(potionForm)),
                       started ? "" : "(the graph refused the reach) ",
                       g.bottle ? "in the fist" : "(no model in the fist)");
    g_gestures.push_back(std::move(g));
    Counted();
}

ActionResult GiveWithGesture(RE::Actor *giver, std::uint32_t potionForm, std::uint32_t targetId, double now)
{
    if (!giver)
        return ActionResult::NoTarget;
    if (!Gesturing(giver))
        BeginGesture(giver, potionForm, now);
    auto it = Find(giver->GetFormID());
    if (it == g_gestures.end())
        return HandOver(giver, potionForm, targetId);
    it->potion = potionForm;
    it->targetId = targetId;
    it->phase = Phase::Giving;
    // From here the clip runs to its end: the arm out, the bottle given on
    // the held frame (at once if that is past), the arm down. Never past
    // the clip's end, where the layer would start it again.
    it->endsAt = it->startedAt + Ini().Length();
    (void)now;
    return ActionResult::Requested;
}

void CancelGesture(RE::Actor *giver, const char *why)
{
    if (!giver)
        return;
    const auto it = Find(giver->GetFormID());
    if (it == g_gestures.end())
        return;
    PutBack(*it, giver, true);
    log::actions.debug("{} lets the reach go: {}", Describe(giver), why);
    g_gestures.erase(it);
    Counted();
}

void TickGestures(double now)
{
    const ft::GestureIni ini = Ini();
    std::erase_if(g_gestures, [now, &ini](Gesture &g) {
        const auto giverPtr = g.giver.get();
        RE::Actor *giver = giverPtr.get();
        const bool gone = !giver || giver->IsDead() || !giver->Is3DLoaded();
        // Kept small while the arm is out, whatever else touched it.
        if (!gone)
            for (auto &[object, scale] : g.shrunk)
                if (object && object->local.scale != kShrunk)
                {
                    object->local.scale = kShrunk;
                    UpdateNode(object.get());
                }
        if (g.phase == Phase::Giving && !gone && now - g.startedAt >= ini.HandAt())
        {
            const ActionResult given = HandOverAtFrame(g, giver);
            DropBottle(g); // in their hands now, or back in the bag
            g.phase = Phase::Lowering;
            log::actions.debug("{} hands it over on the held frame: {}", Describe(giver), ToString(given));
        }
        if (!gone && now < g.endsAt)
            return false;
        PutBack(g, gone ? nullptr : giver, !gone);
        return true;
    });
    Counted();
}

bool AnyGestureInFlight()
{
    return g_inFlight.load(std::memory_order_relaxed) > 0;
}

void EndAllGestures(const char *why)
{
    for (Gesture &g : g_gestures)
    {
        const auto giver = g.giver.get();
        PutBack(g, giver.get(), giver != nullptr);
    }
    if (!g_gestures.empty())
        log::actions.info("{} gesture(s) put back: {}", g_gestures.size(), why);
    g_gestures.clear();
    Counted();
}

void ResetGestures()
{
    for (Gesture &g : g_gestures)
    {
        g.bottle.reset();
        g.hand.reset();
        g.shrunk.clear();
    }
    g_gestures.clear();
    g_bottles.clear();
    Counted();
}

ft::GestureIni GestureSettings()
{
    return Ini();
}

void SetGestureSettings(const ft::GestureIni &ini)
{
    {
        std::lock_guard lock(g_iniLock);
        g_iniShared = ini;
    }
    // A bottle in a fist right now moves with the sliders.
    if (auto *task = SKSE::GetTaskInterface())
        task->AddTask([] {
            for (Gesture &g : g_gestures)
                if (g.bottle)
                {
                    PlaceBottle(*g.bottle);
                    UpdateNode(g.bottle.get());
                }
        });
}

bool SaveGestureSettings()
{
    const ft::GestureIni ini = Ini();
    const std::string text = ft::WithGestureSection(ft::ReadText(kIniPath), ini);
    std::ofstream file(kIniPath, std::ios::binary | std::ios::trunc);
    if (!file)
    {
        log::actions.warn("gesture: could not write {}", kIniPath);
        return false;
    }
    file << text;
    log::actions.info("gesture: settings written to {}", kIniPath);
    return static_cast<bool>(file);
}

void TryGesture(std::uint32_t actorId)
{
    auto *task = SKSE::GetTaskInterface();
    if (!task)
        return;
    task->AddTask([actorId] {
        auto *actor = RE::TESForm::LookupByID<RE::Actor>(actorId);
        if (!actor)
            return;
        bool installed = false;
        if (!actor->GetGraphVariableBool(kInstalledVar, installed) || !installed)
        {
            log::actions.warn("gesture: {} has no GP Offset Movement Animation in their graph", Describe(actor));
            return;
        }
        // A bottle to show: one of theirs, or one of the player's.
        std::uint32_t potion = 0;
        for (RE::Actor *who : {actor, static_cast<RE::Actor *>(RE::PlayerCharacter::GetSingleton())})
        {
            if (!who || potion)
                continue;
            for (const auto &[item, data] : who->GetInventory())
                if (auto *alchemy = item ? item->As<RE::AlchemyItem>() : nullptr;
                    alchemy && !alchemy->IsPoison() && !alchemy->IsFood() && data.first > 0)
                {
                    potion = alchemy->GetFormID();
                    break;
                }
        }
        if (Gesturing(actor))
            CancelGesture(actor, "tried again");
        // Long enough to look at and move the sliders: the clip goes round.
        BeginGesture(actor, potion, TacticsSeconds(), kTrySeconds);
    });
}

} // namespace ft::game
