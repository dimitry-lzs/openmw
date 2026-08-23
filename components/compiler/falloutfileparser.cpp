#include "falloutfileparser.hpp"

#include <algorithm>
#include <array>

#include <components/misc/strings/algorithm.hpp>
#include <components/misc/strings/lower.hpp>

#include "declarationparser.hpp"
#include "errorhandler.hpp"
#include "scanner.hpp"
#include "skipparser.hpp"

namespace Compiler
{
    namespace
    {
        // Every block type the base game and its four add-ons use, by count
        // (tools/scptcensus.py). The list is closed: an unknown block type is a
        // script the engine has not been taught about, not a typo to ignore.
        constexpr std::array<std::pair<std::string_view, FalloutBlockType>, 34> sBlockTypes = {
            std::pair{ "gamemode", FalloutBlockType::GameMode },
            std::pair{ "menumode", FalloutBlockType::MenuMode },
            std::pair{ "onactivate", FalloutBlockType::OnActivate },
            std::pair{ "onactorequip", FalloutBlockType::OnActorEquip },
            std::pair{ "onadd", FalloutBlockType::OnAdd },
            std::pair{ "onclose", FalloutBlockType::OnClose },
            std::pair{ "oncombatend", FalloutBlockType::OnCombatEnd },
            std::pair{ "ondeath", FalloutBlockType::OnDeath },
            std::pair{ "ondestructionstagechange", FalloutBlockType::OnDestructionStageChange },
            std::pair{ "ondrop", FalloutBlockType::OnDrop },
            std::pair{ "onequip", FalloutBlockType::OnEquip },
            std::pair{ "onfire", FalloutBlockType::OnFire },
            std::pair{ "ongrab", FalloutBlockType::OnGrab },
            std::pair{ "onhit", FalloutBlockType::OnHit },
            std::pair{ "onhitwith", FalloutBlockType::OnHitWith },
            std::pair{ "onload", FalloutBlockType::OnLoad },
            std::pair{ "onmagiceffecthit", FalloutBlockType::OnMagicEffectHit },
            std::pair{ "onopen", FalloutBlockType::OnOpen },
            std::pair{ "onpackagechange", FalloutBlockType::OnPackageChange },
            std::pair{ "onpackagedone", FalloutBlockType::OnPackageDone },
            std::pair{ "onpackageend", FalloutBlockType::OnPackageEnd },
            std::pair{ "onpackagestart", FalloutBlockType::OnPackageStart },
            std::pair{ "onrelease", FalloutBlockType::OnRelease },
            std::pair{ "onreset", FalloutBlockType::OnReset },
            std::pair{ "onsell", FalloutBlockType::OnSell },
            std::pair{ "onstartcombat", FalloutBlockType::OnStartCombat },
            std::pair{ "ontrigger", FalloutBlockType::OnTrigger },
            std::pair{ "ontriggerenter", FalloutBlockType::OnTriggerEnter },
            std::pair{ "ontriggerleave", FalloutBlockType::OnTriggerLeave },
            std::pair{ "onunequip", FalloutBlockType::OnUnequip },
            std::pair{ "saytodone", FalloutBlockType::SayToDone },
            std::pair{ "scripteffectfinish", FalloutBlockType::ScriptEffectFinish },
            std::pair{ "scripteffectstart", FalloutBlockType::ScriptEffectStart },
            std::pair{ "scripteffectupdate", FalloutBlockType::ScriptEffectUpdate },
        };

        bool isHeaderKeyword(std::string_view name)
        {
            return Misc::StringUtils::ciEqual(name, "scn") || Misc::StringUtils::ciEqual(name, "scriptname");
        }
    }

    // Obscript's type words. `short` and `float` are Morrowind keywords the
    // scanner already knows; `int` and `ref` reach the parser as names.
    char getFalloutDeclarationType(std::string_view name)
    {
        if (Misc::StringUtils::ciEqual(name, "int") || Misc::StringUtils::ciEqual(name, "long"))
            return 'l';
        if (Misc::StringUtils::ciEqual(name, "short"))
            return 's';
        if (Misc::StringUtils::ciEqual(name, "float"))
            return 'f';
        if (Misc::StringUtils::ciEqual(name, "ref"))
            return 'r';
        return ' ';
    }

    std::optional<FalloutBlockType> parseFalloutBlockType(std::string_view name)
    {
        const std::string lowerCase = Misc::StringUtils::lowerCase(name);
        for (const auto& [blockName, type] : sBlockTypes)
            if (blockName == lowerCase)
                return type;
        return std::nullopt;
    }

    std::string_view getFalloutBlockTypeName(FalloutBlockType type)
    {
        for (const auto& [blockName, blockType] : sBlockTypes)
            if (blockType == type)
                return blockName;
        return "unknown";
    }

    FalloutFileParser::FalloutFileParser(ErrorHandler& errorHandler, Context& context)
        : Parser(errorHandler, context)
        , mState(HeaderState)
        , mBlockType(FalloutBlockType::GameMode)
        , mJustEndedBlock(false)
    {
    }

