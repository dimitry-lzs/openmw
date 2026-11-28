#include <components/esm4/loadmesg.hpp>
#include <components/esm4/loadnote.hpp>
#include <components/esm4/reader.hpp>
#include <components/esm4/readerutils.hpp>
#include <components/files/openfile.hpp>

#include <gtest/gtest.h>

#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

namespace ESM4
{
    namespace
    {
        // Shapes as FalloutNV.esm has them (workspace
        // tools/fnv-messages-census.py): EDID DESC [FULL] INAM [DNAM] [TNAM],
        // then ITXT with its CTDAs after it, per button.
        struct Sub
        {
            std::string mType;
            std::string mData;
        };

        template <class T>
        std::string bytes(T value)
        {
            return std::string(reinterpret_cast<const char*>(&value), sizeof(T));
        }

        std::string zstring(const std::string& value)
        {
            return value + std::string(1, '\0');
        }

        std::string condition(std::uint16_t function, float comparison = 1.f, std::uint32_t runOn = 0)
        {
            std::string out;
            out.push_back(static_cast<char>(0x00)); // equal, no flags
            out.append(3, '\0');
            out += bytes(comparison);
            out += bytes(static_cast<std::uint16_t>(function));
            out.append(2, '\0');
            out += bytes(std::uint32_t(0x0010f1a3));
            out += bytes(std::uint32_t(0));
            out += bytes(runOn);
            out += bytes(std::uint32_t(0));
            return out; // 28 bytes
        }

        std::string makeEsm(const char* type, const std::vector<Sub>& subs)
        {
            std::string out;
            auto append = [&out](const std::string& data) { out += data; };
            auto recordHeader = [&](const char* name, std::uint32_t size) {
                append(std::string(name, 4));
                append(bytes(size));
                append(bytes(std::uint32_t(0))); // flags
                append(bytes(std::uint32_t(0x0010f1a2))); // FormId
                append(bytes(std::uint32_t(0))); // revision
                append(bytes(std::uint16_t(15))); // version
                append(bytes(std::uint16_t(0)));
            };
            auto subRecord = [&](const std::string& name, const std::string& data) {
                append(name);
                append(bytes(static_cast<std::uint16_t>(data.size())));
                append(data);
            };

            struct
            {
                float mVersion = 1.34f;
                std::int32_t mRecords = 1;
                std::uint32_t mNextObjectId = 0;
            } hedr;
            recordHeader("TES4", 6 + sizeof(hedr));
            subRecord("HEDR", bytes(hedr));

            std::uint32_t size = 0;
            for (const Sub& sub : subs)
                size += 6 + static_cast<std::uint32_t>(sub.mData.size());
            recordHeader(type, size);
            for (const Sub& sub : subs)
                subRecord(sub.mType, sub.mData);
            return out;
        }

        template <class Record>
        Record load(const char* type, RecordTypes expected, const std::vector<Sub>& subs)
        {
            Reader reader(
                std::make_unique<std::istringstream>(makeEsm(type, subs)), "test.esm", nullptr, nullptr, false);
            EXPECT_TRUE(reader.getRecordHeader());
            EXPECT_EQ(reader.hdr().record.typeId, expected);
            reader.getRecordData();
            Record record;
            record.load(reader);
            return record;
        }

        Message loadMessage(const std::vector<Sub>& subs)
        {
            return load<Message>("MESG", REC_MESG, subs);
        }

        Note loadNote(const std::vector<Sub>& subs)
        {
            return load<Note>("NOTE", REC_NOTE, subs);
        }

        TEST(Esm4MessageTest, aMessageBoxWithConditionedButtons)
        {
            // VCG01ChooseSexMessage's shape, with a condition on the second
            // button and two on the third.
            const Message message = loadMessage({
                { "EDID", zstring("TestMessage") },
                { "DESC", zstring("Rank %.0f") },
                { "FULL", zstring("Choose") },
                { "INAM", bytes(std::uint32_t(0)) },
                { "DNAM", bytes(std::uint32_t(1)) },
                { "ITXT", zstring("Mister") },
                { "ITXT", zstring("Ma'am") },
                { "CTDA", condition(14, 25.f) },
                { "ITXT", zstring("&Leave") },
                { "CTDA", condition(79) },
                { "CTDA", condition(382, 1.f, 2) },
            });
            EXPECT_EQ(message.mEditorId, "TestMessage");
            EXPECT_EQ(message.mDescription, "Rank %.0f");
            EXPECT_EQ(message.mFullName, "Choose");
            EXPECT_TRUE(message.isMessageBox());
            EXPECT_FALSE(message.isAutoDisplay());
            EXPECT_FALSE(message.mIcon.isSet());
            ASSERT_EQ(message.mButtons.size(), 3u);
            EXPECT_EQ(message.mButtons[0].mText, "Mister");
            EXPECT_TRUE(message.mButtons[0].mConditions.empty());
            EXPECT_EQ(message.mButtons[1].mText, "Ma'am");
            ASSERT_EQ(message.mButtons[1].mConditions.size(), 1u);
            EXPECT_EQ(message.mButtons[1].mConditions[0].mFunction, 14);
            EXPECT_FLOAT_EQ(message.mButtons[1].mConditions[0].mValue, 25.f);
            ASSERT_EQ(message.mButtons[2].mConditions.size(), 2u);
            EXPECT_EQ(message.mButtons[2].mConditions[1].mFunction, 382);
            EXPECT_EQ(message.mButtons[2].mConditions[1].mRunOn, 2u);
        }

