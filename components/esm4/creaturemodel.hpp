#ifndef ESM4_CREATUREMODEL_H
#define ESM4_CREATUREMODEL_H

#include <string>
#include <string_view>
#include <vector>

#include <components/vfs/pathutil.hpp>

namespace ESM4
{
    /// Whether an FO3/FNV creature's model stands for "nothing here": no model at all, the editor's
    /// creature marker, or a skeleton dressed in nothing but the void part (nvvoid.nif), which is what
    /// the game's levelled lists put at a spawn point to leave it empty.
    bool isVoidCreatureModel(VFS::Path::NormalizedView skeleton, const std::vector<std::string>& parts);

    /// The body-part files a creature record names (NIFZ). They live beside its skeleton.
    std::vector<VFS::Path::Normalized> creaturePartPaths(
        VFS::Path::NormalizedView skeleton, const std::vector<std::string>& parts);

    /// Which of an actor's animation sets an FO3/FNV kf file belongs to, which is all its name can be trusted
    /// for: a set, in front of whatever the animator called the file.
    enum class CreatureAnimationSet
    {
        Movement, ///< "mt": what an actor does with nothing in its hands.
        Unnamed, ///< No set in the name.
        Other, ///< A weapon set ("h2h", "1hp", "2hr", ...), or the sneaking or swimming form of any set.
    };

    /// @param fileName In lower case, without directories.
    CreatureAnimationSet getCreatureAnimationSet(std::string_view fileName);

    /// The animation group the engine asks for by the name of an FO3/FNV sequence ("forward" is "walkforward").
    /// Empty for a sequence that is not standing, walking, running or turning.
    /// @param sequence In lower case, which is how the kf loader names the text keys.
    std::string_view getCreatureAnimationGroup(std::string_view sequence);

    /// Whether a file can hold one of a creature's movement animations: a kf file of the movement set, or of
    /// no set, right beside the skeleton or right inside its `locomotion` directory.
    bool isCreatureAnimationCandidate(VFS::Path::NormalizedView skeleton, VFS::Path::NormalizedView file);

    struct CreatureAnimationCandidate
    {
        VFS::Path::Normalized mPath;
        /// The name of the sequence the file holds, in lower case.
        std::string mSequence;
    };

    struct CreatureAnimationFile
    {
        VFS::Path::Normalized mPath;
        /// The name of the file's sequence in lower case, which is what its text keys carry.
        std::string mSequence;
        /// The animation group the engine asks for.
        std::string_view mGroup;
    };

    /// The file for each movement group, out of the candidates.
    ///
    /// What a file holds is the name of the sequence inside it, not the name of the file: FalloutNV.esm's 44
    /// creature skeletons come with locomotion/mtfoward.kf (deathclaw, nightstalker), mtfastfoward.kf,
    /// forwardwalk.kf and fastforward.kf (alien) beside the regular mtforward.kf and mtfastforward.kf. Where
    /// several files hold the same sequence, the movement set is preferred to a file of no set (the human
    /// skeleton's mtidle.kf to its pamtidle.kf); the census (workspace tools/creakfcensus.py) finds no other
    /// tie, and one would be settled by path.
    std::vector<CreatureAnimationFile> selectCreatureAnimationFiles(
        const std::vector<CreatureAnimationCandidate>& candidates);
}

#endif
