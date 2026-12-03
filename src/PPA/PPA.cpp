#include "PPA/PPA.h"

#include "Core.h"
#include "PPA/API.h"

namespace oic::PPA
{
    namespace
    {
        // Used when PPA reports no penis size, to turn a depth in units into a share of the length.
        constexpr float FallbackLength = 20.0f;
        constexpr float MinLength = 1.0f;
        // How long the last depth holds without a new physics update before contact counts as lost.
        constexpr std::int64_t ContactHoldMs = 150;

        const API::InterfaceV1* g_api = nullptr;
        std::atomic<bool> g_installed{ false };
        API::ListenerHandle g_listener = 0;

        RE::ActorHandle g_tracked;
        // Deepest normalized depth since the last TakeDepth(), if any arrived.
        std::optional<float> g_pending;
        float g_lastDepth = 0.0f;
        std::int64_t g_lastSampleMs = 0;

        void ClearSamples()
        {
            g_pending.reset();
            g_lastDepth = 0.0f;
            g_lastSampleMs = 0;
        }

        [[nodiscard]] float Normalize(const API::InteractionPartner& a_partner)
        {
            const float length = a_partner.penisSize >= MinLength ? a_partner.penisSize : FallbackLength;
            return std::max(a_partner.penetrationDepth, 0.0f) / length;
        }

        // Called by PPA on the main thread after each receiver's physics update. Kept short: it only
        // keeps the deepest confirmed contact that involves the tracked actor.
        void __cdecl OnAnimationUpdate(const API::AnimationUpdateEvent* a_event, void*)
        {
            if (!a_event || !g_tracked || a_event->apiVersion != API::Version || a_event->size < sizeof(API::AnimationUpdateEvent)) {
                return;
            }

            const bool trackedReceiver = a_event->receiver == g_tracked;
            const auto involvesTracked = [&](const API::InteractionPartner& a_partner) {
                return trackedReceiver || a_partner.actor == g_tracked;
            };

            if (a_event->ending) {
                bool involved = trackedReceiver;
                for (std::uint32_t i = 0; !involved && a_event->actors && i < a_event->actorCount; ++i) {
                    involved = a_event->actors[i].actor == g_tracked;
                }
                if (involved) {
                    ClearSamples();
                }
                return;
            }

            std::optional<float> deepest;
            const auto consider = [&](const API::InteractionPartner& a_partner) {
                if (a_partner.site != API::PenetrationSite::None && involvesTracked(a_partner)) {
                    deepest = std::max(deepest.value_or(0.0f), Normalize(a_partner));
                }
            };
            if (a_event->selfInteraction) {
                consider(*a_event->selfInteraction);
            }
            for (std::uint32_t i = 0; a_event->actors && i < a_event->actorCount; ++i) {
                consider(a_event->actors[i]);
            }

            if (deepest) {
                g_pending = std::max(g_pending.value_or(0.0f), *deepest);
            }
        }
    }

    void Initialize()
    {
        const HMODULE module = ::GetModuleHandleW(API::PluginDLL);
        if (!module) {
            logger::info("PPA: Accurate Penetration isn't loaded, the PPA options do nothing");
            return;
        }
        const auto getAPI = reinterpret_cast<API::GetAPIFn>(::GetProcAddress(module, API::GetAPIFunctionNameV1));
        const auto* api = getAPI ? getAPI() : nullptr;
        if (!api || api->version != API::Version || api->size < sizeof(API::InterfaceV1) ||
            !api->RegisterAnimationUpdateListener || !api->UnregisterAnimationUpdateListener) {
            logger::warn("PPA: AccuratePenetration.dll is loaded but its API v{} isn't available (got v{}), the PPA options do nothing",
                API::Version, api ? api->version : 0);
            return;
        }
        g_api = api;
        g_installed.store(true);
        logger::info("PPA: Accurate Penetration found (API v{})", api->version);
    }

    bool IsInstalled()
    {
        return g_installed.load(std::memory_order_relaxed);
    }

    void SetListening(bool a_wanted)
    {
        if (!g_api || a_wanted == (g_listener != 0)) {
            return;
        }
        if (a_wanted) {
            g_listener = g_api->RegisterAnimationUpdateListener(OnAnimationUpdate, nullptr);
            if (g_listener) {
                logger::info("PPA: listening for thrusts");
            } else {
                // Not retried every frame: this only fails for a null callback, so it won't start working.
                logger::error("PPA: could not register the listener, the thrust effect is off for this session");
                g_api = nullptr;
            }
        } else {
            g_api->UnregisterAnimationUpdateListener(g_listener);
            g_listener = 0;
            ClearSamples();
            logger::info("PPA: stopped listening");
        }
    }

    void SetTrackedActor(RE::ActorHandle a_actor)
    {
        if (a_actor != g_tracked) {
            g_tracked = a_actor;
            ClearSamples();
        }
    }

    std::optional<float> TakeDepth()
    {
        const auto now = core::NowMs();
        if (g_pending) {
            g_lastDepth = *g_pending;
            g_lastSampleMs = now;
            g_pending.reset();
            return g_lastDepth;
        }
        if (g_lastSampleMs != 0 && now - g_lastSampleMs < ContactHoldMs) {
            return g_lastDepth;
        }
        return std::nullopt;
    }

    void Reset()
    {
        ClearSamples();
    }
}
