#include <components/esm4/creaturemodel.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <set>
#include <string>

namespace ESM4
{
    namespace
    {
        using VFS::Path::Normalized;
        using VFS::Path::NormalizedView;

        constexpr NormalizedView sDog("meshes/creatures/dog/skeleton.nif");

        const CreatureAnimationFile* find(const std::vector<CreatureAnimationFile>& files, std::string_view group)
        {
            const auto found = std::find_if(
                files.begin(), files.end(), [&](const CreatureAnimationFile& file) { return file.mGroup == group; });
            return found == files.end() ? nullptr : &*found;
        }

        bool isCandidateOfTheDog(std::string_view file)
        {
            return isCreatureAnimationCandidate(sDog, Normalized(file));
        }

        CreatureAnimationCandidate candidate(std::string_view path, std::string_view sequence)
        {
            return { Normalized(path), std::string(sequence) };
        }

        TEST(Esm4CreatureModelTest, aCreatureWithoutAModelIsVoid)
        {
            EXPECT_TRUE(isVoidCreatureModel(NormalizedView(), {}));
        }

        TEST(Esm4CreatureModelTest, theEditorMarkerIsVoid)
        {
            EXPECT_TRUE(isVoidCreatureModel(NormalizedView("meshes/marker_creature.nif"), {}));
        }

        TEST(Esm4CreatureModelTest, aSkeletonDressedOnlyInTheVoidPartIsVoid)
        {
            EXPECT_TRUE(isVoidCreatureModel(NormalizedView("meshes/creatures/nvraven/skeleton.nif"), { "NVVoid.NIF" }));
            EXPECT_TRUE(isVoidCreatureModel(
                NormalizedView("meshes/creatures/nvvoid/skeleton.nif"), { "nvvoid.nif", "nvvoid.nif" }));
        }

        TEST(Esm4CreatureModelTest, aSkeletonWithARealPartIsNotVoid)
        {
            EXPECT_FALSE(isVoidCreatureModel(sDog, { "dog.nif", "dogeyes.nif" }));
            EXPECT_FALSE(isVoidCreatureModel(sDog, { "nvvoid.nif", "dog.nif" }));
        }

        TEST(Esm4CreatureModelTest, aModelWithoutPartsIsNotVoid)
        {
            // One creature in the game is a single file with its geometry inside.
            EXPECT_FALSE(
                isVoidCreatureModel(NormalizedView("meshes/creatures/failedfevsubject/failedfevsubject.nif"), {}));
        }

        TEST(Esm4CreatureModelTest, partsLiveBesideTheSkeleton)
        {
            const std::vector<Normalized> paths = creaturePartPaths(sDog, { "Dog.NIF", "DogEyes.nif" });

            ASSERT_EQ(paths.size(), 2u);
            EXPECT_EQ(paths[0].value(), "meshes/creatures/dog/dog.nif");
            EXPECT_EQ(paths[1].value(), "meshes/creatures/dog/dogeyes.nif");
        }

        TEST(Esm4CreatureModelTest, emptyPartNamesAreLeftOut)
        {
            EXPECT_TRUE(creaturePartPaths(sDog, { "" }).empty());
            EXPECT_TRUE(creaturePartPaths(sDog, {}).empty());
        }

        // What a file is for is in its name only as far as the set goes: "mt" is an actor with nothing in its
        // hands, the weapon sets and the sneaking and swimming forms are for another day.
        TEST(Esm4CreatureModelTest, theSetOfAFileIsThePrefixOfItsName)
        {
            EXPECT_EQ(getCreatureAnimationSet("mtforward.kf"), CreatureAnimationSet::Movement);
            EXPECT_EQ(getCreatureAnimationSet("mtfoward.kf"), CreatureAnimationSet::Movement);
            EXPECT_EQ(getCreatureAnimationSet("forwardwalk.kf"), CreatureAnimationSet::Unnamed);
            EXPECT_EQ(getCreatureAnimationSet("pamtidle.kf"), CreatureAnimationSet::Unnamed);
            EXPECT_EQ(getCreatureAnimationSet("h2hforward.kf"), CreatureAnimationSet::Other);
            EXPECT_EQ(getCreatureAnimationSet("1hmforwardwalk.kf"), CreatureAnimationSet::Other);
            EXPECT_EQ(getCreatureAnimationSet("2hrfastforward.kf"), CreatureAnimationSet::Other);
            EXPECT_EQ(getCreatureAnimationSet("sneakmtforward.kf"), CreatureAnimationSet::Other);
            EXPECT_EQ(getCreatureAnimationSet("sneakforwardwalk.kf"), CreatureAnimationSet::Other);
            EXPECT_EQ(getCreatureAnimationSet("swimmtfastforward.kf"), CreatureAnimationSet::Other);
        }

