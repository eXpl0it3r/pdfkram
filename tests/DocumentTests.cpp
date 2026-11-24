#include <catch2/catch_test_macros.hpp>

#include "TestPdf.hpp"

#include "core/Document.hpp"

import std;

using pdfkram::Document;
using pdfkram::PageRef;

namespace
{

std::vector<int> indices(const Document& document)
{
    std::vector<int> result;
    for (const PageRef& page : document.pages())
    {
        result.push_back(page.index);
    }
    return result;
}

} // namespace

TEST_CASE("Adding files appends their pages", "[document]")
{
    const pdfkram::test::TestPdf first(2);
    const pdfkram::test::TestPdf second(3);

    Document document;
    CHECK(document.add_file(first.path()) == 0);
    CHECK(document.add_file(second.path()) == 1);
    REQUIRE(document.pages().size() == 5);
    CHECK(document.pages()[1] == PageRef{.source = 0, .index = 1});
    CHECK(document.pages()[2] == PageRef{.source = 1, .index = 0});
    CHECK_THROWS(document.add_file("does-not-exist.pdf"));
}

TEST_CASE("Moving pages", "[document]")
{
    const pdfkram::test::TestPdf file(5);
    Document                     document;
    document.add_file(file.path());

    SECTION("To the front")
    {
        document.move_pages({3, 4}, 0);
        CHECK(indices(document) == std::vector{3, 4, 0, 1, 2});
    }
    SECTION("To the end")
    {
        document.move_pages({0, 2}, 5);
        CHECK(indices(document) == std::vector{1, 3, 4, 0, 2});
    }
    SECTION("Into the middle")
    {
        document.move_pages({4, 0}, 2);
        CHECK(indices(document) == std::vector{1, 0, 4, 2, 3});
    }
}

TEST_CASE("Removing and rotating pages", "[document]")
{
    const pdfkram::test::TestPdf file(4);
    Document                     document;
    document.add_file(file.path());

    document.remove_pages({3, 1, 1});
    CHECK(indices(document) == std::vector{0, 2});

    document.rotate_pages({1}, 90);
    document.rotate_pages({1}, -180);
    CHECK(document.pages()[0].rotation == 0);
    CHECK(document.pages()[1].rotation == 270);
    // Named twice, it still turns once
    document.rotate_pages({0, 0}, 90);
    CHECK(document.pages()[0].rotation == 90);
    CHECK_THROWS_AS(document.rotate_pages({0}, 45), std::invalid_argument);
}