        TEST(Esm4MessageTest, aNotificationWithItsDisplayTime)
        {
            const Message message = loadMessage({
                { "EDID", zstring("CGTutorialJump") },
                { "DESC", zstring("To jump, &sUActnJump;.") },
                { "FULL", zstring("Jumping") },
                { "INAM", bytes(std::uint32_t(0)) },
                { "DNAM", bytes(std::uint32_t(0)) },
                { "TNAM", bytes(std::uint32_t(10)) },
            });
            EXPECT_FALSE(message.isMessageBox());
            EXPECT_EQ(message.mDisplayTime, 10u);
            EXPECT_TRUE(message.mButtons.empty());
        }

        TEST(Esm4MessageTest, withoutDnamOrTnamTheGameDefaultsHold)
        {
            // The 19 tutorial messages with NAM0-NAM9 carry no DNAM.
            std::vector<Sub> subs = { { "EDID", zstring("HelpThing") }, { "DESC", zstring("Help") },
                { "INAM", bytes(std::uint32_t(0)) } };
            for (char i = '0'; i <= '9'; ++i)
                subs.push_back({ std::string("NAM") + i, std::string(1, '\0') });
            const Message message = loadMessage(subs);
            EXPECT_TRUE(message.isMessageBox());
            EXPECT_EQ(message.mDisplayTime, 2u);
            EXPECT_EQ(message.mDescription, "Help");
        }

        TEST(Esm4MessageTest, anIconIsAFormId)
        {
            const Message message = loadMessage({
                { "EDID", zstring("WithIcon") },
                { "DESC", zstring("x") },
                { "INAM", bytes(std::uint32_t(0x00060c28)) },
            });
            EXPECT_EQ(message.mIcon.toUint32(), 0x00060c28u);
        }

        TEST(Esm4MessageTest, truncatedSubrecordsAreSkippedInStep)
        {
            const Message message = loadMessage({
                { "EDID", zstring("Short") },
                { "INAM", std::string(2, '\x01') },
                { "DNAM", std::string(1, '\x02') },
                { "TNAM", std::string(3, '\x05') },
                { "DESC", zstring("still read") },
                { "ITXT", zstring("Button") },
                { "CTDA", std::string(12, '\0') },
            });
            EXPECT_FALSE(message.mIcon.isSet());
            EXPECT_TRUE(message.isMessageBox());
            EXPECT_EQ(message.mDisplayTime, 2u);
            EXPECT_EQ(message.mDescription, "still read");
            ASSERT_EQ(message.mButtons.size(), 1u);
            EXPECT_TRUE(message.mButtons[0].mConditions.empty());
        }

        TEST(Esm4MessageTest, aConditionBeforeAnyButtonBelongsToNone)
        {
            const Message message = loadMessage({
                { "EDID", zstring("Orphan") },
                { "CTDA", condition(14) },
                { "ITXT", zstring("Only") },
            });
            ASSERT_EQ(message.mButtons.size(), 1u);
            EXPECT_TRUE(message.mButtons[0].mConditions.empty());
        }

        TEST(Esm4MessageTest, anEmptyRecord)
        {
            const Message message = loadMessage({});
            EXPECT_TRUE(message.mEditorId.empty());
            EXPECT_TRUE(message.mButtons.empty());
            EXPECT_TRUE(message.isMessageBox());
        }

        TEST(Esm4NoteTest, aTextNote)
        {
            const Note note = loadNote({
                { "EDID", zstring("GSSunnyNote") },
                { "FULL", zstring("Sunny's note") },
                { "DATA", std::string(1, '\x01') },
                { "ONAM", bytes(std::uint32_t(0x00104c1c)) },
                { "TNAM", zstring("Meet me at the well.") },
            });
            EXPECT_EQ(note.mType, Note::Type::Text);
            EXPECT_EQ(note.mText, "Meet me at the well.");
            ASSERT_EQ(note.mQuests.size(), 1u);
            EXPECT_EQ(note.mQuests[0].toUint32(), 0x00104c1cu);
        }

        TEST(Esm4NoteTest, aVoiceNoteHasASpeakerAndATopic)
        {
            const Note note = loadNote({
                { "EDID", zstring("Holotape") },
                { "DATA", std::string(1, '\x03') },
                { "TNAM", bytes(std::uint32_t(0x00123456)) },
                { "SNAM", bytes(std::uint32_t(0x00654321)) },
            });
            EXPECT_EQ(note.mType, Note::Type::Voice);
            EXPECT_EQ(note.mTopic.toUint32(), 0x00123456u);
            EXPECT_EQ(note.mSpeaker.toUint32(), 0x00654321u);
            EXPECT_TRUE(note.mText.empty());
            EXPECT_FALSE(note.mSound.isSet());
        }