        TEST(Esm4CreatureModelTest, degenerateFileNamesHaveNoSet)
        {
            EXPECT_EQ(getCreatureAnimationSet(""), CreatureAnimationSet::Unnamed);
            EXPECT_EQ(getCreatureAnimationSet("m"), CreatureAnimationSet::Unnamed);
            EXPECT_EQ(getCreatureAnimationSet("1h"), CreatureAnimationSet::Unnamed);
            // A digit and two letters are a weapon set only in front of a name.
            EXPECT_EQ(getCreatureAnimationSet("1st.kf"), CreatureAnimationSet::Unnamed);
        }

        TEST(Esm4CreatureModelTest, movementSequencesHaveTheGroupsTheEngineAsksFor)
        {
            EXPECT_EQ(getCreatureAnimationGroup("idle"), "idle");
            EXPECT_EQ(getCreatureAnimationGroup("forward"), "walkforward");
            EXPECT_EQ(getCreatureAnimationGroup("backward"), "walkback");
            EXPECT_EQ(getCreatureAnimationGroup("left"), "walkleft");
            EXPECT_EQ(getCreatureAnimationGroup("right"), "walkright");
            EXPECT_EQ(getCreatureAnimationGroup("fastforward"), "runforward");
            EXPECT_EQ(getCreatureAnimationGroup("fastbackward"), "runback");
            EXPECT_EQ(getCreatureAnimationGroup("fastleft"), "runleft");
            EXPECT_EQ(getCreatureAnimationGroup("fastright"), "runright");
            EXPECT_EQ(getCreatureAnimationGroup("turnleft"), "turnleft");
            EXPECT_EQ(getCreatureAnimationGroup("turnright"), "turnright");
        }

        TEST(Esm4CreatureModelTest, otherSequencesHaveNoGroup)
        {
            EXPECT_EQ(getCreatureAnimationGroup(""), "");
            EXPECT_EQ(getCreatureAnimationGroup("attackleft"), "");
            EXPECT_EQ(getCreatureAnimationGroup("specialidle_sack"), "");
            // The names are compared as the loader hands them over, in lower case.
            EXPECT_EQ(getCreatureAnimationGroup("Forward"), "");
        }

        TEST(Esm4CreatureModelTest, aCreaturesFilesLieBesideItsSkeletonOrInLocomotion)
        {
            EXPECT_TRUE(isCandidateOfTheDog("meshes/creatures/dog/mtidle.kf"));
            EXPECT_TRUE(isCandidateOfTheDog("meshes/creatures/dog/locomotion/mtforward.kf"));
            EXPECT_FALSE(isCandidateOfTheDog("meshes/creatures/dog/idleanims/mtidle.kf"));
            EXPECT_FALSE(isCandidateOfTheDog("meshes/creatures/dog/locomotion/hurt/mtforward.kf"));
            EXPECT_FALSE(isCandidateOfTheDog("meshes/creatures/dogs/mtidle.kf"));
            EXPECT_FALSE(isCandidateOfTheDog("meshes/creatures/mtidle.kf"));
        }

        TEST(Esm4CreatureModelTest, onlyKfFilesOfTheDefaultSetsAreCandidates)
        {
            EXPECT_FALSE(isCandidateOfTheDog("meshes/creatures/dog/skeleton.nif"));
            EXPECT_FALSE(isCandidateOfTheDog("meshes/creatures/dog/mtidle.kf.bak"));
            EXPECT_FALSE(isCandidateOfTheDog("meshes/creatures/dog/locomotion/h2hforward.kf"));
            EXPECT_FALSE(isCandidateOfTheDog("meshes/creatures/dog/swimmtforward.kf"));
            EXPECT_TRUE(isCandidateOfTheDog("meshes/creatures/dog/locomotion/forwardwalk.kf"));
            EXPECT_FALSE(isCreatureAnimationCandidate(NormalizedView(), Normalized("meshes/creatures/dog/mtidle.kf")));
        }

        // The deathclaw's walk is locomotion/mtfoward.kf, the nightstalker's run mtfastfoward.kf: only the
        // sequence inside says what a file is.
        TEST(Esm4CreatureModelTest, theSequenceSaysWhatAFileIsNotItsName)
        {
            const std::vector<CreatureAnimationFile> found = selectCreatureAnimationFiles({
                candidate("meshes/creatures/deathclaw/locomotion/mtfoward.kf", "forward"),
                candidate("meshes/creatures/deathclaw/locomotion/mtfastforward.kf", "fastforward"),
                candidate("meshes/creatures/deathclaw/mtidle.kf", "idle"),
            });
            ASSERT_EQ(found.size(), 3u);
            ASSERT_NE(find(found, "walkforward"), nullptr);
            EXPECT_EQ(find(found, "walkforward")->mPath, "meshes/creatures/deathclaw/locomotion/mtfoward.kf");
            EXPECT_EQ(find(found, "walkforward")->mSequence, "forward");
            EXPECT_EQ(find(found, "runforward")->mPath, "meshes/creatures/deathclaw/locomotion/mtfastforward.kf");
            EXPECT_EQ(find(found, "idle")->mPath, "meshes/creatures/deathclaw/mtidle.kf");
        }

