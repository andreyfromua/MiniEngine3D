// Verify that mgl3d.hpp compiles cleanly from a consumer TU.
#include <mgl3d/mgl3d.hpp>

int main() {
    // Spot-check that basic types are accessible
    mgl3d::Vec3 v{1.0f, 2.0f, 3.0f};
    mgl3d::Mat4 m = mgl3d::Mat4::identity();
    mgl3d::Quat q = mgl3d::Quat::identity();
    mgl3d::ActionId aid = mgl3d::ActionId::null();
    (void)v; (void)m; (void)q; (void)aid;
    return 0;
}
