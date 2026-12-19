#include "ds/vector.hpp" // found because CMake adds src/ to the include path
#include <doctest/doctest.h> // no #define here; only test_main.cpp has it

#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <utility>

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

TEST_CASE("Vector: copy has the same size and elements") {
  Vector<int> a;
  for (int i = 0; i < 5; ++i) {
    a.push_back(i * 10);
  }

  const Vector<int> b(a);

  REQUIRE(b.size() == a.size());
  CHECK(b.capacity() >= b.size());
  for (std::size_t i = 0; i < a.size(); ++i) {
    CHECK(b.at(i) == a.at(i));
  }
}

TEST_CASE("Vector: copy-initialization with = uses the copy constructor") {
  Vector<int> a;
  a.push_back(1);
  a.push_back(2);

  Vector<int> b = a; // b is new, so this is construction, not assignment

  REQUIRE(b.size() == 2);
  CHECK(b.front() == 1);
  CHECK(b.back() == 2);
}

TEST_CASE("Vector: copy is independent of the original") {
  Vector<int> a;
  a.push_back(1);
  a.push_back(2);
  a.push_back(3);

  Vector<int> b(a);

  // A shallow copy would share one buffer, so these would be equal.
  CHECK(b.data() != a.data());

  SUBCASE("changing the copy leaves the original alone") {
    b.at(0) = 100;
    b.back() = 300;
    CHECK(a.at(0) == 1);
    CHECK(a.back() == 3);
  }
  SUBCASE("changing the original leaves the copy alone") {
    a.at(1) = 200;
    CHECK(b.at(1) == 2);
  }
  SUBCASE("growing the copy leaves the original's size alone") {
    for (int i = 0; i < 10; ++i) {
      b.push_back(i);
    }
    CHECK(a.size() == 3);
    CHECK(b.size() == 13);
  }
}

TEST_CASE("Vector: copy deep-copies std::string elements") {
  // Long strings live on the heap (no small-string optimization), so a
  // shallow copy would make AddressSanitizer report a double free or a
  // use-after-free.
  const std::string long_a(100, 'a');
  const std::string long_b(100, 'b');

  Vector<std::string> a;
  a.push_back(long_a);
  a.push_back(long_b);

  {
    Vector<std::string> b(a);
    REQUIRE(b.size() == 2);
    CHECK(b.at(0) == long_a);
    CHECK(b.at(1) == long_b);

    b.at(0) += "changed";
    CHECK(a.at(0) == long_a);
  } // b is destroyed here; a must still be usable afterwards

  CHECK(a.at(0) == long_a);
  CHECK(a.at(1) == long_b);
}

TEST_CASE("Vector: copying an empty vector gives an empty vector") {
  const Vector<int> a;

  Vector<int> b(a);

  CHECK(b.empty());
  CHECK(b.size() == 0);

  // The copy must still work normally afterwards.
  b.push_back(42);
  REQUIRE(b.size() == 1);
  CHECK(b.front() == 42);
  CHECK(a.empty());
}

TEST_CASE("Vector: copy constructor cleans up if an element copy throws") {
  ThrowOnCopy::live = 0;
  ThrowOnCopy::copies_left = 1000; // plenty: let setup copies succeed

  {
    Vector<ThrowOnCopy> a;
    for (int i = 0; i < 5; ++i) {
      a.push_back(ThrowOnCopy(i));
    }
    REQUIRE(ThrowOnCopy::live == 5);

    // The first two element copies succeed, then the third throws.
    ThrowOnCopy::copies_left = 2;
    CHECK_THROWS_AS(Vector<ThrowOnCopy>{a}, std::runtime_error);

    // The two elements that were copied before the throw must have been
    // destroyed again, so only a's five are alive.
    CHECK(ThrowOnCopy::live == 5);

    // The original is untouched.
    REQUIRE(a.size() == 5);
    for (std::size_t i = 0; i < a.size(); ++i) {
      CHECK(a.at(i).id == static_cast<int>(i));
    }
  }

  CHECK(ThrowOnCopy::live == 0);
}

// Moved-from vectors are read on purpose below: our move constructor promises
// to leave the source empty and usable, and these tests check that promise.
// NOLINTBEGIN(bugprone-use-after-move,clang-analyzer-cplusplus.Move)

