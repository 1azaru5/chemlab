#include "doctest.h"

#include "guided_formula.h"

#include "real_data.h"

#include "chemlab/lab.h"

#include <cmath>

using namespace chemlab;

namespace {

struct World : FormulaWorld {
    Formula three;
    World() { three.number = 3.0; }
    double call(const std::string &function,
                std::span<const FormulaArgument> arguments) const override {
        if (function == "length") {
            return static_cast<double>(arguments[0].text.size());
        }
        double sum = 0.0;
        for (const FormulaArgument &one : arguments) {
            sum += one.number;
        }
        return sum;
    }
    const Formula *value(const std::string &name) const override {
        return name == "three" ? &three : nullptr;
    }
};

double result(std::string_view text) {
    std::string error;
    const Formula formula = Formula::parse(text, error);
    CHECK_MESSAGE(error.empty(), error);
    return evaluate(formula, World());
}
std::string error_in(std::string_view text) {
    std::string error;
    Formula::parse(text, error);
    return error;
}

} // namespace

TEST_CASE("formulas") {
    CHECK(result("1 + 2 * 3") == 7.0);
    CHECK(result("(1 + 2) * 3") == 9.0);
    CHECK(result("8 - 2 - 1") == 5.0);
    CHECK(result("8 / 2 / 2") == 2.0);
    CHECK(result("-three * -2") == 6.0);
    CHECK(result("1.5e-3 * 1000") == doctest::Approx(1.5));
    CHECK(result("sum(1, three, 2 + 2)") == 8.0);
    CHECK(result("length('H+(aq)') + length(khp)") == 9.0);
    CHECK(result("sum()") == 0.0);
    CHECK(result("1 < 2 and not 3 <= 2 or 0 > 1") == 1.0);
    CHECK(result("not 1 >= 1") == 0.0);
    CHECK(std::isinf(result("1 / 0")));
    for (const char *bad : {"", "1 +", "(1", "1)", "1 2", "sum(1", "sum(1,)", "'open", "* 3", "$",
                            "1..2", "and", "1 < 2 < 3", "3x"}) {
        CHECK_MESSAGE(!error_in(bad).empty(), bad);
    }
    CHECK_FALSE(error_in(std::string(5000, '(')).empty()); // and does not crash
    CHECK_FALSE(error_in(std::string(5000, '-') + "1").empty());
}

TEST_CASE("a Guided Experiment with mistakes in it is refused, and says where") {
    std::vector<DataFile> files = real::files();
    const auto broken = [&](const std::string &from, const std::string &to) {
        std::vector<DataFile> changed = files;
        for (DataFile &file : changed) {
            if (file.name == "experiments/titration.json") {
                const std::size_t at = file.text.find(from);
                REQUIRE(at != std::string::npos);
                file.text.replace(at, from.size(), to);
            }
        }
        Lab lab;
        const std::string error = lab.load_data(changed);
        CHECK_MESSAGE(error.find("experiments/titration.json") != std::string::npos, error);
        CHECK_FALSE(lab.start_session({}).ok);
        return error;
    };
    CHECK(broken("wearing(goggles)", "wearing(hat)").find("'hat'") != std::string::npos);
    CHECK(broken("received(flask, khp)", "received(pot, khp)").find("'pot'") != std::string::npos);
    CHECK(broken("received(flask, khp)", "taken(flask, khp)").find("taken") != std::string::npos);
    CHECK(broken("\"overshoot\"", "\"overshot\"").find("overshoot") != std::string::npos);
    CHECK(broken("\"points\": 10", "\"points\": 11").find("101") != std::string::npos);
    CHECK_FALSE(broken("{", "").empty());
}
