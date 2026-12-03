#include "Camera.h"
#include "Config.h"
#include "Hooks.h"
#include "Input.h"
#include "Menu.h"
#include "PPA/PPA.h"
#include "OStim/ISceneProvider.h"

namespace
{
    void InitLog()
    {
        auto directory = logger::log_directory();
        if (!directory) {
            return;
        }
        *directory /= MOD_NAME ".log";
        auto sink = std::make_shared<spdlog::sinks::basic_file_sink_mt>(directory->string(), true);
        auto log = std::make_shared<spdlog::logger>("global log", std::move(sink));
        log->set_level(spdlog::level::info);
        log->flush_on(spdlog::level::info);
        spdlog::set_default_logger(std::move(log));
        spdlog::set_pattern("[%H:%M:%S.%e] [%l] %v");
    }

    void ReloadConfig()
    {
        oic::Config::Load();
        oic::Config::ApplyLogLevel();
    }

    void OnMessage(SKSE::MessagingInterface::Message* a_message)
    {
        auto& camera = oic::Camera::Get();
        switch (a_message->type) {
        case SKSE::MessagingInterface::kPostLoad:
            oic::Menu::Register();
            break;
        case SKSE::MessagingInterface::kPostPostLoad:
            // Every plugin is loaded, so OStim.dll can hand out its interface.
            oic::Scene::RequestNativeInterface();
            break;
        case SKSE::MessagingInterface::kDataLoaded:
            oic::PPA::Initialize();
            oic::Scene::Initialize();
            oic::Input::Register();
            break;
        case SKSE::MessagingInterface::kPreLoadGame:
            // OStim events from the session being left behind no longer apply.
            oic::Scene::DiscardPending();
            camera.RequestReset();
            ReloadConfig();
            break;
        case SKSE::MessagingInterface::kNewGame:
            oic::Scene::DiscardPending();
            ReloadConfig();
            [[fallthrough]];
        case SKSE::MessagingInterface::kPostLoadGame:
            camera.RequestReset();
            // SmoothCam wraps the same vtable slots during this message. A task runs after every plugin
            // has handled it, so these hooks end up outside SmoothCam's and see its final pose.
            SKSE::GetTaskInterface()->AddTask([] { oic::Hooks::Install(); });
            break;
        default:
            break;
        }
    }
}

SKSEPluginLoad(const SKSE::LoadInterface* a_skse)
{
    SKSE::Init(a_skse, { .log = false });
    InitLog();
    logger::info("{} {} loaded", MOD_NAME, MOD_VERSION_STRING);

    ReloadConfig();

    if (!SKSE::GetMessagingInterface()->RegisterListener(OnMessage)) {
        logger::error("Messaging registration failed");
        return false;
    }
    return true;
}
