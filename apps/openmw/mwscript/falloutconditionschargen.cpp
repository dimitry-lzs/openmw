#include "falloutconditionschargen.hpp"

#include "../mwbase/environment.hpp"
#include "../mwbase/scriptmanager.hpp"

#include "falloutchargen.hpp"
#include "falloutscripts.hpp"

namespace MWScript::ConditionChargen
{
    namespace
    {
        FalloutChargenRuntime& chargen()
        {
            return MWBase::Environment::get().getScriptManager()->getFalloutScripts().getChargen();
        }
    }

    ESM::RefId getPlayerRace()
    {
        return chargen().getPlayerRace();
    }

    int getPlayerSex()
    {
        return static_cast<int>(chargen().getPlayerSex());
    }
}
