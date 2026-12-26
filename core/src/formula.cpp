#include "formula.h"

#include <cctype>
#include <charconv>

namespace chemlab::detail {

namespace {

using Atoms = std::map<std::string, double>;

bool is(int (*kind)(int), char c) { return kind(static_cast<unsigned char>(c)) != 0; }

class FormulaReader {
public:
    explicit FormulaReader(std::string_view text) : rest_(text) {}

    // Parts joined by ':' as in CuSO4:5H2O, then an optional charge.
    std::optional<Atoms> read() {
        Atoms total;
        do {
            const double times = number();
            const std::optional<Atoms> part = group();
            if (!part) {
                return std::nullopt;
            }
            add(total, *part, times);
        } while (take(':'));
        if (take('+') || take('-')) {
            number();
        }
        return rest_.empty() ? std::optional(total) : std::nullopt;
    }

private:
    bool take(char wanted) {
        if (rest_.empty() || rest_.front() != wanted) {
            return false;
        }
        rest_.remove_prefix(1);
        return true;
    }

    // 1 when there is no number here.
    double number() {
        double value = 1.0;
        if (!rest_.empty() && is(std::isdigit, rest_.front())) {
            const char *begin = rest_.data();
            const auto result =
                std::from_chars(begin, begin + rest_.size(), value, std::chars_format::fixed);
            rest_.remove_prefix(static_cast<std::size_t>(result.ptr - begin));
        }
        return value;
    }

    // One or more symbols and bracketed groups, each with its count.
    std::optional<Atoms> group() {
        Atoms total;
        while (!rest_.empty()) {
            if (take('(')) {
                const std::optional<Atoms> inside = group();
                if (!inside || !take(')')) {
                    return std::nullopt;
                }
                add(total, *inside, number());
            } else if (is(std::isupper, rest_.front())) {
                std::size_t length = 1;
                while (length < rest_.size() && is(std::islower, rest_[length])) {
                    ++length;
                }
                const std::string symbol(rest_.substr(0, length));
                rest_.remove_prefix(length);
                total[symbol] += number();
            } else {
                break;
            }
        }
        return total.empty() ? std::nullopt : std::optional(total);
    }

    static void add(Atoms &total, const Atoms &part, double times) {
        for (const auto &[symbol, count] : part) {
            total[symbol] += times * count;
        }
    }

    std::string_view rest_;
};

} // namespace

std::optional<std::map<std::string, double>> atoms_in(std::string_view formula) {
    // No real formula is this long, and endless brackets would use up the stack.
    constexpr std::size_t longest = 200;
    return formula.size() > longest ? std::nullopt : FormulaReader(formula).read();
}

} // namespace chemlab::detail
