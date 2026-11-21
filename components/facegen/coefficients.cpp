#include "coefficients.hpp"

#include <algorithm>

namespace FaceGen
{
    std::vector<float> combineCoefficients(std::span<const float> race, std::span<const float> npc)
    {
        std::vector<float> combined(std::max(race.size(), npc.size()), 0.f);
        for (std::size_t i = 0; i < race.size(); ++i)
            combined[i] += race[i];
        for (std::size_t i = 0; i < npc.size(); ++i)
            combined[i] += npc[i];
        return combined;
    }

    std::vector<float> combineTextureCoefficients(std::span<const float> race, std::span<const float> npc)
    {
        std::vector<float> combined = combineCoefficients(race, npc);
        if (combined.size() > sTextureModeCount)
            combined.resize(sTextureModeCount);
        return combined;
    }
}
