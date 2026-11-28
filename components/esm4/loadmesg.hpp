#ifndef OPENMW_COMPONENTS_ESM4_LOADMESG_H
#define OPENMW_COMPONENTS_ESM4_LOADMESG_H

#include <cstdint>
#include <string>
#include <vector>

#include <components/esm/defs.hpp>
#include <components/esm/formid.hpp>

#include "condition.hpp"

namespace ESM4
{
    class Reader;

    /// One choice of a message box: its label (ITXT) and the conditions
    /// (CTDA) that decide whether the player is offered it.
    struct MessageButton
    {
        std::string mText;
        std::vector<Condition> mConditions;
    };

    /// MESG: a line the game puts on the screen, either as a message box
    /// (with buttons) or as a corner notification shown for a while.
    struct Message
    {
        /// DNAM bits.
        static constexpr std::uint32_t sFlagMessageBox = 0x1;
        static constexpr std::uint32_t sFlagAutoDisplay = 0x2;

        ESM::FormId mId; // from the header
        std::uint32_t mFlags = 0; // from the header

        std::string mEditorId;
        /// FULL: the title above a message box's text.
        std::string mFullName;
        /// DESC: the text, with printf conversions where ShowMessage's
        /// variables go and `&name;` aliases the interface replaces.
        std::string mDescription;
        /// INAM: a menu icon (MICN), or none.
        ESM::FormId mIcon;
        /// QNAM: the owner quest, or none.
        ESM::FormId mQuest;
        /// DNAM. A record without one is a message box, as the game's own
        /// default for a new message is.
        std::uint32_t mMessageFlags = sFlagMessageBox;
        /// TNAM: seconds a notification stays up. Defaults to 2.
        std::uint32_t mDisplayTime = 2;
        std::vector<MessageButton> mButtons;

        bool isMessageBox() const { return mMessageFlags & sFlagMessageBox; }
        bool isAutoDisplay() const { return mMessageFlags & sFlagAutoDisplay; }

        void load(Reader& reader);

        static constexpr ESM::RecNameInts sRecordId = ESM::RecNameInts::REC_MESG4;
    };
}

#endif
