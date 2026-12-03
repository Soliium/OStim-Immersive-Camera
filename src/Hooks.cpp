#include "Hooks.h"

#include "Camera.h"

namespace oic::Hooks
{
    namespace
    {
        // TESCameraState::Update, vtable slot 3 on SE and AE (TESCameraState.h).
        constexpr std::size_t UpdateSlot = 3;

        template <class State>
        struct UpdateHook
        {
            static void Thunk(State* a_state, RE::BSTSmartPointer<RE::TESCameraState>& a_nextState)
            {
                auto& camera = Camera::Get();
                camera.BeforeStateUpdate(a_state);
                Original(a_state, a_nextState);
                camera.AfterStateUpdate(a_state, a_state->translation);
            }

            static void Install()
            {
                REL::Relocation<std::uintptr_t> vtable{ State::VTABLE[0] };
                Original = vtable.write_vfunc(UpdateSlot, Thunk);
            }

            static inline REL::Relocation<decltype(Thunk)> Original;
        };

        bool g_installed = false;
    }

    void Install()
    {
        if (g_installed) {
            return;
        }
        g_installed = true;
        UpdateHook<RE::ThirdPersonState>::Install();
        UpdateHook<RE::FreeCameraState>::Install();
        logger::info("Hooks: installed on ThirdPersonState and FreeCameraState Update");
    }
}
