#include "doctest.h"

#include "chemlab/version.h"

#include <string>

TEST_CASE("the library reports its version") {
    CHECK(std::string(chemlab::version()) == "0.1.0");
}