TEST_CASE("Vector: move constructor is noexcept") {
  // grow() relies on this to move inner vectors instead of copying them.
  static_assert(std::is_nothrow_move_constructible_v<Vector<int>>);
  static_assert(std::is_nothrow_move_constructible_v<Vector<std::string>>);
}

TEST_CASE("Vector: move takes over the source's buffer") {
  Vector<std::string> a;
  for (int i = 0; i < 5; ++i) {
    a.push_back(std::string(100, static_cast<char>('a' + i)));
  }
  const std::string *old_data = a.data();
  const std::size_t old_capacity = a.capacity();

  Vector<std::string> b(std::move(a));

  CHECK(b.data() == old_data); // same buffer, not a copy of it
  CHECK(b.capacity() == old_capacity);
  REQUIRE(b.size() == 5);
  CHECK(b.front() == std::string(100, 'a'));
  CHECK(b.back() == std::string(100, 'e'));
}

TEST_CASE("Vector: move leaves the source empty but usable") {
  Vector<int> a;
  a.push_back(1);
  a.push_back(2);

  Vector<int> b(std::move(a));

  CHECK(a.empty());
  CHECK(a.size() == 0);
  CHECK(a.capacity() == 0);
  CHECK(a.data() == nullptr);

  // The source can be filled again without affecting the new vector.
  a.push_back(42);
  REQUIRE(a.size() == 1);
  CHECK(a.front() == 42);
  REQUIRE(b.size() == 2);
  CHECK(b.front() == 1);
  CHECK(b.back() == 2);
}

TEST_CASE("Vector: moved-to vector outlives the source") {
  // If the source still owned the buffer, destroying it would free the
  // strings, and reading them afterwards would be a use-after-free.
  const auto make = [] {
    Vector<std::string> source;
    source.push_back(std::string(100, 'x'));
    Vector<std::string> moved(std::move(source));
    return moved;
  };

  Vector<std::string> v = make();

  REQUIRE(v.size() == 1);
  CHECK(v.front() == std::string(100, 'x'));
}

TEST_CASE("Vector: moving an empty vector gives an empty vector") {
  Vector<int> a;

  Vector<int> b(std::move(a));

  CHECK(a.empty());
  CHECK(b.empty());
  CHECK(b.capacity() == 0);

  b.push_back(7);
  REQUIRE(b.size() == 1);
  CHECK(b.front() == 7);
}

TEST_CASE("Vector: move doesn't copy, create or destroy any element") {
  ThrowOnCopy::live = 0;
  ThrowOnCopy::copies_left = 1000; // plenty: let setup copies succeed

  {
    Vector<ThrowOnCopy> a;
    for (int i = 0; i < 5; ++i) {
      a.push_back(ThrowOnCopy(i));
    }
    REQUIRE(ThrowOnCopy::live == 5);

    // Any element copy would now throw, and escaping a noexcept function
    // would terminate the whole test program.
    ThrowOnCopy::copies_left = 0;
    Vector<ThrowOnCopy> b(std::move(a));

    CHECK(ThrowOnCopy::copies_left == 0); // no copy was even attempted
    CHECK(ThrowOnCopy::live == 5);
    REQUIRE(b.size() == 5);
    CHECK(b.back().id == 4);
  }

  // Each element was destroyed exactly once, by b.
  CHECK(ThrowOnCopy::live == 0);
}

TEST_CASE("Vector: grow moves inner vectors instead of copying them") {
  Vector<int> inner;
  inner.push_back(1);
  inner.push_back(2);

  Vector<Vector<int>> outer;
  outer.push_back(inner);
  REQUIRE(outer.capacity() == 1); // full, so the next push_back must grow
  const int *inner_data = outer.front().data();

  outer.push_back(inner);

  CHECK(outer.front().data() == inner_data); // a copy would have a new buffer
  REQUIRE(outer.front().size() == 2);
  CHECK(outer.front().back() == 2);
}

// NOLINTEND(bugprone-use-after-move,clang-analyzer-cplusplus.Move)

