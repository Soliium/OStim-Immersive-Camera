#pragma once

namespace oic
{
    enum class ParticipantKind
    {
        Male,
        Female,
        Futa,  // female base sex, and OStim counts the actor as having a penis (OStimSchlongifiedFaction)
        Creature
    };

    struct Participant
    {
        RE::ActorHandle handle;
        ParticipantKind kind{ ParticipantKind::Male };

        bool operator==(const Participant&) const = default;
    };

    // The OStim scene the player is in, if any. One implementation per way of reaching OStim, picked at
    // kDataLoaded. Everything except event handling runs on the main thread.
    class ISceneProvider
    {
    public:
        virtual ~ISceneProvider() = default;

        // "OStim Standalone (native)", "OStim Standalone (events only)" or "none".
        [[nodiscard]] virtual std::string_view Name() const = 0;

        // Applies what OStim reported since the last call. Returns true when the thread or its cast changed.
        virtual bool Poll() = 0;

        // Forgets the scene, for a game load. Events that arrived after the load are kept.
        virtual void Reset() = 0;

        // True once after an OStim event arrived, as a hint to poll now.
        [[nodiscard]] virtual bool ConsumeDirty() = 0;

        [[nodiscard]] virtual bool InScene() const = 0;
        // Between the scene's first animation and the thread's end.
        [[nodiscard]] virtual bool IsPlaying() const = 0;
        [[nodiscard]] virtual bool IsFinishing() const = 0;
        // The player is out of a scene that's still running. OStim has no such state, so this is always
        // false (kept so the camera logic is the same as in SL Immersive Camera).
        [[nodiscard]] virtual bool IsPaused() const = 0;

        // OStim's thread ID. The player's thread is always 0.
        [[nodiscard]] virtual int ThreadIndex() const = 0;
        [[nodiscard]] virtual const std::vector<Participant>& Participants() const = 0;
    };

    namespace Scene
    {
        // Asks OStim.dll for its native thread interface. Call once on kPostPostLoad.
        void RequestNativeInterface();

        // Picks the provider for what's installed and logs the choice. Call once on kDataLoaded.
        void Initialize();

        // Drops OStim events still waiting to be applied. Call on the main thread when a game loads.
        void DiscardPending();

        // The active provider. A no-op provider before Initialize or when OStim isn't usable.
        [[nodiscard]] ISceneProvider& Get();
    }
}
