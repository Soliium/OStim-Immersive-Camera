#pragma once

// Optional integration with Accurate Penetration (PPA, AccuratePenetration.dll).
//
// Without PPA every call here returns at once and no listener is registered, so the mod costs nothing
// extra. With PPA, a listener runs only while it's wanted (tracking on and the thrust effect on). It
// records the penetration depth of the actor the camera follows, for the camera's thrust zoom.
// Everything except IsInstalled() runs on the main thread, which is where PPA calls its listeners.
namespace oic::PPA
{
    // Looks for PPA and its API. Called once, at kDataLoaded.
    void Initialize();

    // PPA is loaded and its API is one this mod understands. Safe from any thread.
    [[nodiscard]] bool IsInstalled();

    // Registers the listener while a_wanted, and unregisters it otherwise.
    void SetListening(bool a_wanted);

    // The actor whose thrusts count, as performer or receiver. An empty handle means nobody.
    void SetTrackedActor(RE::ActorHandle a_actor);

    // The tracked actor's deepest depth since the last call, as a share of the penis length
    // (1 = full length), or nothing without contact. Holds the last value for a moment between
    // physics updates, so a high frame rate doesn't read as lost contact.
    [[nodiscard]] std::optional<float> TakeDepth();

    // Forgets every sample. The listener stays registered.
    void Reset();
}
