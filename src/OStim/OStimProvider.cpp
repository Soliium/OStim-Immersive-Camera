#include "OStim/OStimProvider.h"

namespace oic
{
    namespace
    {
        constexpr auto OStimPlugin = "OStim.esp"sv;

        // OStim.esp OStimSchlongifiedFaction (OStimNG Util/APITable.cpp, checked in the 7.5.2a ESP). OStim adds
        // every scene actor with a penis to it when the thread starts, using SoS, TNG or OStim's actor
        // properties ("API factions README.txt"). It's only meaningful while the actor is in a scene.
        constexpr RE::FormID SchlongifiedFactionID = 0xE9C;

        std::string_view KindName(ParticipantKind a_kind)
        {
            switch (a_kind) {
            case ParticipantKind::Male:
                return "M"sv;
            case ParticipantKind::Female:
                return "F"sv;
            case ParticipantKind::Futa:
                return "Futa"sv;
            default:
                return "Creature"sv;
            }
        }

        std::string Describe(const std::vector<Participant>& a_participants)
        {
            std::string text;
            for (const auto& participant : a_participants) {
                const auto actor = participant.handle.get();
                if (!text.empty()) {
                    text += ", ";
                }
                text += std::format("{}({})", actor ? actor->GetDisplayFullName() : "<unloaded>", KindName(participant.kind));
            }
            return text;
        }

        std::string_view TypeName(ThreadEvent::Type a_type)
        {
            switch (a_type) {
            case ThreadEvent::Type::Start:
                return "start"sv;
            case ThreadEvent::Type::SceneChanged:
                return "scene changed"sv;
            case ThreadEvent::Type::Cast:
                return "cast"sv;
            default:
                return "end"sv;
            }
        }
    }

    void OStimProvider::LoadForms()
    {
        auto* data = RE::TESDataHandler::GetSingleton();
        _schlongFaction = data ? data->LookupForm<RE::TESFaction>(SchlongifiedFactionID, OStimPlugin) : nullptr;
        if (_schlongFaction) {
            logger::info("Scene: futa detection uses OStimSchlongifiedFaction");
        } else {
            logger::warn("Scene: OStimSchlongifiedFaction not found in OStim.esp, futa actors count as female");
        }
    }

    void OStimProvider::Push(ThreadEvent a_event)
    {
        {
            // Nothing polls while tracking is off, so only what still matters is kept: a start or an end
            // overrides everything before it, and a scene change overrides the one before it.
            const std::scoped_lock lock(_queueLock);
            using enum ThreadEvent::Type;
            if (a_event.type == Start || a_event.type == End) {
                _queue.clear();
            } else if (a_event.type == SceneChanged && !_queue.empty() && _queue.back().type == SceneChanged) {
                _queue.pop_back();
            }
            _queue.push_back(std::move(a_event));
        }
        _dirty.store(true);
    }

    void OStimProvider::DiscardPending()
    {
        const std::scoped_lock lock(_queueLock);
        if (!_queue.empty()) {
            logger::debug("Scene: dropped {} OStim events from before the load", _queue.size());
            _queue.clear();
        }
    }

    void OStimProvider::Apply(ThreadEvent& a_event, bool& a_castWanted)
    {
        logger::debug("Scene: OStim {} thread={}{}{}", TypeName(a_event.type), PlayerThread,
            a_event.scene.empty() ? "" : " scene=", a_event.scene);

        switch (a_event.type) {
        case ThreadEvent::Type::Start:
            _stages.OnSetup(PlayerThread);
            if (a_event.hasScene) {
                _stages.OnStage(PlayerThread);
            }
            _running = true;
            _finishingPoll = false;
            _warnedChild = false;
            _warnedNoPlayer = false;
            ++_castTicket;  // an answer for an earlier thread no longer counts
            if (a_event.actors) {
                _cast = std::move(*a_event.actors);
                _castKnown = true;
            } else {
                _cast.clear();
                _castKnown = false;
                a_castWanted = true;
            }
            break;

        case ThreadEvent::Type::SceneChanged:
            // A late scene change for a thread that already ended mustn't bring it back.
            if (_stages.IsFinishing(PlayerThread)) {
                break;
            }
            _stages.OnStage(PlayerThread);
            _running = true;
            if (a_event.actors) {
                _cast = std::move(*a_event.actors);
                _castKnown = true;
            } else {
                a_castWanted = true;
            }
            break;

        case ThreadEvent::Type::Cast:
            if (_running && a_event.ticket == _castTicket && a_event.actors) {
                _cast = std::move(*a_event.actors);
                _castKnown = true;
            } else {
                logger::debug("Scene: dropped a cast answer for a thread that has ended or changed");
            }
            break;

        case ThreadEvent::Type::End:
            _stages.OnFinishing(PlayerThread);
            _finishingPoll = _running && _threadIndex >= 0;
            _running = false;
            _castKnown = false;
            _cast.clear();
            ++_castTicket;
            break;
        }
    }

