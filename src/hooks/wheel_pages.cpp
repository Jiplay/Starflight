// The mouse wheel turns the pages of a paged menu ("n/N"): down for the next
// page, up for the previous one, wrapping as the game's own arrows do. While
// such a menu takes input the wheel does not zoom the camera.
//
// The wheel comes in on the frontend's thread (title_settings.h); the menus'
// steps, on the CPU thread, say each frame that they are up (MenuUp) and take
// the turns. Each kind of menu turns its page where it does for its own keys
// or arrows:
//   * the list widget (camp menu, battle, quests...): Dq9WheelList, in
//     mouse_menus.cpp with the rest of the widget's code;
//   * the layout menus (shop, Patty, Krak Pot, monster list): below;
//   * the grid menus of overlay 23 (title, Options): Dq9MouseMenuGridPress;
//   * the equipment page's item grid: Dq9MouseMenuEquipStep, and below while
//     an item is being moved;
//   * the camp menu's Options pages: camp_options.cpp.
#include "wheel_pages.h"

#include <atomic>
#include <chrono>
#include <cstdint>

#include "title_hooks.h"
#include "title_settings.h"

namespace {

// How long a menu counts as up after its last step (its window may close and
// open again for a new page), and a turn waits to be taken.
constexpr int64_t kMenuMs = 300, kTurnMs = 500;
constexpr int kMaxTurns = 8;

std::atomic<int64_t> g_menu_at{-kMenuMs};
std::atomic<int64_t> g_wheel_at{-kTurnMs};
std::atomic<int> g_turns{0};

int64_t NowMs() {
    using namespace std::chrono;
    static const steady_clock::time_point start = steady_clock::now();
    return duration_cast<milliseconds>(steady_clock::now() - start).count();
}

// Frontend thread. True: the wheel was a paged menu's.
bool OnWheel(float up) {
    static float rest = 0.0f;  // a hi-res wheel's fractions of a notch
    const int64_t now = NowMs();
    if (now - g_menu_at.load(std::memory_order_relaxed) >= kMenuMs) {
        rest = 0.0f;
        return false;
    }
    if (rest * -up < 0.0f) rest = 0.0f;
    rest -= up;
    const int notches = static_cast<int>(rest);
    if (notches == 0) return true;
    rest -= static_cast<float>(notches);
    const bool stale =
        now - g_wheel_at.load(std::memory_order_relaxed) >= kTurnMs;
    int turns = g_turns.load(std::memory_order_relaxed);
    int next = 0;
    do {
        // A change of direction drops the turns still waiting.
        next = stale || turns * notches < 0 ? notches : turns + notches;
        if (next > kMaxTurns) next = kMaxTurns;
        if (next < -kMaxTurns) next = -kMaxTurns;
    } while (!g_turns.compare_exchange_weak(turns, next));
    g_wheel_at.store(now, std::memory_order_relaxed);
    return true;
}

const bool kRegistered = (nds_title_set_wheel_handler(OnWheel), true);

constexpr uint32_t kTouchPress = 0x02114E54u + 85u;  // a press began this frame

// The equipment page (dq9_arm9_ov005.toml), while an item is being moved: the
// item grid's page count is the byte at s+0x3DF4 + the category's tab.
bool EquipDragTurn(uint32_t s, int direction) {
    const uint32_t tab = bus_read_u8(s + 0x3DBCu);
    if (bus_read_u8(s + 0x3DF4u + tab) <= 1u) return false;
    wheel_pages::MenuUp();
    static int turn = 0;
    if (direction < 0) turn = wheel_pages::Take();  // the first of the two hooks
    return turn == direction;
}

}  // namespace

namespace wheel_pages {

void MenuUp() { g_menu_at.store(NowMs(), std::memory_order_relaxed); }

bool Pending() {
    return g_turns.load(std::memory_order_relaxed) != 0 &&
           NowMs() - g_wheel_at.load(std::memory_order_relaxed) < kTurnMs;
}

int Take() {
    if (!Pending()) return 0;
    int turns = g_turns.load(std::memory_order_relaxed);
    int turn = 0;
    do {
        turn = turns > 0 ? 1 : turns < 0 ? -1 : 0;
    } while (!g_turns.compare_exchange_weak(turns, turns - turn));
    return turn;
}

}  // namespace wheel_pages

// Entry of 0x0208010C(menu, cursor*, entry, key, mode, paged), the layout
// menus' keypad step: r1, r2 and the stack's second word are cursor*, entry
// and paged. It returns what it did, with 0x10 / 0x20 for the next / previous
// page, which the scene then shows. True: return that to it, the cursor left
// where it is, as when the pen taps an arrow.
NDS_TITLE_HOOK bool Dq9WheelLayout(uint32_t* r0, uint32_t* r1, uint32_t* r2,
                                   uint32_t* sp) {
    if (bus_read_u32(*sp + 4u) == 0u) return false;
    wheel_pages::MenuUp();
    if (bus_read_u8(kTouchPress) != 0u) return false;
    const int turn = wheel_pages::Take();
    if (turn == 0) return false;
    bus_write_u16(*r1, static_cast<uint16_t>(*r2));
    *r0 = turn > 0 ? 0x10u : 0x20u;
    return true;
}

// At 0x0215C1D4 and 0x0215C1D8 (r4 = s): true jumps to the call that turns the
// page back, or on.
NDS_TITLE_HOOK bool Dq9WheelEquipDragBack(uint32_t* s) {
    return EquipDragTurn(*s, -1);
}
NDS_TITLE_HOOK bool Dq9WheelEquipDragNext(uint32_t* s) {
    return EquipDragTurn(*s, 1);
}
