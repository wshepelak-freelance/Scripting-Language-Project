#include "ds/vector.hpp" // found because CMake adds src/ to the include path
#include <doctest/doctest.h> // no #define here; only test_main.cpp has it

#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <type_traits>

using lang::ds::Vector;

TEST_CASE("Vector: default-constructed is empty") {
  const Vector<int> v;

  CHECK(v.empty());
  CHECK(v.size() == 0);
  CHECK(v.capacity() == 0);
}

TEST_CASE("Vector: default with size") {
  const Vector<int> v(50);

  CHECK_FALSE(v.empty());
  CHECK(v.size() == 50);
  CHECK(v.capacity() == 100);
}

TEST_CASE("Vector: front and back") {
  Vector<int> v(3); // {0, 0, 0}
  v.front() = 1;
  v.back() = 9;
  CHECK(v.front() == 1);
  CHECK(v.back() == 9);
  CHECK(v.size() == 3); // writing through the references didn't change size
}

// grow() is private, so these tests drive it through push_back.

TEST_CASE("Vector: grow doubles capacity starting from 1") {
  Vector<int> v;

  v.push_back(10); // 0 -> 1
  CHECK(v.capacity() == 1);

  v.push_back(20); // 1 -> 2
  CHECK(v.capacity() == 2);

  v.push_back(30); // 2 -> 4
  CHECK(v.capacity() == 4);

  v.push_back(40); // fits, no grow
  CHECK(v.capacity() == 4);

  v.push_back(50); // 4 -> 8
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
    CHECK(v.data()[i] == i); // switch to v[i] once operator[] exists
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
  CHECK(v.back() == "item 99");
  CHECK(v.data()[50] == "item 50");
}

namespace {

struct alignas(64) Wide {
  int x = 0;
};

} // namespace

TEST_CASE("Vector: over-aligned types are correctly aligned") {
  static_assert(alignof(Wide) > __STDCPP_DEFAULT_NEW_ALIGNMENT__,
                "Wide must be over-aligned for this test to mean anything");

  Vector<Wide> v;
  for (int i = 0; i < 10; ++i) {
    v.push_back(Wide{i});
  }

  // reinterpret_cast is needed to read the address as a number for the
  // alignment check.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
  auto addr = reinterpret_cast<std::uintptr_t>(v.data());
  CHECK(addr % alignof(Wide) == 0);
  CHECK(v.size() == 10);
  CHECK(v.front().x == 0);
  CHECK(v.back().x == 9);
}

TEST_CASE("Vector: count constructor works for over-aligned types") {
  Vector<Wide> v(3);

  // reinterpret_cast is needed to read the address as a number for the
  // alignment check.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
  auto addr = reinterpret_cast<std::uintptr_t>(v.data());
  CHECK(addr % alignof(Wide) == 0);
  CHECK(v.size() == 3);
}

namespace {

// Copying succeeds `copies_left` times, then throws once. After that it never
// throws again (copies_left goes negative), so cleanup code can't trip it.
// `live` counts constructed-but-not-destroyed objects, to catch any element
// grow() builds and then forgets to destroy.
struct ThrowOnCopy {
  static inline int copies_left = 0;
  static inline int live = 0;
  int id;

  explicit ThrowOnCopy(int id) : id(id) { ++live; }

  ThrowOnCopy(const ThrowOnCopy &o) : id(o.id) {
    if (copies_left-- == 0) {
      throw std::runtime_error("boom");
    }
    ++live; // only count objects that finished constructing
  }

  ~ThrowOnCopy() { --live; }

  // No usable move constructor, so grow()'s move_if_noexcept falls back to
  // the copy above. Assignment isn't needed by any test.
  ThrowOnCopy(ThrowOnCopy &&) = delete;
  ThrowOnCopy &operator=(const ThrowOnCopy &) = delete;
  ThrowOnCopy &operator=(ThrowOnCopy &&) = delete;
};

TEST_CASE("Vector: grow leaves the vector unchanged if a copy throws") {
  ThrowOnCopy::live = 0;
  ThrowOnCopy::copies_left = 1000; // plenty: let setup copies succeed

  {
    Vector<ThrowOnCopy> v;
    for (int i = 0; i < 4; ++i) {
      v.push_back(ThrowOnCopy(i));
    }
    REQUIRE(v.size() == 4);
    REQUIRE(v.capacity() == 4); // full, so the next push_back must grow
    REQUIRE(ThrowOnCopy::live == 4);

    // grow() will copy elements 0 and 1, then the copy of element 2 throws.
    ThrowOnCopy::copies_left = 2;
    CHECK_THROWS_AS(v.push_back(ThrowOnCopy(99)), std::runtime_error);

    // Strong guarantee: nothing about the vector changed.
    CHECK(v.size() == 4);
    CHECK(v.capacity() == 4);
    for (int i = 0; i < 4; ++i) {
      CHECK(v.data()[i].id == i);
    }

    // The two copies built in the new buffer were destroyed by the catch.
    CHECK(ThrowOnCopy::live == 4);

    // And the vector still works afterwards.
    ThrowOnCopy::copies_left = 1000;
    v.push_back(ThrowOnCopy(4));
    CHECK(v.size() == 5);
    CHECK(v.capacity() == 8);
    CHECK(v.back().id == 4);
  }

  // Everything was destroyed with the vector: no element leaked.
  CHECK(ThrowOnCopy::live == 0);
}

// A type whose move constructor can throw (it isn't noexcept). grow() must
// copy it instead of moving, so a failure can't leave originals moved-from.
struct ThrowingMove {
  static inline int moves = 0;
  int id;

