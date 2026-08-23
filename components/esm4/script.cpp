#include "script.hpp"

#include <algorithm>

#include <components/debug/debuglog.hpp>
#include <components/esm/defs.hpp>

#include "reader.hpp"

namespace ESM4
{
    ScriptVariableType ScriptDefinition::getVariableType(const ScriptLocalVariableData& variable) const
    {
        if (variable.flags & 0x01)
            return ScriptVariableType::Integer;
        // A float and a reference are both stored with the flag clear; the SCRV
        // list is what separates them. Checked against FalloutNV.esm: for every
        // one of the 499 scripts that ship an SCRV, its indices are exactly the
        // locals the source declares as `ref`.
        if (std::find(localRefVarIndex.begin(), localRefVarIndex.end(), variable.index) != localRefVarIndex.end())
            return ScriptVariableType::Reference;
        return ScriptVariableType::Float;
    }

    bool isScriptSubRecord(std::uint32_t typeId)
    {
        switch (typeId)
        {
            case ESM::fourCC("SCHR"):
            case ESM::fourCC("SCDA"):
            case ESM::fourCC("SCTX"):
            case ESM::fourCC("SLSD"):
            case ESM::fourCC("SCVR"):
            case ESM::fourCC("SCRV"):
            case ESM::fourCC("SCRO"):
                return true;
            default:
                return false;
        }
    }

    bool ScriptDefinition::loadSubRecord(Reader& reader, std::uint32_t typeId)
    {
        if (!isScriptSubRecord(typeId))
            return false;

        const std::uint32_t dataSize = reader.subRecordHeader().dataSize;

        switch (typeId)
        {
            case ESM::fourCC("SCHR"):
            {
                // Always 20 bytes in the shipped games. Reading a short one with
                // Reader::get would run into the next subrecord and desync the
                // stream, so a truncated header is dropped instead.
                if (dataSize != sizeof(ScriptHeader))
                {
                    Log(Debug::Warning) << "ESM4 script header is " << dataSize << " bytes, expected "
                                        << sizeof(ScriptHeader) << "; ignoring it";
                    reader.skipSubRecordData();
                    return true;
                }
                reader.get(scriptHeader);
                return true;
            }
            case ESM::fourCC("SCDA"):
            {
                compiledScript.resize(dataSize);
                if (dataSize != 0)
                    reader.get(compiledScript.data(), dataSize);
                return true;
            }
            case ESM::fourCC("SCTX"):
            {
                reader.getString(scriptSource);
                return true;
            }
            case ESM::fourCC("SLSD"):
            {
                // 24 bytes throughout the shipped games: the index, twelve zero
                // bytes, the flag, and seven the GECK never initialised.
                constexpr std::uint32_t declarationSize = 24;
                if (dataSize != declarationSize)
                {
                    Log(Debug::Warning) << "ESM4 script variable declaration is " << dataSize << " bytes, expected "
                                        << declarationSize << "; ignoring it";
                    reader.skipSubRecordData();
                    return true;
                }

                ScriptLocalVariableData variable;
                reader.get(variable.index);
                reader.skipSubRecordData(12);
                reader.get(variable.flags);
                reader.skipSubRecordData(7);
                localVarData.push_back(std::move(variable));
                return true;
            }
            case ESM::fourCC("SCVR"):
            {
                // A name belongs to the declaration right before it, and each
                // declaration is named exactly once. A name arriving when the
                // last declaration already has one belongs to a declaration
                // that was dropped for being malformed.
                if (localVarData.empty() || !localVarData.back().variableName.empty())
                {
                    Log(Debug::Warning) << "ESM4 script variable name with no declaration before it; ignoring it";
                    reader.skipSubRecordData();
                    return true;
                }

                reader.getZString(localVarData.back().variableName);

                // Ten base-game scripts repeat a local they already declared,
                // eleven times in total (VMS30Script's rAssaultGuy3 among them;
                // VMSTopsPerformancesSCRIPT does it twice). None of the DLCs does
                // it. Every one of those repeats is an exact copy -- same index,
                // same flag, same name -- so keeping it would only put the same
                // variable in the symbol table twice.
                const ScriptLocalVariableData& latest = localVarData.back();
                const auto duplicate = std::find_if(localVarData.begin(), localVarData.end() - 1,
                    [&latest](const ScriptLocalVariableData& other) { return other.index == latest.index; });
                if (duplicate != localVarData.end() - 1)
                {
                    Log(Debug::Verbose) << "ESM4 script declares local " << latest.index << " (" << latest.variableName
                                        << ") twice; keeping the first";
                    localVarData.pop_back();
                }
                return true;
            }
            case ESM::fourCC("SCRV"):
            {
                std::uint32_t index;
                reader.get(index);
                localRefVarIndex.push_back(index);
                return true;
            }
            case ESM::fourCC("SCRO"):
            {
                ESM::FormId reference;
                reader.getFormId(reference);
                references.push_back(reference);
                return true;
            }
            default:
                return false;
        }
    }
}
