#include "creaturemodel.hpp"

#include <algorithm>
#include <array>

#include <components/misc/strings/algorithm.hpp>

namespace ESM4
{
    namespace
    {
        constexpr std::string_view sVoidPart = "nvvoid.nif";
        constexpr std::string_view sMarker = "marker_creature.nif";
        constexpr std::string_view sLocomotion = "locomotion";

        struct MovementGroup
        {
            std::string_view mSequence;
            std::string_view mGroup;
        };

        constexpr std::array<MovementGroup, 11> sMovementGroups{ {
            { "idle", "idle" },
            { "turnleft", "turnleft" },
            { "turnright", "turnright" },
            { "forward", "walkforward" },
            { "backward", "walkback" },
            { "left", "walkleft" },
            { "right", "walkright" },
            { "fastforward", "runforward" },
            { "fastbackward", "runback" },
            { "fastleft", "runleft" },
            { "fastright", "runright" },
        } };

        constexpr bool isLetter(char c)
        {
            return c >= 'a' && c <= 'z';
        }
    }

    bool isVoidCreatureModel(VFS::Path::NormalizedView skeleton, const std::vector<std::string>& parts)
    {
        if (skeleton.empty() || skeleton.filename().value() == sMarker)
            return true;
        return !parts.empty() && std::all_of(parts.begin(), parts.end(), [](const std::string& part) {
            return Misc::StringUtils::ciEqual(part, sVoidPart);
        });
    }

    std::vector<VFS::Path::Normalized> creaturePartPaths(
        VFS::Path::NormalizedView skeleton, const std::vector<std::string>& parts)
    {
        std::vector<VFS::Path::Normalized> result;
        result.reserve(parts.size());
        for (const std::string& part : parts)
        {
            if (part.empty())
                continue;
            VFS::Path::Normalized path(skeleton.parent());
            path /= VFS::Path::NormalizedView(VFS::Path::Normalized(part));
            result.push_back(std::move(path));
        }
        return result;
    }

    CreatureAnimationSet getCreatureAnimationSet(std::string_view fileName)
    {
        if (fileName.starts_with("sneak") || fileName.starts_with("swim"))
            return CreatureAnimationSet::Other;
        if (fileName.starts_with("mt"))
            return CreatureAnimationSet::Movement;
        if (fileName.starts_with("h2h"))
            return CreatureAnimationSet::Other;
        // 1hp, 1hm, 1gt, 1md, 1lm, 2ha, 2hh, 2hl, 2hm, 2hr: the number of hands and two letters for the weapon.
        if (fileName.size() > 3 && (fileName[0] == '1' || fileName[0] == '2') && isLetter(fileName[1])
            && isLetter(fileName[2]) && isLetter(fileName[3]))
            return CreatureAnimationSet::Other;
        return CreatureAnimationSet::Unnamed;
    }

    std::string_view getCreatureAnimationGroup(std::string_view sequence)
    {
        for (const MovementGroup& group : sMovementGroups)
            if (group.mSequence == sequence)
                return group.mGroup;
        return {};
    }

    bool isCreatureAnimationCandidate(VFS::Path::NormalizedView skeleton, VFS::Path::NormalizedView file)
    {
        if (skeleton.empty() || file.extension() != "kf")
            return false;
        const VFS::Path::NormalizedView directory = file.parent();
        if (directory != skeleton.parent())
        {
            VFS::Path::Normalized locomotion(skeleton.parent());
            locomotion /= sLocomotion;
            if (directory != VFS::Path::NormalizedView(locomotion))
                return false;
        }
        return getCreatureAnimationSet(file.filename().value()) != CreatureAnimationSet::Other;
    }

    std::vector<CreatureAnimationFile> selectCreatureAnimationFiles(
        const std::vector<CreatureAnimationCandidate>& candidates)
    {
        std::vector<CreatureAnimationFile> result;
        for (const MovementGroup& group : sMovementGroups)
        {
            const CreatureAnimationCandidate* best = nullptr;
            CreatureAnimationSet bestSet = CreatureAnimationSet::Other;
            for (const CreatureAnimationCandidate& candidate : candidates)
            {
                if (candidate.mSequence != group.mSequence)
                    continue;
                const CreatureAnimationSet set
                    = getCreatureAnimationSet(VFS::Path::NormalizedView(candidate.mPath).filename().value());
                if (set == CreatureAnimationSet::Other)
                    continue;
                if (best == nullptr || set < bestSet || (set == bestSet && candidate.mPath < best->mPath))
                {
                    best = &candidate;
                    bestSet = set;
                }
            }
            if (best != nullptr)
                result.push_back({ best->mPath, best->mSequence, group.mGroup });
        }
        return result;
    }
}
