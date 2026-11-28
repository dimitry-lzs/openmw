#include "falloutnotification.hpp"

#include <string>

#include "../mwbase/environment.hpp"
#include "../mwbase/scriptmanager.hpp"

#include "falloutmessages.hpp"
#include "falloutscripts.hpp"

namespace MWScript
{
    void showFalloutNotification(std::string_view text, std::string_view icon, float seconds)
    {
        MWBase::ScriptManager* scripts = MWBase::Environment::get().getScriptManager();
        if (scripts == nullptr)
            return;
        scripts->getFalloutScripts().getMessages().notify(
            { std::string(text), std::string(icon), std::string(), seconds });
    }
}