        TEST(Esm4NoteTest, aSoundNoteAndAnImageNote)
        {
            const Note sound = loadNote({
                { "DATA", std::string(1, '\0') },
                { "SNAM", bytes(std::uint32_t(0x0000abcd)) },
            });
            EXPECT_EQ(sound.mType, Note::Type::Sound);
            EXPECT_EQ(sound.mSound.toUint32(), 0x0000abcdu);
            EXPECT_FALSE(sound.mSpeaker.isSet());

            const Note image = loadNote({
                { "DATA", std::string(1, '\x02') },
                { "XNAM", zstring("interface\\notes\\map.dds") },
                { "TNAM", zstring("not text") },
            });
            EXPECT_EQ(image.mType, Note::Type::Image);
            EXPECT_EQ(image.mImage, "interface\\notes\\map.dds");
            EXPECT_TRUE(image.mText.empty());
        }

        TEST(Esm4NoteTest, truncatedFormIdsAreSkipped)
        {
            const Note note = loadNote({
                { "DATA", std::string(1, '\x03') },
                { "TNAM", std::string(2, '\x07') },
                { "ONAM", std::string(3, '\x07') },
                { "SNAM", bytes(std::uint32_t(0x00000042)) },
            });
            EXPECT_FALSE(note.mTopic.isSet());
            EXPECT_TRUE(note.mQuests.empty());
            EXPECT_EQ(note.mSpeaker.toUint32(), 0x42u);
        }

        std::optional<std::filesystem::path> findEsm()
        {
            const char* dir = std::getenv("OPENFALLOUT_DATA_DIR");
            if (dir == nullptr)
                return std::nullopt;
            std::filesystem::path path = std::filesystem::path(dir) / "FalloutNV.esm";
            if (!std::filesystem::exists(path))
                return std::nullopt;
            return path;
        }

        // The counts are tools/fnv-messages-census.py's on FalloutNV.esm.
        TEST(Esm4MessageCorpusTest, shouldReadEveryMessageAndNote)
        {
            const auto path = findEsm();
            if (!path)
                GTEST_SKIP() << "OPENFALLOUT_DATA_DIR is not set to a directory holding FalloutNV.esm";

            std::vector<Message> messages;
            std::vector<Note> notes;
            Reader reader(Files::openBinaryInputFileStream(*path), *path, nullptr, nullptr);
            ReaderUtils::readAll(
                reader,
                [&](Reader& r) {
                    const auto type = r.hdr().record.typeId;
                    if (type == REC_MESG)
                    {
                        r.getRecordData();
                        messages.emplace_back().load(r);
                        return true;
                    }
                    if (type == REC_NOTE)
                    {
                        r.getRecordData();
                        notes.emplace_back().load(r);
                        return true;
                    }
                    return false;
                },
                [](Reader&) {});

            EXPECT_EQ(messages.size(), 1144u);
            std::size_t boxes = 0, withButtons = 0, buttons = 0, conditions = 0, timed = 0, withIcon = 0;
            for (const Message& message : messages)
            {
                boxes += message.isMessageBox();
                withButtons += !message.mButtons.empty();
                buttons += message.mButtons.size();
                for (const MessageButton& button : message.mButtons)
                    conditions += button.mConditions.size();
                timed += message.mDisplayTime != 2;
                withIcon += message.mIcon.isSet();
            }
            // DNAM 1 or 3 (836), plus the 19 without a DNAM.
            EXPECT_EQ(boxes, 855u);
            EXPECT_EQ(withButtons, 246u);
            // ITXT subrecords in the file (census).
            EXPECT_EQ(buttons, 612u);
            EXPECT_EQ(conditions, 259u);
            EXPECT_EQ(withIcon, 27u);
            // TNAM on 289, of which 94 say 2.
            EXPECT_EQ(timed, 195u);

            EXPECT_EQ(notes.size(), 894u);
            std::size_t text = 0, voice = 0, image = 0, sound = 0, withQuests = 0, withText = 0;
            for (const Note& note : notes)
            {
                text += note.mType == Note::Type::Text;
                voice += note.mType == Note::Type::Voice;
                image += note.mType == Note::Type::Image;
                sound += note.mType == Note::Type::Sound;
                withQuests += !note.mQuests.empty();
                withText += !note.mText.empty();
                if (note.mType == Note::Type::Voice)
                    EXPECT_TRUE(note.mTopic.isSet()) << note.mEditorId;
            }
            EXPECT_EQ(text, 853u);
            EXPECT_EQ(voice, 34u);
            EXPECT_EQ(image, 5u);
            EXPECT_EQ(sound, 2u);
            EXPECT_EQ(withQuests, 70u);
            EXPECT_GT(withText, 800u);
        }
    }
}