TEST_CASE("Vector: copy assignment replaces the target's contents") {
  Vector<int> a;
  a.push_back(1);
  a.push_back(2);
  a.push_back(3);

  SUBCASE("into a smaller vector") {
    Vector<int> b;
    b.push_back(99);

    b = a;

    REQUIRE(b.size() == 3);
    CHECK(b.at(0) == 1);
    CHECK(b.at(1) == 2);
    CHECK(b.at(2) == 3);
  }
  SUBCASE("into a bigger vector") {
    Vector<int> b;
    for (int i = 0; i < 10; ++i) {
      b.push_back(i + 100);
    }

    b = a;

    REQUIRE(b.size() == 3);
    CHECK(b.front() == 1);
    CHECK(b.back() == 3);
  }
  SUBCASE("into an empty vector") {
    Vector<int> b;

    b = a;

    REQUIRE(b.size() == 3);
    CHECK(b.back() == 3);
  }
  SUBCASE("from an empty vector") {
    const Vector<int> empty;

    a = empty;

    CHECK(a.empty());
    a.push_back(7); // still usable afterwards
    REQUIRE(a.size() == 1);
    CHECK(a.front() == 7);
  }
}

TEST_CASE("Vector: copy assignment makes an independent copy") {
  Vector<int> a;
  a.push_back(1);
  a.push_back(2);
  Vector<int> b;
  b.push_back(50);

  b = a;

  // A shallow copy would share one buffer, so these would be equal.
  CHECK(b.data() != a.data());

  b.at(0) = 100;
  a.at(1) = 200;
  CHECK(a.at(0) == 1);
  CHECK(b.at(1) == 2);
}

TEST_CASE("Vector: self-assignment leaves the vector unchanged") {
  Vector<std::string> a;
  a.push_back(std::string(100, 'x'));
  a.push_back(std::string(100, 'y'));

  // Assigning through a reference avoids a compiler warning about
  // writing `a = a` directly, but it is the same self-assignment.
  const Vector<std::string> &same = a;
  a = same;

  REQUIRE(a.size() == 2);
  CHECK(a.at(0) == std::string(100, 'x'));
  CHECK(a.at(1) == std::string(100, 'y'));
}

TEST_CASE("Vector: copy assignment returns *this, so it can be chained") {
  Vector<int> a;
  a.push_back(4);
  a.push_back(5);
  Vector<int> b;
  Vector<int> c;

  const Vector<int> &result = (b = a);
  CHECK(&result == &b);

  c = b = a; // assigns right to left: b = a first, then c = b
  REQUIRE(c.size() == 2);
  CHECK(c.front() == 4);
  CHECK(c.back() == 5);
}

TEST_CASE("Vector: copy assignment deep-copies std::string elements") {
  // Long strings live on the heap, so a shallow copy, or forgetting to destroy
  // the target's old strings, shows up as an AddressSanitizer error or a leak.
  const std::string long_a(100, 'a');
  const std::string long_old(100, 'o');

  Vector<std::string> a;
  a.push_back(long_a);

  {
    Vector<std::string> b;
    b.push_back(long_old);
    b.push_back(long_old);

    b = a;

    REQUIRE(b.size() == 1);
    CHECK(b.at(0) == long_a);
    b.at(0) += "changed";
    CHECK(a.at(0) == long_a);
  } // b is destroyed here; a must still be usable afterwards

  CHECK(a.at(0) == long_a);
}

TEST_CASE("Vector: copy assignment leaves the target unchanged if a copy "
          "throws") {
  ThrowOnCopy::live = 0;
  ThrowOnCopy::copies_left = 1000; // plenty: let setup copies succeed

  {
    Vector<ThrowOnCopy> source;
    for (int i = 0; i < 5; ++i) {
      source.push_back(ThrowOnCopy(i));
    }
    Vector<ThrowOnCopy> target;
    target.push_back(ThrowOnCopy(100));
    target.push_back(ThrowOnCopy(101));
    REQUIRE(ThrowOnCopy::live == 7);

    // The first two element copies succeed, then the third throws.
    ThrowOnCopy::copies_left = 2;
    CHECK_THROWS_AS(target = source, std::runtime_error);

    // The two partial copies were destroyed again: only the original 7 live.
    CHECK(ThrowOnCopy::live == 7);

    // Strong guarantee: the target still has exactly its old contents.
    REQUIRE(target.size() == 2);
    CHECK(target.at(0).id == 100);
    CHECK(target.at(1).id == 101);

    // And the source is untouched.
    REQUIRE(source.size() == 5);
    CHECK(source.back().id == 4);
  }

  CHECK(ThrowOnCopy::live == 0);
}
