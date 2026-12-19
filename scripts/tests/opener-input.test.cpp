#include "GameTaskContext.h"
#include "GameplayMenuPolicy.h"
#include <cassert>
#include <thread>
using namespace k2040::fusion_qam;
int main() {
    assert(!InGameTask());
    {
        GameTaskScope scope;
        assert(InGameTask());
        std::thread other([] {
            assert(!InGameTask());
            GameTaskScope second;
            assert(InGameTask());
        });
        other.join();
        {
            GameTaskScope nested;
            assert(InGameTask());
        }
        assert(InGameTask());
    }
    assert(!InGameTask());
    // The next task may execute on another engine thread.
    std::thread next([] {
        assert(!InGameTask());
        GameTaskScope scope;
        assert(InGameTask());
    });
    next.join();
    static_assert(!BlocksGameplay("HUDMenu",true));
    static_assert(!BlocksGameplay("ButtonBarMenu",true));
    static_assert(!BlocksGameplay("CursorMenu",true));
    static_assert(BlocksGameplay("FUSIONUI_PauseCursorMenu",false));
    static_assert(BlocksGameplay("Console",false));
    static_assert(BlocksGameplay("WorkshopMenu",false));
    static_assert(BlocksGameplay("ModdedInventory",true));
    static_assert(!BlocksGameplay("PassiveOverlay",false));
}
