#pragma once

#include "Config.h"
#include "OStim/ISceneProvider.h"

namespace oic
{
    // Looks up a named node on an actor without keeping anything that can dangle: the node is held
    // by a reference-counted pointer, and it's looked up again when the actor's 3D root changes or
    // the node has been detached from it.
    class NodeCache
    {
    public:
        [[nodiscard]] RE::NiAVObject* Resolve(RE::Actor* a_actor, const RE::BSFixedString& a_name);
        void Clear();

    private:
        RE::NiPointer<RE::NiAVObject> _root;
        RE::NiPointer<RE::NiAVObject> _node;
        RE::BSFixedString _name;
    };

    // The nodes the camera can follow in the current scene, and which one is selected.
    class Targets
    {
    public:
        struct Target
        {
            RE::ActorHandle actor;
            RE::BSFixedString node;
            core::TargetTraits traits;
        };

        // Re-reads every actor's loaded 3D. Keeps the selection if it still exists, otherwise picks the default.
        void Rebuild(const std::vector<Participant>& a_participants);

        // Moves to the next available target, wrapping around. Returns true if anything is selected.
        bool Cycle(const std::vector<Participant>& a_participants);

        void Clear();

        // World position of the selected node this frame, or nothing if it isn't available right now.
        [[nodiscard]] std::optional<RE::NiPoint3> ResolveWorld();

        [[nodiscard]] bool HasTarget() const { return Selected() != nullptr; }

        // The actor that owns the selected node, or an empty handle.
        [[nodiscard]] RE::ActorHandle SelectedActor() const
        {
            const auto* target = Selected();
            return target ? target->actor : RE::ActorHandle{};
        }

        // "Name - node (2/3)", for messages and the log.
        [[nodiscard]] std::string DescribeSelection() const;

    private:
        // Re-reads the targets and returns what was selected before.
        std::optional<Target> Refresh(const std::vector<Participant>& a_participants);
        void RefreshNodeNames();
        [[nodiscard]] const Target* Selected() const;
        [[nodiscard]] std::optional<std::size_t> Find(const Target& a_target) const;
        void LogSelection(std::string_view a_reason) const;

        std::vector<Target> _targets;
        std::optional<std::size_t> _selected;
        std::optional<Target> _preferred;  // a selection that vanished, restored if its 3D comes back
        NodeCache _cache;

        // The INI node lists as game strings, rebuilt when the settings change.
        std::shared_ptr<const Settings> _nodeSettings;
        std::vector<RE::BSFixedString> _maleNodes;
        std::vector<RE::BSFixedString> _femaleNodes;
    };
}
