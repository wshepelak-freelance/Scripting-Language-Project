#include <doctest/doctest.h>   // no #define here; only test_main.cpp has it
#include "ds/vector.hpp"       // found because CMake adds src/ to the include path

#include <cstdint>
#include <string>

using lang::ds::Vector;

TEST_CASE("Vector: default-constructed is empty") {
    Vector<int> v;

    CHECK(v.empty());
    CHECK(v.size() == 0);
    CHECK(v.capacity() == 0);
}

TEST_CASE("Vector: default with size") {
    Vector<int> v(50);

    CHECK_FALSE(v.empty());
    CHECK(v.size() == 50);
    CHECK(v.capacity() == 100);
    

}

TEST_CASE("Vector: front and back") {
    Vector<int> v(3);   // {0, 0, 0}
    v.front() = 1;
    v.back()  = 9;
    CHECK(v.front() == 1);
    CHECK(v.back()  == 9);
    CHECK(v.size()  == 3);   // writing through the references didn't change size
}

// grow() is private, so these tests drive it through push_back.

TEST_CASE("Vector: grow doubles capacity starting from 1") {
    Vector<int> v;

    v.push_back(10);                 // 0 -> 1
    CHECK(v.capacity() == 1);

    v.push_back(20);                 // 1 -> 2
    CHECK(v.capacity() == 2);

    v.push_back(30);                 // 2 -> 4
    CHECK(v.capacity() == 4);

    v.push_back(40);                 // fits, no grow
    CHECK(v.capacity() == 4);

    v.push_back(50);                 // 4 -> 8
    CHECK(v.capacity() == 8);
    CHECK(v.size() == 5);
}

TEST_CASE("Vector: grow keeps existing elements in order") {
    Vector<int> v;
    for (int i = 0; i < 100; ++i) {
        v.push_back(i);
    }

    REQUIRE(v.size() == 100);
    CHECK(v.capacity() >= 100);
    for (int i = 0; i < 100; ++i) {
        CHECK(v.data()[i] == i);     // switch to v[i] once operator[] exists
    }
}

TEST_CASE("Vector: grow moves non-trivial types safely") {
    // std::string owns heap memory, so assigning into raw memory instead of
    // placement-new would crash or show up as an AddressSanitizer error here.
    Vector<std::string> v;
    for (int i = 0; i < 100; ++i) {
        v.push_back("item " + std::to_string(i));
    }

    REQUIRE(v.size() == 100);
    CHECK(v.front() == "item 0");
    CHECK(v.back()  == "item 99");
    CHECK(v.data()[50] == "item 50");
}

struct alignas(64) Wide {
    int x = 0;
};

TEST_CASE("Vector: over-aligned types are correctly aligned") {
    static_assert(alignof(Wide) > __STDCPP_DEFAULT_NEW_ALIGNMENT__,
                  "Wide must be over-aligned for this test to mean anything");

    Vector<Wide> v;
    for (int i = 0; i < 10; ++i) {
        v.push_back(Wide{i});
    }

    auto addr = reinterpret_cast<std::uintptr_t>(v.data());
    CHECK(addr % alignof(Wide) == 0);
    CHECK(v.size() == 10);
    CHECK(v.front().x == 0);
    CHECK(v.back().x == 9);
}

TEST_CASE("Vector: count constructor works for over-aligned types") {
    Vector<Wide> v(3);

    auto addr = reinterpret_cast<std::uintptr_t>(v.data());
    CHECK(addr % alignof(Wide) == 0);
    CHECK(v.size() == 3);
}
