#include <gtest/gtest.h>

#include <cstdint>
#include <string>

#include <components/esm/formid.hpp>
#include <components/esm4/loadscpt.hpp>

#include "apps/openmw/mwworld/store.hpp"

namespace
{
    ESM4::Script makeScript(std::uint32_t id, const std::string& editorId, const std::string& source)
    {
        ESM4::Script script;
        script.mId = ESM::FormId::fromUint32(id);
        script.mEditorId = editorId;
        script.mScript.scriptSource = source;
        return script;
    }

    TEST(Esm4ScriptStoreTest, shouldFindAScriptByFormId)
    {
        MWWorld::Store<ESM4::Script> store;
        // The saloon trigger and Doc Mitchell's house script, by their own FormIds
        store.insertStatic(makeScript(0x171b96, "GSSaloonTriggerScript", "scn GSSaloonTriggerScript\n"));
        store.insertStatic(makeScript(0x174774, "GSSaloonExitTriggerScript", "scn GSSaloonExitTriggerScript\n"));

        const ESM4::Script* script = store.search(ESM::RefId(ESM::FormId::fromUint32(0x171b96)));
        ASSERT_NE(script, nullptr);
        EXPECT_EQ(script->mEditorId, "GSSaloonTriggerScript");
    }

    TEST(Esm4ScriptStoreTest, shouldFindAScriptByEditorId)
    {
        MWWorld::Store<ESM4::Script> store;
        store.insertStatic(makeScript(0x171b96, "GSSaloonTriggerScript", "scn GSSaloonTriggerScript\n"));
        store.insertStatic(makeScript(0x174774, "GSSaloonExitTriggerScript", "scn GSSaloonExitTriggerScript\n"));

        const ESM4::Script* script = store.searchByEditorId("GSSaloonExitTriggerScript");
        ASSERT_NE(script, nullptr);
        EXPECT_EQ(script->mId, ESM::FormId::fromUint32(0x174774));
    }

    TEST(Esm4ScriptStoreTest, shouldFindAScriptWhateverTheCaseOfTheName)
    {
        MWWorld::Store<ESM4::Script> store;
        store.insertStatic(makeScript(0x171b96, "GSSaloonTriggerScript", "scn GSSaloonTriggerScript\n"));

        // Script source spells names however the author typed them
        EXPECT_NE(store.searchByEditorId("gssaloontriggerscript"), nullptr);
        EXPECT_NE(store.searchByEditorId("GSSALOONTRIGGERSCRIPT"), nullptr);
    }

    TEST(Esm4ScriptStoreTest, shouldReturnNullForAnUnknownName)
    {
        MWWorld::Store<ESM4::Script> store;
        store.insertStatic(makeScript(0x171b96, "GSSaloonTriggerScript", "scn GSSaloonTriggerScript\n"));

        EXPECT_EQ(store.searchByEditorId("NoSuchScript"), nullptr);
        EXPECT_EQ(store.searchByEditorId(""), nullptr);
    }

    TEST(Esm4ScriptStoreTest, shouldLetTheLastFileWinADuplicateName)
    {
        // Seven script names are shipped by both the base game and a DLC
        // (ChallengeHighXPScript among them); load order decides.
        MWWorld::Store<ESM4::Script> store;
        store.insertStatic(makeScript(0x001655c0, "ChallengeHighXPScript", "scn base\n"));
        store.insertStatic(makeScript(0x010052a1, "ChallengeHighXPScript", "scn dlc\n"));

        const ESM4::Script* script = store.searchByEditorId("ChallengeHighXPScript");
        ASSERT_NE(script, nullptr);
        EXPECT_EQ(script->mScript.scriptSource, "scn dlc\n");
        // both are still reachable by their own FormId
        EXPECT_NE(store.search(ESM::RefId(ESM::FormId::fromUint32(0x001655c0))), nullptr);
        EXPECT_NE(store.search(ESM::RefId(ESM::FormId::fromUint32(0x010052a1))), nullptr);
    }

    TEST(Esm4ScriptStoreTest, shouldIndexAScriptTheMomentItLoads)
    {
        // A later file overriding an earlier record must not lose the index
        MWWorld::Store<ESM4::Script> store;
        store.insertStatic(makeScript(0x171b96, "GSSaloonTriggerScript", "scn GSSaloonTriggerScript\n"));
        EXPECT_NE(store.searchByEditorId("GSSaloonTriggerScript"), nullptr);

        store.insertStatic(makeScript(0x174774, "GSSaloonExitTriggerScript", "scn GSSaloonExitTriggerScript\n"));
        EXPECT_NE(store.searchByEditorId("GSSaloonExitTriggerScript"), nullptr);
        EXPECT_NE(store.searchByEditorId("GSSaloonTriggerScript"), nullptr);
    }

    TEST(Esm4ScriptStoreTest, shouldKeepTheNameIndexWhenARecordIsOverridden)
    {
        // Same FormId loaded twice: a plugin overriding a base-game script
        MWWorld::Store<ESM4::Script> store;
        store.insertStatic(makeScript(0x171b96, "GSSaloonTriggerScript", "scn base\n"));
        store.insertStatic(makeScript(0x171b96, "GSSaloonTriggerScript", "scn override\n"));

        const ESM4::Script* script = store.searchByEditorId("GSSaloonTriggerScript");
        ASSERT_NE(script, nullptr);
        EXPECT_EQ(script->mScript.scriptSource, "scn override\n");
    }
}