        // The alien of Mothership Zeta: forwardwalk.kf, fastforward.kf, and the armed and sneaking forms beside.
        TEST(Esm4CreatureModelTest, filesWithoutASetAreTakenWhereNoMovementFileIs)
        {
            const std::vector<CreatureAnimationFile> found = selectCreatureAnimationFiles({
                candidate("meshes/dlc05/creatures/alien/locomotion/1hmforwardwalk.kf", "forward"),
                candidate("meshes/dlc05/creatures/alien/locomotion/forwardwalk.kf", "forward"),
                candidate("meshes/dlc05/creatures/alien/sneakforwardwalk.kf", "forward"),
            });
            ASSERT_EQ(found.size(), 1u);
            EXPECT_EQ(found[0].mPath, "meshes/dlc05/creatures/alien/locomotion/forwardwalk.kf");
            EXPECT_EQ(found[0].mGroup, "walkforward");
        }

        // characters/_male: mtidle.kf and the power armour's pamtidle.kf both hold "Idle".
        TEST(Esm4CreatureModelTest, aMovementFileIsPreferredToOneWithoutASet)
        {
            for (const bool movementFirst : { true, false })
            {
                std::vector<CreatureAnimationCandidate> candidates{
                    candidate("meshes/characters/_male/locomotion/pamtidle.kf", "idle"),
                    candidate("meshes/characters/_male/locomotion/mtidle.kf", "idle"),
                };
                if (movementFirst)
                    std::swap(candidates[0], candidates[1]);
                const std::vector<CreatureAnimationFile> found = selectCreatureAnimationFiles(candidates);
                ASSERT_EQ(found.size(), 1u);
                EXPECT_EQ(found[0].mPath, "meshes/characters/_male/locomotion/mtidle.kf");
            }
        }

        TEST(Esm4CreatureModelTest, amongEqualFilesTheChoiceDoesNotDependOnTheirOrder)
        {
            const CreatureAnimationCandidate beside = candidate("meshes/creatures/dog/mtforward.kf", "forward");
            const CreatureAnimationCandidate inside
                = candidate("meshes/creatures/dog/locomotion/mtforward.kf", "forward");
            const std::vector<CreatureAnimationFile> one = selectCreatureAnimationFiles({ beside, inside });
            const std::vector<CreatureAnimationFile> other = selectCreatureAnimationFiles({ inside, beside });
            ASSERT_EQ(one.size(), 1u);
            ASSERT_EQ(other.size(), 1u);
            EXPECT_EQ(one[0].mPath, other[0].mPath);
        }

        TEST(Esm4CreatureModelTest, weaponSetsAndOtherSequencesGiveNoAnimations)
        {
            EXPECT_TRUE(
                selectCreatureAnimationFiles({
                                                 candidate("meshes/creatures/dog/locomotion/h2hforward.kf", "forward"),
                                                 candidate("meshes/creatures/dog/h2hattackleft.kf", "attackleft"),
                                                 candidate("meshes/creatures/dog/mtequip.kf", "equip"),
                                                 candidate("meshes/creatures/dog/mtnameless.kf", ""),
                                             })
                    .empty());
        }

        TEST(Esm4CreatureModelTest, aCreatureWithoutFilesHasNoAnimations)
        {
            EXPECT_TRUE(selectCreatureAnimationFiles({}).empty());
        }

        TEST(Esm4CreatureModelTest, everyMovementGroupIsGivenOnce)
        {
            const std::vector<CreatureAnimationFile> found = selectCreatureAnimationFiles({
                candidate("meshes/creatures/dog/mtidle.kf", "idle"),
                candidate("meshes/creatures/dog/mtturnleft.kf", "turnleft"),
                candidate("meshes/creatures/dog/mtturnright.kf", "turnright"),
                candidate("meshes/creatures/dog/locomotion/mtforward.kf", "forward"),
                candidate("meshes/creatures/dog/locomotion/mtbackward.kf", "backward"),
                candidate("meshes/creatures/dog/locomotion/mtleft.kf", "left"),
                candidate("meshes/creatures/dog/locomotion/mtright.kf", "right"),
                candidate("meshes/creatures/dog/locomotion/mtfastforward.kf", "fastforward"),
                candidate("meshes/creatures/dog/locomotion/mtfastbackward.kf", "fastbackward"),
                candidate("meshes/creatures/dog/locomotion/mtfastleft.kf", "fastleft"),
                candidate("meshes/creatures/dog/locomotion/mtfastright.kf", "fastright"),
            });
            std::set<std::string> groups;
            for (const CreatureAnimationFile& file : found)
                groups.insert(std::string(file.mGroup));
            EXPECT_EQ(found.size(), 11u);
            EXPECT_EQ(groups.size(), 11u);
        }
    }
}
