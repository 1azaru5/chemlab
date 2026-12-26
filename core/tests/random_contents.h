#pragma once

// Random aqueous Contents made of the real Substances, and the things that happen to them.

#include "real_data.h"

#include "chemlab/constants.h"
#include "chemlab/contents.h"
#include "chemlab/equilibrium.h"

#include <cmath>
#include <random>
#include <span>
#include <string>
#include <vector>

class RandomContents {
public:
    explicit RandomContents(unsigned long long seed) : random_(seed) {
        const chemlab::Database &database = real::database();
        for (std::size_t i = 1; i < database.substances().size(); ++i) {
            const auto index = static_cast<chemlab::SubstanceIndex>(i);
            const chemlab::Substance &substance = database.substance(index);
            switch (substance.form) {
            case chemlab::SubstanceForm::aqueous:
                (substance.charge > 0 ? cations_ : substance.charge < 0 ? anions_ : neutrals_)
                    .push_back(index);
                break;
            case chemlab::SubstanceForm::solid: solids_.push_back(index); break;
            case chemlab::SubstanceForm::liquid:
                if (substance.miscible_with_water) {
                    liquids_.push_back(index);
                }
                break;
            case chemlab::SubstanceForm::gas: break;
            }
        }
        // Stock acids and bases as they are sold, in mol per kg of water.
        const auto stock = [&](const char *cation, const char *anion, double molality) {
            stocks_.push_back({real::index_of(cation), real::index_of(anion), molality});
        };
        stock("H+(aq)", "Cl-(aq)", 16.0);   // 37 % by mass
        stock("H+(aq)", "NO3-(aq)", 37.0);  // 70 %
        stock("Na+(aq)", "OH-(aq)", 25.0);  // 50 %
        stock("K+(aq)", "OH-(aq)", 14.6);   // 45 %
        stock("NH4+(aq)", "OH-(aq)", 23.0); // 28 % ammonia
    }

    std::mt19937_64 &random() { return random_; }
    double between(double from, double to) {
        return std::uniform_real_distribution<double>(from, to)(random_);
    }
    // Every order of magnitude is equally likely.
    double any_size(double least, double most) {
        return std::exp(between(std::log(least), std::log(most)));
    }

    // One neutral thing a student could add.
    void add_something(chemlab::Contents &contents, double mol) {
        const chemlab::Database &database = real::database();
        const std::span<double> amounts = contents.amounts();
        // Half of what is added comes off the shelf, once /data has Reagents.
        if (!database.reagents().empty() && random_() % 2 == 0) {
            const chemlab::Reagent &reagent =
                database.reagents()[random_() % database.reagents().size()];
            if (reagent.form == chemlab::ReagentForm::solution) {
                for (const chemlab::DissolvedAmount &part : reagent.dissolved) {
                    amounts[part.substance] += mol * part.mol_per_L;
                }
                amounts[chemlab::water_index] += mol * 55.508;
            } else if (reagent.substance < database.solutes().first + database.solutes().count ||
                       reagent.form == chemlab::ReagentForm::solid) {
                amounts[reagent.substance] += mol;
            }
            return;
        }
        const unsigned kind = random_() % 10;
        if (kind < 4) { // a salt, an acid or a base
            const chemlab::SubstanceIndex cation = any_of(cations_);
            const chemlab::SubstanceIndex anion = any_of(anions_);
            amounts[cation] -= mol * database.substance(anion).charge;
            amounts[anion] += mol * database.substance(cation).charge;
        } else if (kind < 5) { // the same of a stock acid or base, with its water
            const Stock &stock = stocks_[random_() % stocks_.size()];
            amounts[stock.cation] += mol;
            amounts[stock.anion] += mol;
            amounts[chemlab::water_index] += mol * (55.508 / stock.molality);
        } else if (kind < 8) {
            amounts[any_of(solids_)] += mol;
        } else if (kind < 9) {
            amounts[any_of(neutrals_)] += mol;
        } else {
            amounts[any_of(liquids_)] += mol;
        }
    }

    // Anything from pure water to a crowd. `water_mol` may be tiny.
    chemlab::Contents any_contents() {
        chemlab::Contents contents(real::database(), any_temperature());
        const double water_mol = any_size(1e-6, 100.0);
        contents.amounts()[chemlab::water_index] = water_mol;
        const unsigned things = random_() % 7;
        for (unsigned i = 0; i < things; ++i) {
            add_something(contents, any_size(1e-14, 0.5 * water_mol + 1e-14));
        }
        return contents;
    }

    double any_temperature() { return chemlab::zero_celsius_K + between(0.0, 100.0); }

    // Something that happens to Contents that were at equilibrium before.
    void disturb(chemlab::Contents &contents, const chemlab::Contents &other) {
        const std::span<double> amounts = contents.amounts();
        const double water_mol = amounts[chemlab::water_index];
        const unsigned kind = random_() % 6;
        if (kind < 2) { // a drop or a flood of something
            add_something(contents, any_size(1e-14, 2.0 * water_mol + 1e-14));
        } else if (kind < 4) { // some of another Container poured in
            const double share = any_size(1e-6, 1.0);
            for (std::size_t i = 0; i < amounts.size(); ++i) {
                amounts[i] += share * other.amounts()[i];
            }
        } else if (kind < 5) {
            contents.set_temperature_K(any_temperature());
        } else { // evaporation, or dilution
            amounts[chemlab::water_index] *= any_size(1e-3, 1e3);
        }
    }

private:
    struct Stock {
        chemlab::SubstanceIndex cation, anion;
        double molality;
    };

    chemlab::SubstanceIndex any_of(const std::vector<chemlab::SubstanceIndex> &from) {
        return from[random_() % from.size()];
    }

    std::mt19937_64 random_;
    std::vector<chemlab::SubstanceIndex> cations_, anions_, neutrals_, solids_, liquids_;
    std::vector<Stock> stocks_;
};
