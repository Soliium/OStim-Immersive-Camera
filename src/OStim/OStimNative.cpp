#include "OStim/OStimNative.h"

namespace oic
{
    void OStimNativeProvider::Init()
    {
        // ThreadInterface ABI 1, unchanged up to 7.5.2a.
        _threads->registerThreadStartListener(&_start);
        _threads->registerNodeChangedListener(&_sceneChanged);
        _threads->registerThreadStopListener(&_stop);
        logger::info("Scene: listening to OStim's thread start, scene change and stop");
    }

    void OStimNativeProvider::OnThread(ThreadEvent::Type a_type, OStim::Thread* a_thread)
    {
        // The listeners fire for every thread. Only the player's matters.
        if (!a_thread || !a_thread->isPlayerThread()) {
            return;
        }

        ThreadEvent event{ .type = a_type };
        if (a_type != ThreadEvent::Type::End) {
            // OStim's Thread::getCurrentNode() is null while the thread is still in startup.
            if (auto* node = a_thread->getCurrentNode()) {
                event.hasScene = true;
                if (const char* id = node->getNodeID()) {
                    event.scene = id;
                }
            }
            // Position order, index 0 first. Reading formID is a plain field read of an actor OStim holds
            // in the scene; anything else waits for the main thread.
            std::vector<RE::FormID> actors;
            const auto count = a_thread->getActorCount();
            actors.reserve(count);
            for (std::uint32_t i = 0; i < count; ++i) {
                auto* threadActor = a_thread->getActor(i);
                const auto* actor = threadActor ? static_cast<const RE::Actor*>(threadActor->getGameActor()) : nullptr;
                if (actor) {
                    actors.push_back(actor->GetFormID());
                }
            }
            event.actors = std::move(actors);
        }
        Push(std::move(event));
    }
}
