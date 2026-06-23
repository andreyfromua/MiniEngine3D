#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>

#include <mgl3d/render.hpp>

#include <vector>

using namespace mgl3d;

static RenderViewDesc make_view(RenderViewId id, RenderTargetHandle target) {
    RenderViewDesc v;
    v.id = id;
    v.target = target;
    v.viewport = {0.0f, 0.0f, 256.0f, 256.0f};
    return v;
}

TEST_CASE("Offscreen view sampled by primary orders before primary") {
    RenderSystem render;
    RenderTargetDesc target_desc;
    target_desc.relative_to_primary = true;
    target_desc.relative_scale = 0.5f;
    RenderTargetHandle target;
    REQUIRE(render.create_render_target(target_desc, target).is_ok());

    RenderViewDesc offscreen = make_view(1, target);
    RenderViewDesc primary = make_view(2, RenderTargetHandle::null());
    primary.samples_views.push_back(1);

    const ViewGraphResult result = render.validate_views({primary, offscreen});
    REQUIRE(result.ok());
    REQUIRE(result.ordered_view_ids.size() == 2);
    CHECK(result.ordered_view_ids.front() == 1);  // offscreen first
    CHECK(result.ordered_view_ids.back() == 2);   // primary last

    int w = 0;
    int h = 0;
    REQUIRE(render.render_target_size(target, 1280, 720, w, h));
    CHECK(w == 640);
    CHECK(h == 360);
}

TEST_CASE("Missing primary view is rejected") {
    RenderSystem render;
    RenderTargetDesc d;
    RenderTargetHandle target;
    REQUIRE(render.create_render_target(d, target).is_ok());
    const ViewGraphResult result = render.validate_views({make_view(1, target)});
    CHECK(result.error == ViewGraphError::MissingTarget);
}

TEST_CASE("Two primary views are rejected as duplicate writers") {
    RenderSystem render;
    const ViewGraphResult result = render.validate_views(
        {make_view(1, RenderTargetHandle::null()), make_view(2, RenderTargetHandle::null())});
    CHECK(result.error == ViewGraphError::DuplicateWriter);
}

TEST_CASE("Sampling a missing view is rejected") {
    RenderSystem render;
    RenderViewDesc primary = make_view(1, RenderTargetHandle::null());
    primary.samples_views.push_back(99);
    const ViewGraphResult result = render.validate_views({primary});
    CHECK(result.error == ViewGraphError::MissingView);
}

TEST_CASE("Self-sampling is a read/write alias") {
    RenderSystem render;
    RenderTargetDesc d;
    RenderTargetHandle target;
    REQUIRE(render.create_render_target(d, target).is_ok());
    RenderViewDesc offscreen = make_view(1, target);
    offscreen.samples_views.push_back(1);
    RenderViewDesc primary = make_view(2, RenderTargetHandle::null());
    const ViewGraphResult result = render.validate_views({offscreen, primary});
    CHECK(result.error == ViewGraphError::ReadWriteAlias);
}

TEST_CASE("Sampling the primary view is rejected") {
    RenderSystem render;
    RenderTargetDesc d;
    RenderTargetHandle target;
    REQUIRE(render.create_render_target(d, target).is_ok());
    RenderViewDesc offscreen = make_view(1, target);
    offscreen.samples_views.push_back(2);  // samples the primary
    RenderViewDesc primary = make_view(2, RenderTargetHandle::null());
    const ViewGraphResult result = render.validate_views({offscreen, primary});
    CHECK(result.error == ViewGraphError::SampleBeforeProduce);
}

TEST_CASE("Dependency cycles are rejected") {
    RenderSystem render;
    RenderTargetDesc d;
    RenderTargetHandle a;
    RenderTargetHandle b;
    REQUIRE(render.create_render_target(d, a).is_ok());
    REQUIRE(render.create_render_target(d, b).is_ok());

    RenderViewDesc va = make_view(1, a);
    va.samples_views.push_back(2);
    RenderViewDesc vb = make_view(2, b);
    vb.samples_views.push_back(1);
    RenderViewDesc primary = make_view(3, RenderTargetHandle::null());

    const ViewGraphResult result = render.validate_views({va, vb, primary});
    CHECK(result.error == ViewGraphError::Cycle);
}

TEST_CASE("Invalid target handle is reported as MissingTarget") {
    RenderSystem render;
    RenderTargetHandle bogus{7, 3};  // never created
    RenderViewDesc primary = make_view(1, RenderTargetHandle::null());
    RenderViewDesc offscreen = make_view(2, bogus);
    const ViewGraphResult result = render.validate_views({primary, offscreen});
    CHECK(result.error == ViewGraphError::MissingTarget);
}
