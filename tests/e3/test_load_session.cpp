#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>

#include <mgl3d/asset.hpp>
#include <mgl3d/file.hpp>
#include <mgl3d/render.hpp>

using namespace mgl3d;

// ============================================================
// LoadSessionState enum distinctness
// ============================================================

TEST_CASE("LoadSessionState enum values are distinct") {
    CHECK(LoadSessionState::Queued    != LoadSessionState::Loading);
    CHECK(LoadSessionState::Loading   != LoadSessionState::Ready);
    CHECK(LoadSessionState::Ready     != LoadSessionState::Failed);
    CHECK(LoadSessionState::Failed    != LoadSessionState::Cancelling);
    CHECK(LoadSessionState::Cancelling != LoadSessionState::Cancelled);
}

// ============================================================
// begin_session / session_valid
// ============================================================

TEST_CASE("begin_session returns a valid handle") {
    AssetSystem sys;
    RenderSystem render;
    REQUIRE(sys.initialize(render));

    LoadSessionHandle h = sys.begin_session();
    CHECK(h.is_valid());
    CHECK(sys.session_valid(h));
}

TEST_CASE("Two sessions have different handles") {
    AssetSystem sys;
    RenderSystem render;
    REQUIRE(sys.initialize(render));

    LoadSessionHandle h1 = sys.begin_session();
    LoadSessionHandle h2 = sys.begin_session();
    CHECK(h1 != h2);
}

// ============================================================
// Empty session initial state
// ============================================================

TEST_CASE("Empty session has Queued state and zero item counts") {
    AssetSystem sys;
    RenderSystem render;
    REQUIRE(sys.initialize(render));

    LoadSessionHandle h = sys.begin_session();
    LoadSessionProgress p = sys.session_progress(h);
    CHECK(p.state == LoadSessionState::Queued);
    CHECK(p.total_items == 0);
    CHECK(p.completed_items == 0);
    CHECK(p.resident_cpu_bytes == 0);
    CHECK(p.resident_gpu_bytes == 0);
}

// ============================================================
// Adding items to a session
// ============================================================

TEST_CASE("session_add_model increases total_items") {
    AssetSystem sys;
    RenderSystem render;
    FileService files;
    REQUIRE(sys.initialize(render));

    LoadSessionHandle sess = sys.begin_session();

    // Add two model handles (both fail — no manifest)
    ModelHandle h1 = sys.request_model("a/b", files, render);
    ModelHandle h2 = sys.request_model("a/c", files, render);

    sys.session_add_model(sess, h1, true);
    sys.session_add_model(sess, h2, false);

    LoadSessionProgress p = sys.session_progress(sess);
    CHECK(p.total_items == 2);
}

TEST_CASE("Session with all-Failed required items reports Failed state") {
    AssetSystem sys;
    RenderSystem render;
    FileService files;
    REQUIRE(sys.initialize(render));

    LoadSessionHandle sess = sys.begin_session();
    ModelHandle h = sys.request_model("x/missing", files, render);
    CHECK(sys.model_state(h) == AssetState::Failed);

    sys.session_add_model(sess, h, true);  // required item
    sys.update(render);

    LoadSessionProgress p = sys.session_progress(sess);
    CHECK(p.state == LoadSessionState::Failed);
    CHECK(!p.failed_required_ids.empty());
}

TEST_CASE("Session with only optional-Failed items reports Ready state") {
    AssetSystem sys;
    RenderSystem render;
    FileService files;
    REQUIRE(sys.initialize(render));

    LoadSessionHandle sess = sys.begin_session();
    ModelHandle h = sys.request_model("x/optional-missing", files, render);
    REQUIRE(sys.model_state(h) == AssetState::Failed);

    sys.session_add_model(sess, h, false);  // optional item
    sys.update(render);

    LoadSessionProgress p = sys.session_progress(sess);
    // Optional failures don't cause session failure — treated as fallback
    CHECK(p.state == LoadSessionState::Ready);
    CHECK(!p.fallback_optional_ids.empty());
}

// ============================================================
// Cancellation
// ============================================================

TEST_CASE("session_cancel transitions session to Cancelled") {
    AssetSystem sys;
    RenderSystem render;
    REQUIRE(sys.initialize(render));

    LoadSessionHandle h = sys.begin_session();
    sys.session_cancel(h);

    LoadSessionProgress p = sys.session_progress(h);
    CHECK(p.state == LoadSessionState::Cancelled);
}

TEST_CASE("session_add_model after cancel is ignored") {
    AssetSystem sys;
    RenderSystem render;
    FileService files;
    REQUIRE(sys.initialize(render));

    LoadSessionHandle sess = sys.begin_session();
    sys.session_cancel(sess);

    ModelHandle h = sys.request_model("a/b", files, render);
    sys.session_add_model(sess, h, true);

    // Item count must still be zero — session was already cancelled
    LoadSessionProgress p = sys.session_progress(sess);
    CHECK(p.total_items == 0);
    CHECK(p.state == LoadSessionState::Cancelled);
}

// ============================================================
// Reset and retry
// ============================================================

TEST_CASE("reset_session on a Cancelled session transitions to Queued") {
    AssetSystem sys;
    RenderSystem render;
    REQUIRE(sys.initialize(render));

    LoadSessionHandle h = sys.begin_session();
    sys.session_cancel(h);
    CHECK(sys.session_progress(h).state == LoadSessionState::Cancelled);

    sys.reset_session(h);
    CHECK(sys.session_progress(h).state == LoadSessionState::Queued);
}

// ============================================================
// Invalid / stale session handle
// ============================================================

TEST_CASE("session_valid returns false for a null handle") {
    AssetSystem sys;
    RenderSystem render;
    REQUIRE(sys.initialize(render));

    CHECK(!sys.session_valid(LoadSessionHandle::null()));
}

TEST_CASE("session_progress on invalid handle returns default progress") {
    AssetSystem sys;
    RenderSystem render;
    REQUIRE(sys.initialize(render));

    LoadSessionProgress p = sys.session_progress(LoadSessionHandle::null());
    CHECK(p.state == LoadSessionState::Queued);
    CHECK(p.total_items == 0);
}