  explicit ThrowingMove(int id) : id(id) {}
  ThrowingMove(const ThrowingMove &) = default;
  ~ThrowingMove() = default;
  // Assignment isn't needed by any test.
  ThrowingMove &operator=(const ThrowingMove &) = delete;
  ThrowingMove &operator=(ThrowingMove &&) = delete;
  // Deliberately not noexcept: the test needs a move that can throw.
  // NOLINTNEXTLINE(cppcoreguidelines-noexcept-move-operations,performance-noexcept-move-constructor)
  ThrowingMove(ThrowingMove &&o) : id(o.id) { // note: no noexcept
    ++moves;
    o.id = -1; // what a real move does: leave the source "emptied"
  }
};
} // namespace

TEST_CASE("Vector: grow copies instead of moving when move could throw") {
  static_assert(!std::is_nothrow_move_constructible_v<ThrowingMove>);
  ThrowingMove::moves = 0;

  Vector<ThrowingMove> v;
  for (int i = 0; i < 10; ++i) {
    v.push_back(ThrowingMove(i)); // triggers several grows
  }

  CHECK(ThrowingMove::moves == 0); // move_if_noexcept chose the copy every time
  for (int i = 0; i < 10; ++i) {
    CHECK(v.data()[i].id == i);
  }
}

TEST_CASE("Vector: at returns the element at a valid index") {
  Vector<int> v;
  v.push_back(10);
  v.push_back(20);
  v.push_back(30);

  CHECK(v.at(0) == 10);
  CHECK(v.at(1) == 20);
  CHECK(v.at(2) == 30); // last valid index is size() - 1
}

TEST_CASE("Vector: at returns a reference that can be assigned through") {
  Vector<int> v;
  v.push_back(1);
  v.push_back(2);

  v.at(1) = 99;
  CHECK(v.at(1) == 99);
  CHECK(v.back() == 99); // same element, seen through a different accessor
  CHECK(v.size() == 2);  // assigning didn't add anything
}

TEST_CASE("Vector: at throws out_of_range for an invalid index") {
  Vector<int> v;
  v.push_back(1);
  v.push_back(2);
  v.push_back(3);

  SUBCASE("one past the end") {
    CHECK_THROWS_AS(v.at(3), std::out_of_range); // at(size()) is invalid
  }
  SUBCASE("far past the end") {
    CHECK_THROWS_AS(v.at(1000), std::out_of_range);
  }
  SUBCASE("a negative index wraps to a huge unsigned value") {
    // -1 converts to the largest std::size_t, which must still be rejected.
    CHECK_THROWS_AS(v.at(static_cast<std::size_t>(-1)), std::out_of_range);
  }
  SUBCASE("capacity beyond size is still out of range") {
    v.push_back(4); // size 4, capacity 4
    v.push_back(5); // size 5, capacity 8: slots 5..7 are raw memory
    REQUIRE(v.capacity() > v.size());
    CHECK_THROWS_AS(v.at(v.size()), std::out_of_range);
  }
}

TEST_CASE("Vector: at on an empty vector throws") {
  Vector<int> v;
  CHECK_THROWS_AS(v.at(0), std::out_of_range);
}

// TODO: turn this test back on (change `#if 0` to `#if 1`, or delete the
// #if/#endif lines) once Vector has `const T &at(std::size_t) const`.
// While that overload is missing, this test doesn't compile and blocks every
// other test from building.
// NOLINTNEXTLINE(readability-avoid-unconditional-preprocessor-if)
#if 0
TEST_CASE("Vector: at works on a const vector") {
  Vector<int> v;
  v.push_back(7);
  v.push_back(8);
  const Vector<int> &cv = v; // needs the const overload of at()

  CHECK(cv.at(0) == 7);
  CHECK(cv.at(1) == 8);
  CHECK_THROWS_AS(cv.at(2), std::out_of_range);
}
#endif
