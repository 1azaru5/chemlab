#pragma once

// The small formulas in data/experiments, such as
//   received(flask, khp) / molar_mass('KC8H5O4(s)') > 0.001 and wearing(goggles)
// with + - * / ( ), < <= > >=, and, or, not. True is 1 and false is 0. A name stands for one of
// the `values` of the Guided Experiment, or for itself when a function asks for a name.

#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace chemlab {

struct Formula {
    enum class Kind : unsigned char {
        number, text, name, call, add, subtract, multiply, divide, negate,
        less, less_equal, greater, greater_equal, both, either, invert
    };
    Kind kind = Kind::number;
    double number = 0.0;
    std::string text; // of a text, name or call
    std::vector<Formula> parts;

    // Sets `error` when the text makes no sense.
    static Formula parse(std::string_view text, std::string &error);
};

struct FormulaArgument {
    double number = 0.0;
    std::string text; // a name or quoted text; empty for a number
};

// What the names and functions in a formula mean.
class FormulaWorld {
public:
    virtual ~FormulaWorld() = default;
    virtual double call(const std::string &function,
                        std::span<const FormulaArgument> arguments) const = 0;
    // Null when it is no value.
    virtual const Formula *value(const std::string &name) const = 0;
};

double evaluate(const Formula &formula, const FormulaWorld &world);

} // namespace chemlab
