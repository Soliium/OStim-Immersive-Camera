#pragma once

#include "OStim/OStimProvider.h"

#include <PluginInterface/Threading/ThreadInterface.h>

namespace oic
{
    // OStim Standalone's native thread interface (ABI 3: OStim 7.5a to 7.5.2a). Its start, scene-changed
    // and stop listeners report the player's thread together with its cast, so nothing is polled.
    //
    // OStim calls these listeners on the main thread, a Papyrus thread or its own background threads, and
    // deletes a thread right after the stop listeners. A listener only copies the thread's actor FormIDs
    // and scene ID into the queue; it never calls a game function and never keeps the thread.
    //
    // OStim keeps the listener pointers for the rest of the session and can't unregister them, so this
    // object must never be destroyed (see Providers.cpp).
    class OStimNativeProvider final : public OStimProvider
    {
    public:
        explicit OStimNativeProvider(OStim::ThreadInterface* a_threads) :
            _threads(a_threads)
        {}

        [[nodiscard]] std::string_view Name() const override { return "OStim Standalone (native)"sv; }

        // Registers the listeners. Call once, on the main thread.
        void Init();

    private:
        class Listener final : public OStim::ThreadEventListener
        {
        public:
            Listener(OStimNativeProvider* a_owner, ThreadEvent::Type a_type) :
                _owner(a_owner),
                _type(a_type)
            {}

            void listen(OStim::Thread* a_thread) override { _owner->OnThread(_type, a_thread); }

        private:
            OStimNativeProvider* _owner;
            ThreadEvent::Type _type;
        };

        // Any thread. Only copies data out of a_thread.
        void OnThread(ThreadEvent::Type a_type, OStim::Thread* a_thread);

        OStim::ThreadInterface* _threads;
        Listener _start{ this, ThreadEvent::Type::Start };
        Listener _sceneChanged{ this, ThreadEvent::Type::SceneChanged };
        Listener _stop{ this, ThreadEvent::Type::End };
    };
}
