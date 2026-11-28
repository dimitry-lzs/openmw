#ifndef OPENMW_COMPONENTS_FALLOUTFACTION_REPUTATION_H
#define OPENMW_COMPONENTS_FALLOUTFACTION_REPUTATION_H

#include <array>

/// Fame and infamy with one FNV reputation (REPU), with the game's arithmetic.
namespace FalloutFaction
{
    /// The game settings the arithmetic reads, with the defaults the game's
    /// executable gives them (FalloutNV.esm overrides none of them).
    struct ReputationSettings
    {
        /// fReputationThresholdOne, Two, Three: the share of the maximum at
        /// which each of the three levels starts.
        std::array<float, 3> mThresholds{ 0.15f, 0.5f, 1.f };
        /// fReputationBumpVeryMinor, Minor, Average, Major, VeryMajor: what
        /// AddReputation and RemoveReputation move by, for sizes 1 to 5.
        std::array<float, 5> mBumps{ 1.f, 2.f, 4.f, 7.f, 12.f };
    };

    /// The second argument of the reputation functions: 1 fame, anything
    /// else infamy (scripts only pass 0 or 1; conditions are not checked).
    enum class Side
    {
        Infamy = 0,
        Fame = 1,
    };

    Side toSide(int value);

    /// What a change did, for the notification and the log.
    struct ReputationChange
    {
        bool mApplied = false;
        float mBefore = 0.f;
        float mAfter = 0.f;
        int mLevelBefore = 0;
        int mLevelAfter = 0;

        bool levelChanged() const { return mLevelBefore != mLevelAfter; }
    };

    class Reputation
    {
    public:
        explicit Reputation(float maximum = 0.f)
            : mMaximum(maximum)
        {
        }

        float getMaximum() const { return mMaximum; }
        /// GetReputation.
        float getValue(Side side) const { return side == Side::Fame ? mFame : mInfamy; }
        /// GetReputationPct: the value over the maximum. The game divides by a
        /// maximum of 0 too; here that answers 0.
        float getFraction(Side side) const;
        /// 0 to 3: how many of the thresholds the fraction has reached.
        int getLevel(Side side, const ReputationSettings& settings) const;
        /// GetReputationThreshold: the game's 0-6 code for the fame and infamy
        /// levels together, read three ways (\a mode 0 both, 1 fame-led,
        /// 2 infamy-led). 1 when both levels are 0, whatever the mode.
        int getThreshold(int mode, const ReputationSettings& settings) const;

        /// AddReputation: a bump of size 1 to 5, at most the maximum. Other
        /// sizes do nothing.
        ReputationChange addBump(Side side, int size, const ReputationSettings& settings);
        /// RemoveReputation: a bump of size 1 to 5, at least 0.
        ReputationChange removeBump(Side side, int size, const ReputationSettings& settings);
        /// AddReputationExact: at most the maximum (nothing stops it below 0).
        ReputationChange addExact(Side side, float amount, const ReputationSettings& settings);
        /// RemoveReputationExact: at least 0 (nothing stops it above the maximum).
        ReputationChange removeExact(Side side, float amount, const ReputationSettings& settings);
        /// SetReputation: the value as given, unclamped.
        ReputationChange set(Side side, float value, const ReputationSettings& settings);

    private:
        float& value(Side side) { return side == Side::Fame ? mFame : mInfamy; }
        template <class Apply>
        ReputationChange change(Side side, const ReputationSettings& settings, Apply apply);

        float mMaximum = 0.f;
        float mFame = 0.f;
        float mInfamy = 0.f;
    };

    /// The threshold code for given fame and infamy levels (each 0 to 3).
    int thresholdCode(int mode, int fameLevel, int infamyLevel);
}

#endif
