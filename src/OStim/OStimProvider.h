#pragma once

#include "Core.h"
#include "OStim/ISceneProvider.h"

namespace oic
{
    // What OStim reported about the player's thread (always thread 0), queued from whichever thread
    // OStim reported it on and applied on the main thread in Poll().
    struct ThreadEvent
    {
        enum class Type
        {
            Start,         // the thread was created; it may still be in startup
            SceneChanged,  // a scene (OStim node) started playing, including the first one
            Cast,          // the answer to a cast request (events-only provider)
            End            // the thread is closing; its actors are already freed
        };

        Type type{ Type::Start };
        bool hasScene{ false };                            // Start: a scene was already playing
        std::optional<std::vector<RE::FormID>> actors;     // in OStim's position order, when known
        std::uint64_t ticket{ 0 };                         // Cast: which request it answers
        std::string scene;                                 // scene ID, for the log
    };

    // Turns OStim's thread events into the scene state the camera reads. Shared by the native and the
    // events-only provider, which differ only in how the events and the cast arrive.
    //
    // The cast is kept as FormIDs, so nothing here holds on to an OStim object: OStim deletes a thread
    // on its own background thread right after its end listeners run.
    class OStimProvider : public ISceneProvider
    {
    public:
        // Looks up OStim.esp's forms. Call on the main thread before registering for events.
        void LoadForms();

        bool Poll() override;
        void Reset() override;
        [[nodiscard]] bool ConsumeDirty() override { return _dirty.exchange(false); }

        [[nodiscard]] bool InScene() const override { return _threadIndex >= 0; }
        [[nodiscard]] bool IsPlaying() const override { return InScene() && _stages.IsPlaying(PlayerThread); }
        [[nodiscard]] bool IsFinishing() const override { return InScene() && _stages.IsFinishing(PlayerThread); }
        [[nodiscard]] bool IsPaused() const override { return false; }

        [[nodiscard]] int ThreadIndex() const override { return _threadIndex; }
        [[nodiscard]] const std::vector<Participant>& Participants() const override { return _participants; }

        // Drops events not yet applied. Main thread, on a game load.
        void DiscardPending();

    protected:
        // OThread.psc: the thread containing the player always has the ID 0.
        static constexpr int PlayerThread = 0;

        // Safe from any thread.
        void Push(ThreadEvent a_event);

        // Main thread, from Poll(): the cast is needed after a start or scene change and didn't come with
        // the event. a_ticket goes back in the Cast event. The native provider never needs this.
        virtual void RequestCast(std::uint64_t a_ticket) { (void)a_ticket; }

    private:
        void Apply(ThreadEvent& a_event, bool& a_castWanted);
        [[nodiscard]] bool BuildParticipants(std::vector<Participant>& a_participants);
        [[nodiscard]] ParticipantKind Classify(RE::Actor* a_actor) const;

        std::mutex _queueLock;
        std::vector<ThreadEvent> _queue;
        std::atomic<bool> _dirty{ true };

        // Main thread only from here on.
        RE::TESFaction* _schlongFaction{ nullptr };
        core::ThreadStages _stages;
        bool _running{ false };        // thread 0 exists, as far as the events say
        bool _finishingPoll{ false };  // it just ended: report it as finishing for one poll
        bool _castKnown{ false };
        std::vector<RE::FormID> _cast;
        std::uint64_t _castTicket{ 0 };
        bool _warnedChild{ false };
        bool _warnedNoPlayer{ false };

        int _threadIndex{ -1 };
        std::vector<Participant> _participants;
    };
}
