#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>

#include <vector>

#include "render/deferred_delete.hpp"

using mgl3d::detail::DeferredDeleteQueue;

TEST_CASE("Deferred deletion runs only on flush") {
    std::vector<unsigned int> destroyed;
    DeferredDeleteQueue queue([&destroyed](unsigned int id) { destroyed.push_back(id); });

    queue.enqueue(10);
    queue.enqueue(0);   // null ids are ignored
    queue.enqueue(20);

    CHECK(queue.pending_count() == 2);
    CHECK(destroyed.empty());  // nothing deleted before flush

    const std::size_t flushed = queue.flush();
    CHECK(flushed == 2);
    CHECK(queue.pending_count() == 0);
    REQUIRE(destroyed.size() == 2);
    CHECK(destroyed[0] == 10);
    CHECK(destroyed[1] == 20);
}

TEST_CASE("Discard drops pending without deleting") {
    int calls = 0;
    DeferredDeleteQueue queue([&calls](unsigned int) { ++calls; });
    queue.enqueue(1);
    queue.enqueue(2);
    queue.discard();
    CHECK(queue.pending_count() == 0);
    CHECK(calls == 0);
    CHECK(queue.flush() == 0);
}
