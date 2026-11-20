#include <catch2/catch_test_macros.hpp>

#include "core/PageRanges.hpp"

import std;

using pdfkram::parse_page_groups;
using pdfkram::parse_page_ranges;
using Pages = std::vector<std::size_t>;

TEST_CASE("Page ranges", "[ranges]")
{
    CHECK(parse_page_ranges("1", 5) == Pages{0});
    CHECK(parse_page_ranges("1-3,5", 5) == Pages{0, 1, 2, 4});
    CHECK(parse_page_ranges("4-", 5) == Pages{3, 4});
    CHECK(parse_page_ranges("-2", 5) == Pages{0, 1});
    CHECK(parse_page_ranges("z", 5) == Pages{4});
    CHECK(parse_page_ranges("3-1", 5) == Pages{2, 1, 0});
    CHECK(parse_page_ranges(" 2 , 1 ", 5) == Pages{1, 0});
    CHECK(parse_page_ranges("1,1", 5) == Pages{0, 0});
}

TEST_CASE("Malformed page ranges", "[ranges]")
{
    CHECK_THROWS_AS(parse_page_ranges("", 5), std::invalid_argument);
    CHECK_THROWS_AS(parse_page_ranges("0", 5), std::invalid_argument);
    CHECK_THROWS_AS(parse_page_ranges("6", 5), std::invalid_argument);
    CHECK_THROWS_AS(parse_page_ranges("1,,2", 5), std::invalid_argument);
    CHECK_THROWS_AS(parse_page_ranges("a-b", 5), std::invalid_argument);
}

TEST_CASE("Page ranges of a document without pages", "[ranges]")
{
    CHECK_THROWS_AS(parse_page_ranges("z", 0), std::invalid_argument);
    CHECK_THROWS_AS(parse_page_ranges("-", 0), std::invalid_argument);
    CHECK_THROWS_AS(parse_page_groups("1-", 0), std::invalid_argument);
}

TEST_CASE("Page groups", "[ranges]")
{
    const auto groups = parse_page_groups("1-2,3,4-", 5);
    REQUIRE(groups.size() == 3);
    CHECK(groups[0] == Pages{0, 1});
    CHECK(groups[1] == Pages{2});
    CHECK(groups[2] == Pages{3, 4});
}
