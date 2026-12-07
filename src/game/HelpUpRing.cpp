#include "game/HelpUpRing.h"

#include "game/Addresses.h"
#include "game/Log.h"

#include <SKSEMenuFramework.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <mutex>
#include <numbers>

namespace ft::game
{
namespace
{

namespace Im = ImGuiMCP;
namespace Draw = ImGuiMCP::ImDrawListManager;

// One ring: whose attempt, over whom, and how full. `at` is a point in the
// world over where the fallen is, and `x`, `y` where that point is on the
// screen, both set on the game thread: the camera and the point are read in
// the player's own update, each frame, as one consistent pair, and the
// callback, which may run on another thread, only draws at `x`, `y`. Until
// 2026-12-07 the callback projected the point itself from a camera read
// outside the game's frame, and the ring blinked whenever anything moved.
// It is anchored to the ground under them, not to a bone: the head
// of one bleeding out sways with the animation, and a ring that followed it
// from tick to tick jumped and flickered (seen in play 2026-12-07).
struct Ring
{
    std::uint32_t helperId{0};
    RE::ActorHandle target;
    RE::NiPoint3 at;
    // Where `at` is on the screen, 0 to 1 from the top left, and whether it
    // is on it at all; the game thread's, each frame (ProjectRings).
    float x{0.0f};
    float y{0.0f};
    bool onScreen{false};
    float progress{0.0f};
    // The callback's own: the fill as drawn, eased toward `progress` so a
    // ring told twice a second does not move in steps, and how long shown.
    float drawn{0.0f};
    float age{0.0f};
};

constexpr std::size_t kSlots = 8;
std::mutex g_lock;
std::array<Ring, kSlots> g_rings;

// How high over the ground under the fallen the ring hangs, in game units:
// clear of the head of one kneeling in bleedout (about 75 to 85).
constexpr float kAbove = 115.0f;
// The fallen moved this far over the ground from where the ring hangs --
// pushed, or a ragdoll -- and it is hung over them again.
constexpr float kMoved = 48.0f;

RE::NiPoint3 PointOver(RE::Actor *actor)
{
    RE::NiPoint3 point = actor->GetPosition();
    point.z += kAbove;
    return point;
}

// Whether the fallen has left the place the ring hangs over.
bool Strayed(const RE::NiPoint3 &ring, RE::Actor *actor)
{
    const RE::NiPoint3 now = actor->GetPosition();
    const float dx = now.x - ring.x, dy = now.y - ring.y, dz = now.z + kAbove - ring.z;
    return dx * dx + dy * dy + dz * dz > kMoved * kMoved;
}

RE::NiCamera *CameraUnder(RE::NiAVObject *object)
{
    if (!object)
        return nullptr;
    if (auto *camera = netimmerse_cast<RE::NiCamera *>(object))
        return camera;
    if (auto *node = object->AsNode())
        for (const auto &child : node->GetChildren())
            if (auto *camera = CameraUnder(child.get()))
                return camera;
    return nullptr;
}

// Each ring's point put on the screen. On the game thread, from the
// player's update, so the camera's matrix and the point are of one frame.
void ProjectRings()
{
    std::lock_guard lock(g_lock);
    bool any = false;
    for (const Ring &ring : g_rings)
        any = any || ring.helperId != 0;
    if (!any)
        return;
    auto *player = RE::PlayerCamera::GetSingleton();
    auto *camera = CameraUnder(player ? player->cameraRoot.get() : nullptr);
    for (Ring &ring : g_rings)
    {
        if (ring.helperId == 0)
            continue;
        ring.onScreen = false;
        if (!camera)
            continue;
        // Pushed away from the place, or a ragdoll: hung over them again.
        if (const auto target = ring.target.get(); target && Strayed(ring.at, target.get()))
            ring.at = PointOver(target.get());
        float x = 0.0f, y = 0.0f, z = 0.0f;
        if (RE::NiCamera::WorldPtToScreenPt3(camera->GetRuntimeData().worldToCam, camera->GetRuntimeData2().port,
                                             ring.at, x, y, z, 1e-5f) &&
            std::isfinite(x) && std::isfinite(y) && z > 0.0f && x > 0.02f && x < 0.98f && y > 0.03f && y < 0.97f)
        {
            ring.x = x;
            ring.y = 1.0f - y;
            ring.onScreen = true;
        }
    }
}

// The player's own update, once a frame on the game thread while the game
// runs (Actor::Update, slot 0xAD of PlayerCharacter's first vtable on SE
// and AE; addr::kPlayerUpdateSlot). Theirs first, then ours.
struct PlayerUpdate
{
    static void Thunk(RE::PlayerCharacter *player, float delta)
    {
        original(player, delta);
        ProjectRings();
    }
    static inline REL::Relocation<decltype(Thunk)> original;
};

void __stdcall Render()
{
    auto *ui = RE::UI::GetSingleton();
    if (!ui || ui->GameIsPaused() || SKSEMenuFramework::IsAnyBlockingWindowOpened())
        return;
    const Im::ImGuiIO *io = Im::GetIO();
    const Im::ImVec2 display = io->DisplaySize;
    const float dt = std::isfinite(io->DeltaTime) ? std::clamp(io->DeltaTime, 0.0f, 0.1f) : 0.0f;
    const float scale = std::clamp(display.y / 1080.0f, 0.65f, 2.5f);
    Im::ImDrawList *draw = Im::GetForegroundDrawList();

    std::lock_guard lock(g_lock);
    for (Ring &ring : g_rings)
    {
        if (ring.helperId == 0)
            continue;
        ring.age += dt;
        ring.drawn += (ring.progress - ring.drawn) * (std::min)(1.0f, dt * 8.0f);
        if (!ring.onScreen)
            continue;
        // In over a fifth of a second, from a little smaller.
        const float in = std::clamp(ring.age / 0.2f, 0.0f, 1.0f);
        const float radius = 20.0f * scale * (0.7f + 0.3f * in);
        const float thick = 4.5f * scale;
        const Im::ImVec2 centre{ring.x * display.x, ring.y * display.y};
        const auto alpha = [in](float of) { return static_cast<int>(of * in); };
        Draw::AddCircle(draw, centre, radius, IM_COL32(0, 0, 0, alpha(120.0f)), 48, thick + 2.5f * scale);
        Draw::AddCircle(draw, centre, radius, IM_COL32(255, 255, 255, alpha(70.0f)), 48, thick);
        const float fill = std::clamp(ring.drawn, 0.0f, 1.0f);
        if (fill > 0.005f)
        {
            const float from = -std::numbers::pi_v<float> / 2.0f;
            Draw::PathArcTo(draw, centre, radius, from, from + 2.0f * std::numbers::pi_v<float> * fill, 48);
            Draw::PathStroke(draw, IM_COL32(240, 214, 150, alpha(235.0f)), 0, thick);
        }
    }
}

} // namespace

void InstallHelpUpRings()
{
    if (!SKSEMenuFramework::IsInstalled())
        return;
    // Kept for the life of the process: the framework calls it each frame.
    static const auto *element = SKSEMenuFramework::AddHudElement(Render);
    REL::Relocation<std::uintptr_t> table{RE::VTABLE_PlayerCharacter[0]};
    PlayerUpdate::original = table.write_vfunc(addr::kPlayerUpdateSlot, PlayerUpdate::Thunk);
    log::plugin.info("help up: our own ring registered with the menu framework{}",
                     element ? "" : " (no element returned)");
}

void ShowHelpUpRing(RE::Actor *helper, RE::Actor *target)
{
    if (!helper || !target)
        return;
    std::lock_guard lock(g_lock);
    const std::uint32_t id = helper->GetFormID();
    Ring *slot = nullptr;
    for (Ring &ring : g_rings)
        if (ring.helperId == id)
            slot = &ring;
    if (!slot)
        for (Ring &ring : g_rings)
            if (ring.helperId == 0)
            {
                slot = &ring;
                break;
            }
    if (!slot)
        return;
    // The same helper over the same one again (an attempt begun anew):
    // the ring stays as it is and is only emptied, not drawn in afresh.
    if (slot->helperId == id && slot->target == target->GetHandle())
    {
        slot->progress = 0.0f;
        return;
    }
    *slot = Ring{};
    slot->helperId = id;
    slot->target = target->GetHandle();
    slot->at = PointOver(target);
}

void UpdateHelpUpRing(std::uint32_t helperId, float progress)
{
    std::lock_guard lock(g_lock);
    for (Ring &ring : g_rings)
        if (ring.helperId == helperId && helperId != 0)
            ring.progress = std::clamp(progress, 0.0f, 1.0f);
}

void HideHelpUpRing(std::uint32_t helperId)
{
    std::lock_guard lock(g_lock);
    for (Ring &ring : g_rings)
        if (ring.helperId == helperId)
            ring = Ring{};
}

void HideAllHelpUpRings()
{
    std::lock_guard lock(g_lock);
    for (Ring &ring : g_rings)
        ring = Ring{};
}

} // namespace ft::game