    bool FalloutFileParser::parseDeclaration(const std::string& name, const TokenLoc& loc, Scanner& scanner)
    {
        const char type = getFalloutDeclarationType(name);
        if (type == ' ')
            return false;

        DeclarationParser declaration(getErrorHandler(), getContext(), mScript.mLocals);
        declaration.startWithType(type);
        scanner.scan(declaration);
        return true;
    }

    void FalloutFileParser::parseBlockBody(Scanner& scanner)
    {
        // A parser of its own per block, rather than one reset between them:
        // ScriptParser::reset clears the Output, and the Output owns the
        // reference to this script's locals, so reusing one would wipe every
        // declaration the script made before its first block.
        ScriptParser blockParser(getErrorHandler(), getContext(), mScript.mLocals, true);
        scanner.scan(blockParser);

        FalloutBlock block;
        block.mType = mBlockType;
        block.mParameter = mBlockParameter;
        block.mProgram = blockParser.getProgram();
        mScript.mBlocks.push_back(std::move(block));

        mBlockParameter.clear();
        mState = BodyState;
        mJustEndedBlock = true;
    }

    bool FalloutFileParser::parseName(const std::string& name, const TokenLoc& loc, Scanner& scanner)
    {
        switch (mState)
        {
            case HeaderState:
                if (isHeaderKeyword(name))
                {
                    mState = NameState;
                    return true;
                }
                getErrorHandler().error("Script does not start with scn", loc);
                return false;

            case NameState:
                mScript.mName = name;
                mState = HeaderTailState;
                return true;

            case HeaderTailState:
                // `scn 188TradingPostBehavior Script` -- a stray word the GECK
                // accepted, and one script in the base game has one.
                getErrorHandler().warning("Stray text after the script name", loc);
                return true;

            case BodyState:
                if (parseDeclaration(name, loc, scanner))
                    return true;
                // `end OnAdd`: the block type repeated after end, the way
                // Morrowind repeats the script name.
                if (mJustEndedBlock && parseFalloutBlockType(name))
                    return true;
                getErrorHandler().error("Statement outside a begin block", loc);
                {
                    SkipParser skip(getErrorHandler(), getContext());
                    scanner.scan(skip);
                }
                return true;

            case BlockTypeState:
            {
                const std::optional<FalloutBlockType> type = parseFalloutBlockType(name);
                if (!type)
                {
                    getErrorHandler().error("Unknown block type " + name, loc);
                    return false;
                }
                mBlockType = *type;
                mState = BlockParameterState;
                return true;
            }

            case BlockParameterState:
                // `begin OnTriggerEnter player`, `begin OnHitWith WeapNVThatGun`
                mBlockParameter = name;
                return true;
        }

        return Parser::parseName(name, loc, scanner);
    }

    bool FalloutFileParser::parseKeyword(int keyword, const TokenLoc& loc, Scanner& scanner)
    {
        // A block type or a script name can collide with a function name, and
        // the scanner reports those as keywords. In those positions the literal
        // is what matters, exactly as Morrowind's FileParser treats script
        // names.
        if (mState == NameState || mState == HeaderTailState || mState == BlockTypeState
            || mState == BlockParameterState)
            return parseName(loc.mLiteral, loc, scanner);

        if (mState == BodyState && keyword == Scanner::K_begin)
        {
            mState = BlockTypeState;
            return true;
        }

        if (mState == BodyState
            && (keyword == Scanner::K_short || keyword == Scanner::K_long || keyword == Scanner::K_float))
        {
            DeclarationParser declaration(getErrorHandler(), getContext(), mScript.mLocals);
            if (declaration.parseKeyword(keyword, loc, scanner))
                scanner.scan(declaration);
            return true;
        }

        if (mState == HeaderState)
            return parseName(loc.mLiteral, loc, scanner);

        return Parser::parseKeyword(keyword, loc, scanner);
    }

    bool FalloutFileParser::parseInt(int value, const TokenLoc& loc, Scanner& scanner)
    {
        if (mState == BlockParameterState)
        {
            // `begin MenuMode 1013`
            mBlockParameter = loc.mLiteral;
            return true;
        }

        return Parser::parseInt(value, loc, scanner);
    }

    bool FalloutFileParser::parseSpecial(int code, const TokenLoc& loc, Scanner& scanner)
    {
        if (code == Scanner::S_newline)
        {
            const bool justEnded = mJustEndedBlock;
            mJustEndedBlock = false;
            (void)justEnded;

            switch (mState)
            {
                case BlockParameterState:
                    parseBlockBody(scanner);
                    return true;
                case BlockTypeState:
                    getErrorHandler().error("begin without a block type", loc);
                    return false;
                case HeaderTailState:
                    mState = BodyState;
                    return true;
                case NameState:
                    getErrorHandler().error("scn without a script name", loc);
                    return false;
                default:
                    return true;
            }
        }

        return Parser::parseSpecial(code, loc, scanner);
    }

    void FalloutFileParser::parseEOF(Scanner& scanner)
    {
        if (mState == HeaderState || mState == NameState || mState == BlockTypeState)
            Parser::parseEOF(scanner);
    }

    void FalloutFileParser::reset()
    {
        mScript = FalloutScript();
        mState = HeaderState;
        mBlockParameter.clear();
        mJustEndedBlock = false;
        Parser::reset();
    }
}
