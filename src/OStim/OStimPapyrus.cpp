#include "OStim/OStimPapyrus.h"

namespace oic
{
    namespace
    {
        // OStimNG GameAPI/GameEvents.cpp and "list of mod events.txt": every ostim_thread_* event carries the
        // thread ID in numArg; scenechanged carries the scene ID in strArg.
        constexpr auto StartEvent = "ostim_thread_start"sv;
        constexpr auto SceneChangedEvent = "ostim_thread_scenechanged"sv;
        constexpr auto EndEvent = "ostim_thread_end"sv;

        // OThread.psc: Actor[] Function GetActors(int ThreadID) Global Native
        constexpr auto ThreadScript = "OThread";
        constexpr auto GetActorsFunction = "GetActors";

        class GetActorsCallback final : public RE::BSScript::IStackCallbackFunctor
        {
        public:
            GetActorsCallback(OStimPapyrusProvider* a_owner, std::uint64_t a_ticket) :
                _owner(a_owner),
                _ticket(a_ticket)
            {}

            // Papyrus thread: the actors are only turned into FormIDs and queued.
            void operator()(RE::BSScript::Variable a_result) override
            {
                std::vector<RE::FormID> ids;
                if (a_result.IsArray()) {
                    for (const auto* actor : a_result.Unpack<std::vector<RE::Actor*>>()) {
                        if (actor) {
                            ids.push_back(actor->GetFormID());
                        }
                    }
                }
                _owner->OnCast(_ticket, std::move(ids));
            }

            bool CanSave() const override { return false; }
            void SetObject(const RE::BSTSmartPointer<RE::BSScript::Object>&) override {}

        private:
            OStimPapyrusProvider* _owner;
            std::uint64_t _ticket;
        };
    }

    bool OStimPapyrusProvider::Init()
    {
        auto* source = SKSE::GetModCallbackEventSource();
        if (!source) {
            logger::error("Scene: no SKSE mod callback source, can't hear OStim's events");
            return false;
        }
        source->AddEventSink(this);
        logger::info("Scene: listening to OStim's ostim_thread_* mod events");
        return true;
    }

    RE::BSEventNotifyControl OStimPapyrusProvider::ProcessEvent(const SKSE::ModCallbackEvent* a_event, RE::BSTEventSource<SKSE::ModCallbackEvent>*)
    {
        // Papyrus thread: only queues.
        if (!a_event) {
            return RE::BSEventNotifyControl::kContinue;
        }
        const std::string_view name(a_event->eventName.c_str());
        ThreadEvent::Type type;
        if (name == StartEvent) {
            type = ThreadEvent::Type::Start;
        } else if (name == SceneChangedEvent) {
            type = ThreadEvent::Type::SceneChanged;
        } else if (name == EndEvent) {
            type = ThreadEvent::Type::End;
        } else {
            return RE::BSEventNotifyControl::kContinue;
        }

        if (core::ThreadIdFromArg(a_event->numArg) != PlayerThread) {
            return RE::BSEventNotifyControl::kContinue;
        }
        ThreadEvent event{ .type = type };
        if (type == ThreadEvent::Type::SceneChanged) {
            event.scene = a_event->strArg.c_str();
        }
        Push(std::move(event));
        return RE::BSEventNotifyControl::kContinue;
    }

    void OStimPapyrusProvider::RequestCast(std::uint64_t a_ticket)
    {
        auto* vm = RE::BSScript::Internal::VirtualMachine::GetSingleton();
        if (!vm) {
            logger::error("Scene: no Papyrus VM, can't ask OStim for the cast");
            return;
        }
        RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> callback(new GetActorsCallback(this, a_ticket));
        auto* args = RE::MakeFunctionArguments(std::int32_t{ PlayerThread });
        if (!vm->DispatchStaticCall(ThreadScript, GetActorsFunction, args, callback)) {
            logger::error("Scene: calling OThread.GetActors failed");
            return;
        }
        logger::debug("Scene: asked OThread.GetActors({}) for the cast", PlayerThread);
    }

    void OStimPapyrusProvider::OnCast(std::uint64_t a_ticket, std::vector<RE::FormID> a_actors)
    {
        Push({ .type = ThreadEvent::Type::Cast, .actors = std::move(a_actors), .ticket = a_ticket });
    }
}
