#ifndef INTERPRETER_MATHOPCODES_H_INCLUDED
#define INTERPRETER_MATHOPCODES_H_INCLUDED

#include <cmath>
#include <stdexcept>

#include "opcodes.hpp"
#include "runtime.hpp"

namespace Interpreter
{
    template <typename T>
    class OpAddInt : public Opcode0
    {
    public:
        void execute(Runtime& runtime) override
        {
            T result = getData<T>(runtime[1]) + getData<T>(runtime[0]);

            runtime.pop();

            getData<T>(runtime[0]) = result;
        }
    };

    template <typename T>
    class OpSubInt : public Opcode0
    {
    public:
        void execute(Runtime& runtime) override
        {
            T result = getData<T>(runtime[1]) - getData<T>(runtime[0]);

            runtime.pop();

            getData<T>(runtime[0]) = result;
        }
    };

    template <typename T>
    class OpMulInt : public Opcode0
    {
    public:
        void execute(Runtime& runtime) override
        {
            T result = getData<T>(runtime[1]) * getData<T>(runtime[0]);

            runtime.pop();

            getData<T>(runtime[0]) = result;
        }
    };

    template <typename T>
    class OpDivInt : public Opcode0
    {
    public:
        void execute(Runtime& runtime) override
        {
            T left = getData<T>(runtime[0]);

            if (left == 0)
                throw std::runtime_error("division by zero");

            T result = getData<T>(runtime[1]) / left;

            runtime.pop();

            getData<T>(runtime[0]) = result;
        }
    };

    /// Fallout's `%`, which the Morrowind language does not have. Integer
    /// remainder; a zero divisor yields 0 rather than trapping, as division by
    /// zero does elsewhere in the interpreter.
    class OpModInt : public Opcode0
    {
    public:
        void execute(Runtime& runtime) override
        {
            const Type_Integer left = runtime[1].mInteger;
            const Type_Integer right = runtime[0].mInteger;

            runtime.pop();

            runtime[0].mInteger = right == 0 ? 0 : left % right;
        }
    };

    /// Fallout's `&&` and `||`. Both sides are always evaluated, as they are
    /// in the game's own compiled scripts, and the result is 0 or 1.
    template <typename C>
    class OpLogical : public Opcode0
    {
    public:
        void execute(Runtime& runtime) override
        {
            const int result = C()(runtime[1].mInteger != 0, runtime[0].mInteger != 0) ? 1 : 0;

            runtime.pop();

            runtime[0].mInteger = result;
        }
    };

    struct LogicalAnd
    {
        bool operator()(bool a, bool b) const { return a && b; }
    };

    struct LogicalOr
    {
        bool operator()(bool a, bool b) const { return a || b; }
    };

    template <typename T, typename C>
    class OpCompare : public Opcode0
    {
    public:
        void execute(Runtime& runtime) override
        {
            int result = C()(getData<T>(runtime[1]), getData<T>(runtime[0]));

            runtime.pop();

            runtime[0].mInteger = result;
        }
    };
}

#endif
