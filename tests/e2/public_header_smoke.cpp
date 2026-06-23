// Verify that the public render header compiles cleanly from a consumer TU
// and exposes no backend types.
#include <mgl3d/mgl3d.hpp>
#include <mgl3d/render.hpp>

int main() {
    mgl3d::RenderSystem render;
    mgl3d::CapabilityReport report;
    render.set_capability_report(report);

    mgl3d::MeshHandle mesh = mgl3d::MeshHandle::null();
    mgl3d::MaterialHandle material = mgl3d::MaterialHandle::null();
    mgl3d::ShaderParamValue value = mgl3d::ShaderParamValue::make_scalar(1.0f);
    mgl3d::QualitySettings quality = mgl3d::quality_settings_for_preset(mgl3d::QualityPreset::High);

    (void)mesh;
    (void)material;
    (void)value;
    (void)quality;
    (void)render.linked_program_count();
    return 0;
}
