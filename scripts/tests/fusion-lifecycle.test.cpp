#include "FusionLifecycle.h"
#include <cassert>
using k2040::fusion_qam::Lifecycle;

int main() {
    using Phase = Lifecycle::Phase;
    constexpr auto v14 = (1u << 20) | (4u << 10);
    static_assert(k2040::fusion_qam::CompatibleHost(v14,v14));
    static_assert(k2040::fusion_qam::CompatibleHost(v14+1,v14));
    static_assert(k2040::fusion_qam::CompatibleHost(v14+(1u<<10),v14));
    static_assert(!k2040::fusion_qam::CompatibleHost((1u<<20)|(2u<<10),v14));
    static_assert(!k2040::fusion_qam::CompatibleHost(2u<<20,v14));
    static_assert(!k2040::fusion_qam::CompatibleHost(0,v14));
    Lifecycle s;
    assert(!s.reserveOpen());
    assert(s.allowGame(0));
    assert(s.reserveOpen() && !s.reserveOpen()); // duplicate opener
    assert(s.begin(0,s.revision)); assert(s.phase == Phase::Opening);
    assert(!s.select(s.game,s.session,s.revision));
    s.focus(true);
    const auto g=s.game, first=s.session, r=s.revision;
    assert(s.select(g,first,r)); assert(!s.select(g,first,r));
    s.complete(g,first,r); assert(!s.busy);
    assert(s.close(first)); assert(!s.close(first));
    s.focus(false); // external close during deferred close
    assert(s.phase == Phase::Closing && !s.reserveOpen());
    assert(!s.finishClose(first,true));
    assert(s.finishClose(first,false));
    assert(s.reserveOpen() && s.begin(s.game,s.revision)); s.focus(true);
    assert(!s.close(first) && !s.select(g,first,r));
    const auto second=s.session, r2=s.revision;
    assert(s.select(g,second,r2));
    s.latchUnsafe(); assert(s.unsafe && !s.select(g,second,r2));
    s.focus(false); assert(!s.reserveOpen());
    assert(!s.allowGame(g)); // duplicate successful notification cannot clear latch
    s.invalidateGame(); assert(!s.reserveOpen() && !s.allowGame(g));
    assert(s.allowGame(s.game)); assert(!s.unsafe);
    s.settingsFocus(true); const auto settings=s.settings, game=s.game;
    assert(!s.reserveOpen() && s.settingsCurrent(game,settings));
    s.settingsFocus(false); assert(!s.settingsCurrent(game,settings));
    assert(s.reserveOpen());
    auto oldRevision=s.revision;
    s.invalidateGame(); assert(!s.openerCurrent(game,oldRevision));
    assert(s.allowGame(s.game));
    assert(s.reserveOpen() && s.begin(s.game,s.revision)); s.focus(true);
    auto staleSession=s.session, staleRevision=s.revision;
    s.focus(false); assert(!s.current(s.game,staleSession,staleRevision));
    assert(s.reserveOpen()); s.settingsFocus(true); assert(!s.openerCurrent(s.game,s.revision));
    s.settingsFocus(false); assert(s.reserveOpen());
    const auto cancelled=s.revision;
    s.cancelOpen(s.game,cancelled); assert(!s.openerPending);
    assert(s.reserveOpen());
    s.cancelOpen(s.game,cancelled); assert(s.openerPending);
    assert(!s.begin(s.game,cancelled));
    assert(s.begin(s.game,s.revision));
    // Fusion 1.4: a covered or hidden modal remains host-open; we must
    // retain Closing until the actual close barrier settles.
    s.focus(true);
    auto covered = s.session, rev = s.revision;
    assert(s.select(s.game,covered,rev));
    assert(s.interrupt() && s.phase == Phase::Closing);
    assert(!s.current(s.game,covered,rev) && !s.reserveOpen());
    assert(!s.interrupt());
    s.focus(true); // another modal closes before ours settles
    assert(s.phase == Phase::Closing);
    assert(!s.finishClose(covered,true));
    assert(s.finishClose(covered,false));
    assert(s.reserveOpen());
    auto interruptedOpener = s.revision;
    assert(!s.interrupt()); // no host client yet, but queued opener revoked
    assert(!s.openerCurrent(s.game,interruptedOpener));
    assert(s.reserveOpen());
    assert(!s.begin(s.game,interruptedOpener));
    assert(s.begin(s.game,s.revision));
    assert(s.interrupt()); // pause while opening
    assert(s.finishClose(s.session,false));
    // Two native settings panels share one game/session gate.
    using Page=Lifecycle::SettingsPage;
    Lifecycle panels;
    assert(panels.allowGame(0));
    assert(panels.settingsFocus(true,Page::General));
    const auto general=panels.settings;
    assert(!panels.settingsFocus(true,Page::General));
    assert(panels.settingsCurrent(0,general));
    assert(panels.settingsFocus(true,Page::Builder));
    const auto builder=panels.settings;
    assert(!panels.settingsCurrent(0,general));
    assert(!panels.settingsFocus(false,Page::General)); // delayed old blur
    assert(panels.settingsCurrent(0,builder)&&!panels.reserveOpen());
    assert(panels.settingsFocus(false,Page::Builder));
    assert(!panels.settingsCurrent(0,builder)&&panels.reserveOpen());
    assert(panels.settingsFocus(true,Page::Builder));
    assert(!panels.openerPending);
    panels.invalidateGame();
    assert(!panels.settingsCurrent(0,builder));
    assert(panels.allowGame(panels.game)&&!panels.reserveOpen());
    assert(panels.settingsFocus(false,Page::Builder)&&panels.reserveOpen());
    // Queue rejection releases only the exact pending opener or selection;
    // a task exception after open must close, not abandon the host modal.
    Lifecycle failed;
    assert(failed.allowGame(0)&&failed.reserveOpen());
    auto opener=failed.revision;
    assert(!failed.failOpen(0,opener)&&!failed.openerPending);
    assert(failed.reserveOpen());
    assert(!failed.failOpen(0,opener)&&failed.openerPending);
    opener=failed.revision;
    assert(failed.begin(0,opener));
    assert(failed.failOpen(0,opener)&&failed.phase==Phase::Closing);
    assert(!failed.failClose(failed.session+1));
    assert(failed.failClose(failed.session)&&failed.unsafe&&failed.phase==Phase::Open);
    assert(!failed.select(0,failed.session,failed.revision));
    assert(failed.close(failed.session)&&failed.finishClose(failed.session,false));
    assert(!failed.failClose(failed.session));
    failed.invalidateGame();assert(failed.allowGame(failed.game));
    assert(failed.reserveOpen()&&failed.begin(failed.game,failed.revision));
    failed.focus(true);
    const auto fg=failed.game,fs=failed.session,fr=failed.revision;
    assert(failed.select(fg,fs,fr));
    failed.failSelection(fg,fs,fr,false);
    assert(!failed.busy&&!failed.unsafe);
    assert(failed.select(fg,fs,fr));
    failed.failSelection(fg,fs,fr,true);
    assert(!failed.busy&&failed.unsafe);
    failed.invalidateGame();assert(failed.allowGame(failed.game));
    failed.failSelection(fg,fs,fr,true);
    assert(!failed.unsafe);
    // A discarded opening barrier is not proof the host never opened.
    Lifecycle dropped;
    assert(dropped.allowGame(0)&&dropped.reserveOpen());
    assert(dropped.begin(0,dropped.revision));
    const auto opening=dropped.session;
    assert(!dropped.abandonOpeningBarrier(opening+1));
    assert(dropped.abandonOpeningBarrier(opening));
    assert(dropped.unsafe&&dropped.phase==Phase::Open);
    assert(!dropped.select(0,opening,dropped.revision));
    assert(!dropped.abandonOpeningBarrier(opening));
    assert(dropped.close(opening)&&dropped.finishClose(opening,false));
    dropped.invalidateGame();assert(dropped.allowGame(dropped.game));
    assert(dropped.reserveOpen()&&dropped.begin(dropped.game,dropped.revision));
    dropped.focus(true);
    assert(!dropped.abandonOpeningBarrier(opening));
    assert(!dropped.abandonOpeningBarrier(dropped.session)&&!dropped.unsafe);
}
