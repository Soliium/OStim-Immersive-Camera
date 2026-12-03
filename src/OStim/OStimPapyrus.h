#pragma once

#include "OStim/OStimProvider.h"

namespace oic
{
    // Fallback for OStim Standalone 7.3.1 and newer when the native interface isn't one this build knows.
    //
    // The player's thread comes from OStim's SKSE mod events (ostim_thread_start, ostim_thread_scenechanged,
    // ostim_thread_end; numArg = thread ID). Its cast comes from one OThread.GetActors(0) call after each
    // start or scene change, dispatched from the main thread. The event sink and the call's callback run on
    // Papyrus threads and only queue data.
    //
    // Never destroyed (see Providers.cpp), so the event source and the VM never hold a dangling sink.
    class OStimPapyrusProvider final : public OStimProvider, public RE::BSTEventSink<SKSE::ModCallbackEvent>
    {
    public:
        [[nodiscard]] std::string_view Name() const override { return "OStim Standalone (events only)"sv; }

        // Registers for mod events. False if SKSE has no mod callback source.
        bool Init();

        RE::BSEventNotifyControl ProcessEvent(const SKSE::ModCallbackEvent* a_event, RE::BSTEventSource<SKSE::ModCallbackEvent>* a_source) override;

        // From the GetActors callback, on a Papyrus thread.
        void OnCast(std::uint64_t a_ticket, std::vector<RE::FormID> a_actors);

    protected:
        void RequestCast(std::uint64_t a_ticket) override;
    };
}
