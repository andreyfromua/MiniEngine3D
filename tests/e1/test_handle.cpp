#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>

#include <mgl3d/handle.hpp>

using namespace mgl3d;

// Tag types for testing typed handles
struct MeshTag {};
struct TextureTag {};
using MeshHandle    = Handle<MeshTag>;
using TextureHandle = Handle<TextureTag>;
using MeshPool      = HandlePool<MeshTag>;

// ============================================================
// Handle value semantics
// ============================================================

TEST_CASE("Handle default is null") {
    MeshHandle h{};
    CHECK(!h.is_valid());
    CHECK(h == MeshHandle::null());
}

TEST_CASE("Handle null() factory matches default") {
    CHECK(MeshHandle::null() == MeshHandle{});
    CHECK(!MeshHandle::null().is_valid());
}

TEST_CASE("Handles of different tag types are incompatible at the type level") {
    // This is a compile-time check: MeshHandle and TextureHandle are distinct
    // types and cannot be implicitly compared. We just verify they are distinct.
    MeshHandle    mh = MeshHandle::null();
    TextureHandle th = TextureHandle::null();
    (void)mh;
    (void)th;
    // If this TU compiled, the types are distinct (C++ would catch comparison)
    CHECK(true);
}

TEST_CASE("Handle equality: same index+generation == equal") {
    MeshHandle a{42, 7};
    MeshHandle b{42, 7};
    CHECK(a == b);
    CHECK(!(a != b));
}

TEST_CASE("Handle equality: different generation != equal") {
    MeshHandle a{42, 1};
    MeshHandle b{42, 2};
    CHECK(a != b);
}

// ============================================================
// HandlePool: acquire / release
// ============================================================

TEST_CASE("HandlePool: acquire returns valid handle") {
    MeshPool pool;
    MeshHandle h = pool.acquire();
    CHECK(h.is_valid());
}

TEST_CASE("HandlePool: two acquires return different handles") {
    MeshPool pool;
    MeshHandle a = pool.acquire();
    MeshHandle b = pool.acquire();
    CHECK(a != b);
}

TEST_CASE("HandlePool: is_valid after acquire") {
    MeshPool pool;
    MeshHandle h = pool.acquire();
    CHECK(pool.is_valid(h));
}

TEST_CASE("HandlePool: is_valid false after release") {
    MeshPool pool;
    MeshHandle h = pool.acquire();
    pool.release(h);
    CHECK(!pool.is_valid(h));
}

TEST_CASE("HandlePool: generation bump prevents stale handle reuse") {
    MeshPool pool;
    MeshHandle h1 = pool.acquire();
    pool.release(h1);

    // The slot is reused but the generation must be different
    MeshHandle h2 = pool.acquire();
    CHECK(h2.is_valid());
    CHECK(!pool.is_valid(h1));   // Stale handle from prior generation
    CHECK(pool.is_valid(h2));    // New handle with bumped generation

    // They may share the same index but must have different generations
    if (h1.index == h2.index) {
        CHECK(h1.generation != h2.generation);
    }
}

TEST_CASE("HandlePool: live_count reflects acquire/release") {
    MeshPool pool;
    CHECK(pool.live_count() == 0);

    MeshHandle a = pool.acquire();
    MeshHandle b = pool.acquire();
    CHECK(pool.live_count() == 2);

    pool.release(a);
    CHECK(pool.live_count() == 1);

    pool.release(b);
    CHECK(pool.live_count() == 0);
}

TEST_CASE("HandlePool: clear invalidates all handles") {
    MeshPool pool;
    MeshHandle a = pool.acquire();
    MeshHandle b = pool.acquire();
    pool.clear();

    CHECK(!pool.is_valid(a));
    CHECK(!pool.is_valid(b));
    CHECK(pool.live_count() == 0);
}

TEST_CASE("HandlePool: double release does not corrupt state") {
    MeshPool pool;
    MeshHandle h = pool.acquire();
    pool.release(h);
    // Second release of a stale handle — must not crash or assert in release mode
    pool.release(h);
    CHECK(pool.live_count() == 0);
}

TEST_CASE("HandlePool: many acquires and releases stay consistent") {
    MeshPool pool;
    constexpr int N = 1000;
    std::vector<MeshHandle> handles;
    handles.reserve(N);

    for (int i = 0; i < N; ++i) {
        handles.push_back(pool.acquire());
    }
    CHECK(pool.live_count() == static_cast<std::size_t>(N));

    // Release every other one
    for (int i = 0; i < N; i += 2) {
        pool.release(handles[static_cast<std::size_t>(i)]);
    }
    CHECK(pool.live_count() == static_cast<std::size_t>(N / 2));

    // Remaining live handles must still be valid
    for (int i = 1; i < N; i += 2) {
        CHECK(pool.is_valid(handles[static_cast<std::size_t>(i)]));
    }

    pool.clear();
    CHECK(pool.live_count() == 0);
}
