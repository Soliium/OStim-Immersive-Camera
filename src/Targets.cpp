#include "Targets.h"

namespace oic
{
    RE::NiAVObject* NodeCache::Resolve(RE::Actor* a_actor, const RE::BSFixedString& a_name)
    {
        auto* root = a_actor ? a_actor->Get3D(false) : nullptr;
        if (!root) {
            Clear();
            return nullptr;
        }
        const bool valid = _root.get() == root && _node && _name == a_name && (_node.get() == root || _node->parent);
        if (!valid) {
            _root.reset(root);
            _node.reset(root->GetObjectByName(a_name));
            _name = a_name;
        }
        return _node.get();
    }

    void NodeCache::Clear()
    {
        _root.reset();
        _node.reset();
    }

    const Targets::Target* Targets::Selected() const
    {
        return _selected && *_selected < _targets.size() ? &_targets[*_selected] : nullptr;
    }

    void Targets::RefreshNodeNames()
    {
        auto settings = Config::Get();
        if (settings == _nodeSettings) {
            return;
        }
        const auto convert = [](const std::vector<std::string>& a_names) {
            std::vector<RE::BSFixedString> result;
            result.reserve(a_names.size());
            for (const auto& name : a_names) {
                result.emplace_back(name.c_str());
            }
            return result;
        };
        _maleNodes = convert(settings->maleNodes);
        _femaleNodes = convert(settings->femaleNodes);
        _nodeSettings = std::move(settings);
    }

    std::optional<Targets::Target> Targets::Refresh(const std::vector<Participant>& a_participants)
    {
        std::optional<Target> previous;
        if (const auto* selected = Selected()) {
            previous = *selected;
        }

        RefreshNodeNames();
        _targets.clear();
        for (const auto& participant : a_participants) {
            const auto actor = participant.handle.get();
            auto* root = actor ? actor->Get3D(false) : nullptr;
            if (!root) {
                logger::debug("Target: skipping an actor with no loaded 3D");
                continue;
            }

            // The female skeleton also has the Genitals bones, so a node existing doesn't say
            // which setup an actor has. The list has to come from what the actor is.
            const auto& nodes = participant.kind == ParticipantKind::Female ? _femaleNodes : _maleNodes;
            const auto found = std::ranges::find_if(nodes, [&](const RE::BSFixedString& a_name) { return root->GetObjectByName(a_name) != nullptr; });
            if (found != nodes.end()) {
                _targets.push_back({ participant.handle, *found, { actor->IsPlayerRef(), participant.kind == ParticipantKind::Male } });
            } else {
                logger::debug("Target: {} has none of its configured nodes", actor->GetDisplayFullName());
            }
        }
        return previous;
    }

    std::optional<std::size_t> Targets::Find(const Target& a_target) const
    {
        const auto it = std::ranges::find_if(_targets, [&](const Target& a_candidate) {
            return a_candidate.actor == a_target.actor && a_candidate.node == a_target.node;
        });
        if (it == _targets.end()) {
            return std::nullopt;
        }
        return static_cast<std::size_t>(std::distance(_targets.begin(), it));
    }

    void Targets::Rebuild(const std::vector<Participant>& a_participants)
    {
        const auto previous = Refresh(a_participants);

        // A 3D reset can briefly hide the player's chosen target, so go back to it when it returns.
        if (_preferred) {
            if (const auto restored = Find(*_preferred)) {
                _selected = restored;
                _preferred.reset();
                LogSelection("restored"sv);
                return;
            }
        }

        if (previous) {
            if (const auto kept = Find(*previous)) {
                _selected = kept;
                return;
            }
            logger::info("Target lost: its actor or node no longer exists in the loaded 3D");
            if (!_preferred) {
                _preferred = previous;
            }
        }

        std::vector<core::TargetTraits> traits;
        traits.reserve(_targets.size());
        for (const auto& target : _targets) {
            traits.push_back(target.traits);
        }

        const auto lockOn = Config::Get()->lockOn;
        _selected = core::PickDefaultTarget(traits, lockOn);
        if (_selected) {
            LogSelection(std::format("default ({})", core::LockOnName(lockOn)));
        } else {
            logger::info("Target: none available");
        }
    }

    bool Targets::Cycle(const std::vector<Participant>& a_participants)
    {
        // A fresh list, so actors and nodes that vanished since the last poll are skipped.
        const auto previous = Refresh(a_participants);
        _preferred.reset();

        _selected = core::NextIndex(previous ? Find(*previous) : std::nullopt, _targets.size());
        if (!_selected) {
            logger::info("Target cycle: no targets available");
            return false;
        }
        LogSelection("cycle"sv);
        return true;
    }

    void Targets::Clear()
    {
        _targets.clear();
        _selected.reset();
        _preferred.reset();
        _cache.Clear();
    }

    std::optional<RE::NiPoint3> Targets::ResolveWorld()
    {
        const auto* target = Selected();
        if (!target) {
            return std::nullopt;
        }
        const auto actor = target->actor.get();
        const auto* node = _cache.Resolve(actor.get(), target->node);
        if (!node) {
            return std::nullopt;
        }
        return node->world.translate;
    }

    std::string Targets::DescribeSelection() const
    {
        const auto* target = Selected();
        if (!target) {
            return "no target";
        }
        const auto actor = target->actor.get();
        return std::format("{} - {} ({}/{})", actor ? actor->GetDisplayFullName() : "<unloaded>", target->node.c_str(), *_selected + 1, _targets.size());
    }

    void Targets::LogSelection(std::string_view a_reason) const
    {
        logger::info("Target selected: reason={} {}", a_reason, DescribeSelection());
    }
}
