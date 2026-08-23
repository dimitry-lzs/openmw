#ifndef COMPILER_FALLOUTFILEPARSER_H_INCLUDED
#define COMPILER_FALLOUTFILEPARSER_H_INCLUDED

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <components/interpreter/program.hpp>

#include "locals.hpp"
#include "parser.hpp"
#include "scriptparser.hpp"

namespace Compiler
{
    /// The `begin` blocks a Fallout 3/New Vegas script can carry. Ordered by how
    /// often the base game uses them (OnTriggerEnter 706, GameMode 663,
    /// OnActivate 526, ...); the tail is included so an unknown block type means
    /// a script the engine has not been taught about rather than a typo.
    enum class FalloutBlockType
    {
        GameMode,
        MenuMode,
        OnActivate,
        OnAdd,
        OnCombatEnd,
        OnDeath,
        OnDrop,
        OnEquip,
        OnHit,
        OnHitWith,
        OnLoad,
        OnMagicEffectHit,
        OnPackageChange,
        OnPackageDone,
        OnPackageEnd,
        OnPackageStart,
        OnReset,
        OnSell,
        OnStartCombat,
        OnTrigger,
        OnTriggerEnter,
        OnTriggerLeave,
        OnUnequip,
        SayToDone,
        ScriptEffectFinish,
        ScriptEffectStart,
        ScriptEffectUpdate,
    };

    /// \return the block type \a name stands for, or nullopt when no block type
    /// has that name. Case-insensitive: the game's own sources vary.
    std::optional<FalloutBlockType> parseFalloutBlockType(std::string_view name);

    std::string_view getFalloutBlockTypeName(FalloutBlockType type);

    struct FalloutBlock
    {
        FalloutBlockType mType;
        /// The word after the block type, kept as written: an actor or object
        /// the block filters on (`begin OnTriggerEnter player`), or a menu
        /// number (`begin MenuMode 1013`). Empty when the block takes none.
        std::string mParameter;
        Interpreter::Program mProgram;
    };

    struct FalloutScript
    {
        /// The name from the `scn` header.
        std::string mName;
        Locals mLocals;
        std::vector<FalloutBlock> mBlocks;
    };

    /// Parses a whole Fallout 3/New Vegas script: the `scn` header, the locals
    /// it declares, and one program per `begin ... end` block.
    class FalloutFileParser : public Parser
    {
        enum State
        {
            HeaderState, // before `scn`
            NameState, // after `scn`, waiting for the script name
            BodyState, // between blocks: declarations and `begin`
            BlockTypeState, // after `begin`, waiting for the block type
            BlockParameterState, // after the block type, up to the newline
        };

        FalloutScript mScript;
        State mState;
        FalloutBlockType mBlockType;
        std::string mBlockParameter;

        /// \return did \a name start a declaration (and was it consumed)?
        bool parseDeclaration(const std::string& name, const TokenLoc& loc, Scanner& scanner);

        void parseBlockBody(Scanner& scanner);

    public:
        FalloutFileParser(ErrorHandler& errorHandler, Context& context);

        const FalloutScript& getScript() const { return mScript; }

        bool parseName(const std::string& name, const TokenLoc& loc, Scanner& scanner) override;
        bool parseKeyword(int keyword, const TokenLoc& loc, Scanner& scanner) override;
        bool parseSpecial(int code, const TokenLoc& loc, Scanner& scanner) override;
        bool parseInt(int value, const TokenLoc& loc, Scanner& scanner) override;
        void parseEOF(Scanner& scanner) override;

        void reset() override;
    };
}

#endif