    ParticipantKind OStimProvider::Classify(RE::Actor* a_actor) const
    {
        if (!a_actor->HasKeywordString("ActorTypeNPC"sv)) {
            return ParticipantKind::Creature;
        }
        const auto* base = a_actor->GetActorBase();
        if (!base || base->GetSex() != RE::SEX::kFemale) {
            return ParticipantKind::Male;
        }
        return _schlongFaction && a_actor->IsInFaction(_schlongFaction) ? ParticipantKind::Futa : ParticipantKind::Female;
    }

    bool OStimProvider::BuildParticipants(std::vector<Participant>& a_participants)
    {
        bool hasPlayer = false;
        for (const auto id : _cast) {
            auto* actor = RE::TESForm::LookupByID<RE::Actor>(id);
            if (!actor) {
                continue;
            }
            if (actor->IsChild()) {
                if (!_warnedChild) {
                    _warnedChild = true;
                    logger::warn("Scene: thread {} includes a child actor, ignoring this scene", PlayerThread);
                }
                return false;
            }
            hasPlayer = hasPlayer || actor->IsPlayerRef();
            a_participants.push_back({ actor->GetHandle(), Classify(actor) });
        }
        // Only scenes the player is in are followed. OStim keeps thread 0 for those, so this is a safeguard.
        if (!hasPlayer) {
            if (!_warnedNoPlayer) {
                _warnedNoPlayer = true;
                logger::warn("Scene: thread {} doesn't include the player, ignoring it", PlayerThread);
            }
            return false;
        }
        return true;
    }

    bool OStimProvider::Poll()
    {
        std::vector<ThreadEvent> events;
        {
            const std::scoped_lock lock(_queueLock);
            events.swap(_queue);
        }
        bool castWanted = false;
        for (auto& event : events) {
            Apply(event, castWanted);
        }
        if (castWanted && _running) {
            RequestCast(_castTicket);
        }

        // The thread just ended: show it as finishing for this one poll, then as ended.
        if (!_running && _finishingPoll) {
            _finishingPoll = false;
            logger::info("Scene finishing: thread={}", _threadIndex);
            return true;
        }

        int threadIndex = -1;
        std::vector<Participant> participants;
        if (_running && _castKnown && BuildParticipants(participants)) {
            threadIndex = PlayerThread;
        } else {
            participants.clear();
        }

        if (threadIndex == _threadIndex && participants == _participants) {
            return false;
        }

        if (threadIndex < 0) {
            logger::info("Scene ended: thread={}", _threadIndex);
        } else if (_threadIndex >= 0) {
            logger::info("Scene changed: thread={} actors=[{}]", threadIndex, Describe(participants));
        } else {
            logger::info("Scene started: thread={} actors=[{}]", threadIndex, Describe(participants));
        }
        _threadIndex = threadIndex;
        _participants = std::move(participants);
        return true;
    }

    void OStimProvider::Reset()
    {
        // The queue stays: DiscardPending() emptied it when the load began, so anything in it now
        // happened after the load.
        _stages.Reset();
        _running = false;
        _finishingPoll = false;
        _castKnown = false;
        _cast.clear();
        ++_castTicket;
        _threadIndex = -1;
        _participants.clear();
        _dirty.store(true);
    }
}
