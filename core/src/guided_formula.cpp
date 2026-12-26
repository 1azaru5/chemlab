#include "guided_formula.h"

#include <cctype>
#include <charconv>

namespace chemlab {

namespace {

using Kind = Formula::Kind;

class Parser {
public:
    explicit Parser(std::string_view text) : text_(text) { next(); }

    Formula whole() {
        Formula formula = either();
        if (error_.empty() && !token_.empty()) {
            fail();
        }
        return formula;
    }
    const std::string &error() const { return error_; }

private:
    static constexpr int deepest = 50;

    void fail() {
        if (error_.empty()) {
            error_ = "the formula \"" + std::string(text_) + "\" is not clear at \"" +
                     std::string(token_) + '"';
        }
        token_ = {};
        at_ = text_.size();
    }
    void next() {
        while (at_ < text_.size() && std::isspace(static_cast<unsigned char>(text_[at_]))) {
            ++at_;
        }
        const std::size_t start = at_;
        const auto is_word = [&](std::size_t i) {
            return i < text_.size() &&
                   (std::isalnum(static_cast<unsigned char>(text_[i])) || text_[i] == '_');
        };
        if (at_ >= text_.size()) {
        } else if (text_[at_] == '\'') {
            at_ = text_.find('\'', at_ + 1);
            at_ = at_ == std::string_view::npos ? text_.size() : at_ + 1;
        } else if (std::isdigit(static_cast<unsigned char>(text_[at_]))) {
            while (is_word(at_) || (at_ < text_.size() && text_[at_] == '.') ||
                   (at_ < text_.size() && text_[at_] == '-' && text_[at_ - 1] == 'e')) {
                ++at_;
            }
        } else if (is_word(at_)) {
            while (is_word(at_)) {
                ++at_;
            }
        } else {
            ++at_;
            if (at_ < text_.size() && text_[at_] == '=') {
                ++at_;
            }
        }
        token_ = text_.substr(start, at_ - start);
    }
    bool take(std::string_view token) {
        if (token_ != token) {
            return false;
        }
        next();
        return true;
    }
    static Formula join(Kind kind, Formula left, Formula right) {
        Formula formula;
        formula.kind = kind;
        formula.parts.push_back(std::move(left));
        formula.parts.push_back(std::move(right));
        return formula;
    }

    Formula either() {
        Formula left = both();
        while (take("or")) {
            left = join(Kind::either, std::move(left), both());
        }
        return left;
    }
    Formula both() {
        Formula left = compared();
        while (take("and")) {
            left = join(Kind::both, std::move(left), compared());
        }
        return left;
    }
    Formula compared() {
        if (take("not")) {
            Formula formula;
            formula.kind = Kind::invert;
            formula.parts.push_back(compared());
            return formula;
        }
        Formula left = sum();
        for (const auto &[sign, kind] :
             {std::pair{"<=", Kind::less_equal}, {">=", Kind::greater_equal},
              {"<", Kind::less}, {">", Kind::greater}}) {
            if (take(sign)) {
                return join(kind, std::move(left), sum());
            }
        }
        return left;
    }
    Formula sum() {
        Formula left = product();
        for (;;) {
            if (take("+")) {
                left = join(Kind::add, std::move(left), product());
            } else if (take("-")) {
                left = join(Kind::subtract, std::move(left), product());
            } else {
                return left;
            }
        }
    }
    Formula product() {
        Formula left = single();
        for (;;) {
            if (take("*")) {
                left = join(Kind::multiply, std::move(left), single());
            } else if (take("/")) {
                left = join(Kind::divide, std::move(left), single());
            } else {
                return left;
            }
        }
    }
    Formula single() {
        Formula formula;
        if (token_.empty() || ++depth_ > deepest) {
            fail();
            return formula;
        }
        if (take("-")) {
            formula.kind = Kind::negate;
            formula.parts.push_back(single());
        } else if (take("(")) {
            formula = either();
            if (!take(")")) {
                fail();
            }
        } else if (token_.front() == '\'') {
            formula.kind = Kind::text;
            if (token_.size() < 2 || token_.back() != '\'') {
                fail();
            } else {
                formula.text = token_.substr(1, token_.size() - 2);
                next();
            }
        } else if (std::isdigit(static_cast<unsigned char>(token_.front()))) {
            const auto [end, code] = std::from_chars(
                token_.data(), token_.data() + token_.size(), formula.number);
            if (code != std::errc() || end != token_.data() + token_.size()) {
                fail();
            } else {
                next();
            }
        } else if (std::isalpha(static_cast<unsigned char>(token_.front())) && token_ != "and" &&
                   token_ != "or") {
            formula.kind = Kind::name;
            formula.text = token_;
            next();
            if (take("(")) {
                formula.kind = Kind::call;
                if (!take(")")) {
                    do {
                        formula.parts.push_back(either());
                    } while (take(","));
                    if (!take(")")) {
                        fail();
                    }
                }
            }
        } else {
            fail();
        }
        --depth_;
        return formula;
    }

    std::string_view text_;
    std::size_t at_ = 0;
    std::string_view token_;
    std::string error_;
    int depth_ = 0;
};

} // namespace

Formula Formula::parse(std::string_view text, std::string &error) {
    Parser parser(text);
    Formula formula = parser.whole();
    if (!parser.error().empty()) {
        error = parser.error();
    }
    return formula;
}

double evaluate(const Formula &formula, const FormulaWorld &world) {
    const auto part = [&](std::size_t i) { return evaluate(formula.parts[i], world); };
    const auto truth = [](bool is) { return is ? 1.0 : 0.0; };
    switch (formula.kind) {
    case Kind::number: return formula.number;
    case Kind::text: return 0.0;
    case Kind::name: {
        const Formula *value = world.value(formula.text);
        return value != nullptr ? evaluate(*value, world) : 0.0;
    }
    case Kind::call: {
        std::vector<FormulaArgument> arguments;
        for (const Formula &one : formula.parts) {
            // A name can be both, such as an answer that is called like a value.
            const bool is_name = one.kind == Kind::text || one.kind == Kind::name;
            arguments.push_back({evaluate(one, world), is_name ? one.text : std::string()});
        }
        return world.call(formula.text, arguments);
    }
    case Kind::add: return part(0) + part(1);
    case Kind::subtract: return part(0) - part(1);
    case Kind::multiply: return part(0) * part(1);
    case Kind::divide: return part(0) / part(1);
    case Kind::negate: return -part(0);
    case Kind::less: return truth(part(0) < part(1));
    case Kind::less_equal: return truth(part(0) <= part(1));
    case Kind::greater: return truth(part(0) > part(1));
    case Kind::greater_equal: return truth(part(0) >= part(1));
    case Kind::both: return truth(part(0) != 0.0 && part(1) != 0.0);
    case Kind::either: return truth(part(0) != 0.0 || part(1) != 0.0);
    case Kind::invert: return truth(part(0) == 0.0);
    }
    return 0.0;
}

} // namespace chemlab
