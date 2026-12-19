#pragma once
#include <cstdint>

namespace k2040::fusion_qam
{
    // Fusion promises additive minor versions and major-version ABI breaks.
    constexpr bool CompatibleHost(std::uint32_t installed, std::uint32_t required) {
        return (installed >> 20) == (required >> 20) && installed >= required;
    }

    // All operations are serialized by the caller's state mutex. A close
    // remains pending until Fusion's deferred close has passed its barrier.
    struct Lifecycle
    {
        enum class Phase { Closed, Opening, Open, Closing };
        enum class SettingsPage { None, General, Builder };
        SettingsPage settingsPage = SettingsPage::None;
        Phase phase = Phase::Closed;
        std::uint64_t game = 0, session = 0, revision = 0, settings = 0;
        bool eligible = false, unsafe = false, busy = false, openerPending = false;

        void invalidateGame() {
            ++game;
            ++revision;
            ++settings;
            eligible = false;
            busy = false;
            openerPending = false;
        }
        bool allowGame(std::uint64_t ticket) {
            if (ticket != game || eligible) return false;
            eligible = true;
            unsafe = false;
            return true;
        }
        bool canOpen() const {
            return eligible && !unsafe && settingsPage == SettingsPage::None && phase == Phase::Closed;
        }
        bool reserveOpen() {
            if (!canOpen() || openerPending) return false;
            openerPending = true;
            ++revision; // unique ticket even when an opener is cancelled before a session exists
            return true;
        }
        bool openerCurrent(std::uint64_t g, std::uint64_t r) const {
            return openerPending && canOpen() && game == g && revision == r;
        }
        void cancelOpen(std::uint64_t g, std::uint64_t r) {
            if (game == g && revision == r) openerPending = false;
        }
        // An exception before begin releases only that opener; an
        // exception after begin requires the ordinary host-close barrier.
        bool failOpen(std::uint64_t g,std::uint64_t r) {
            if(game!=g) return false;
            if(revision==r) {cancelOpen(g,r);return false;}
            if(revision==r+1 && (phase==Phase::Opening||phase==Phase::Open))
                return close(session);
            return false;
        }
        bool begin(std::uint64_t ticket, std::uint64_t r) {
            if (!openerCurrent(ticket, r)) return false;
            openerPending = false;
            ++session;
            ++revision;
            phase = Phase::Opening;
            busy = false;
            return true;
        }
        void focus(bool focused) {
            if (focused && phase == Phase::Opening) phase = Phase::Open;
            if (!focused && phase != Phase::Closing) {
                phase = Phase::Closed;
                openerPending = false;
                busy = false;
                ++revision;
            }
        }
        bool close(std::uint64_t ticket) {
            if (ticket != session || phase == Phase::Closed || phase == Phase::Closing) return false;
            phase = Phase::Closing;
            busy = false;
            ++revision;
            return true;
        }
        // A covered modal remains open in Fusion 1.4; a pause menu
        // hides it without a focus callback. Close this gameplay session
        // rather than allowing old attachment actions after either event.
        bool interrupt() {
            if (openerPending) {
                openerPending = false;
                ++revision;
            }
            return close(session);
        }
        bool finishClose(std::uint64_t ticket, bool hostStillOpen) {
            if (ticket != session || phase != Phase::Closing || hostStillOpen) return false;
            phase = Phase::Closed;
            busy = false;
            return true;
        }
        bool abandonOpeningBarrier(std::uint64_t ticket) {
            // The host's own deferred open may still run. Never declare
            // this session closed or enqueue a close from queue teardown.
            if(ticket!=session||phase!=Phase::Opening) return false;
            phase=Phase::Open;
            latchUnsafe();
            return true;
        }
        bool failClose(std::uint64_t ticket) {
            if(ticket!=session||phase!=Phase::Closing) return false;
            // Do not assume the host is closed. Permit an explicit close
            // retry, but prohibit another attachment mutation.
            phase=Phase::Open;
            latchUnsafe();
            return true;
        }
        bool current(std::uint64_t g, std::uint64_t s, std::uint64_t r) const {
            return eligible && !unsafe && phase == Phase::Open &&
                g == game && s == session && r == revision;
        }
        bool select(std::uint64_t g, std::uint64_t s, std::uint64_t r) {
            if (busy || !current(g,s,r)) return false;
            busy = true;
            return true;
        }
        void complete(std::uint64_t g, std::uint64_t s, std::uint64_t r) {
            if (g == game && s == session && r == revision) busy = false;
        }
        void failSelection(std::uint64_t g,std::uint64_t s,std::uint64_t r,bool started) {
            if(started&&game==g) latchUnsafe();
            else complete(g,s,r);
        }
        void latchUnsafe() {
            unsafe = true;
            busy = false;
            ++revision;
        }
        bool settingsFocus(bool focus, SettingsPage page = SettingsPage::General) {
            // A late blur from the old panel must not revoke the new one.
            if (page == SettingsPage::None ||
                (focus ? settingsPage == page : settingsPage != page)) return false;
            settingsPage = focus ? page : SettingsPage::None;
            if (focus) openerPending = false;
            ++settings;
            return true;
        }
        bool settingsCurrent(std::uint64_t g, std::uint64_t t) const {
            return eligible && settingsPage != SettingsPage::None && game == g && settings == t;
        }
    };
}
