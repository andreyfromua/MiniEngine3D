// Texture updates on the GPU (RenderSystem::update_texture and
// native_texture_handle): in a hidden window, a texture created without pixels
// has no backend name until its first update, keeps the same name through later
// updates, and refuses data of the wrong size. Needs a display (label graphics).
#include <mgl3d/mgl3d.hpp>

#include <cstdint>
#include <cstdio>
#include <vector>

namespace {

int failures = 0;

void check(bool ok, const char* what) {
    if (!ok) {
        std::fprintf(stderr, "FAILED: %s\n", what);
        ++failures;
    }
}

class TextureApp final : public mgl3d::Application {
public:
    mgl3d::Status on_initialize(mgl3d::EngineServices& services) override {
        services_ = &services;
        return mgl3d::Status::success();
    }
    void on_fixed_update(const mgl3d::FixedUpdateContext&) override {}

    void on_frame(const mgl3d::FrameContext&) override {
        if (done_) {
            return;
        }
        done_ = true;
        mgl3d::RenderSystem& render = services_->render();
        mgl3d::TextureDesc desc;
        desc.width = 5;  // odd: R8 rows of 5 bytes need tight unpacking
        desc.height = 3;
        desc.format = mgl3d::TextureFormat::RGBA8;
        desc.generate_mips = false;
        mgl3d::TextureHandle texture;
        check(static_cast<bool>(render.create_texture(desc, texture)), "create a texture without pixels");
        check(render.native_texture_handle(texture) == 0, "no backend name before the first update");
        const std::uint64_t bytes = render.texture_memory_bytes();

        std::vector<std::uint8_t> frame(5u * 3u * 4u, 0x40);
        check(static_cast<bool>(render.update_texture(texture, frame)), "first update uploads");
        const std::uint64_t name = render.native_texture_handle(texture);
        check(name != 0, "a backend name after the first update");
        frame.assign(frame.size(), 0xC0);
        check(static_cast<bool>(render.update_texture(texture, frame)), "second update");
        check(render.native_texture_handle(texture) == name, "updates keep the same backend texture");
        check(render.texture_memory_bytes() == bytes, "accounting unchanged by updates");
        frame.resize(8);
        check(!render.update_texture(texture, frame), "wrong size refused");

        mgl3d::TextureDesc gray = desc;
        gray.format = mgl3d::TextureFormat::R8;
        gray.generate_mips = true;
        gray.pixels.assign(5u * 3u, 0x10);
        mgl3d::TextureHandle gray_texture;
        check(static_cast<bool>(render.create_texture(gray, gray_texture)), "create an R8 texture with pixels");
        check(render.native_texture_handle(gray_texture) != 0, "uploaded at creation");
        check(static_cast<bool>(render.update_texture(gray_texture, std::vector<std::uint8_t>(15, 0x20))),
              "update an R8 texture with mipmaps");
        services_->request_exit();
    }

    void on_shutdown() noexcept override {}

private:
    mgl3d::EngineServices* services_{nullptr};
    bool done_{false};
};

}  // namespace

int main() {
    TextureApp app;
    mgl3d::EngineConfig config;
    config.application_name = "texture_update";
    config.display_width = 64;
    config.display_height = 64;
    config.window_visible = false;
    config.audio_enabled = false;
    config.maximum_frames = 5;
    mgl3d::Engine engine;
    if (const mgl3d::Status s = engine.initialize(app, config); !s) {
        std::fprintf(stderr, "texture_update: %s\n", s.message().c_str());
        return 1;
    }
    (void)engine.run();
    if (failures == 0) {
        std::puts("texture_update: OK");
    }
    return failures == 0 ? 0 : 1;
}
