#pragma once

// The parts of Accurate Penetration's (PPA) SKSE API this mod uses, declared to match the layout of
// AccuratePenetrationAPI.h from https://asdasdduck.github.io/ppa-docs/skse-api.html (API version 1).
// Only the listener is used. Everything is looked up at runtime, so the DLL is never a link dependency.

namespace oic::PPA::API
{
    inline constexpr auto PluginDLL = L"AccuratePenetration.dll";
    inline constexpr auto GetAPIFunctionNameV1 = "AccuratePenetration_GetAPI_V1";
    inline constexpr std::uint32_t Version = 1;

    enum class SceneContext : std::uint32_t
    {
        None = 0
        // Bit flags (Vaginal, Anal, Oral, ...) that this mod doesn't read.
    };

    enum class PenetrationSite : std::uint8_t
    {
        None = 0,
        Mouth,
        Anus,
        Vagina,
        Both,
        HandL,
        HandR,
        Hands
    };

    struct InteractionPartner
    {
        RE::ActorHandle actor;
        PenetrationSite site{ PenetrationSite::None };  // confirmed site, None until contact
        std::uint8_t position{ 0 };
        float penetrationDepth{ 0.0f };
        float penisSize{ 0.0f };  // game units
        float penisGirth{ 0.0f };
    };

    struct AnimationUpdateEvent
    {
        std::uint32_t apiVersion{ Version };
        std::uint32_t size{ sizeof(AnimationUpdateEvent) };
        RE::ActorHandle receiver;
        std::uint8_t position{ 1 };
        SceneContext context{ SceneContext::None };
        const InteractionPartner* selfInteraction{ nullptr };
        const InteractionPartner* actors{ nullptr };
        std::uint32_t actorCount{ 0 };
        float anusOpening{ 0.0f };
        float vaginalOpening{ 0.0f };
        bool ending{ false };
    };

    using ListenerHandle = std::uint64_t;
    using AnimationUpdateCallback = void(__cdecl*)(const AnimationUpdateEvent* a_event, void* a_userData);
    using RegisterAnimationUpdateListenerFn = ListenerHandle(__cdecl*)(AnimationUpdateCallback a_callback, void* a_userData);
    using UnregisterAnimationUpdateListenerFn = bool(__cdecl*)(ListenerHandle a_handle);

    struct InterfaceV1
    {
        std::uint32_t version{ Version };
        std::uint32_t size{ sizeof(InterfaceV1) };
        RegisterAnimationUpdateListenerFn RegisterAnimationUpdateListener{ nullptr };
        UnregisterAnimationUpdateListenerFn UnregisterAnimationUpdateListener{ nullptr };
    };

    using GetAPIFn = const InterfaceV1*(__cdecl*)();
}
