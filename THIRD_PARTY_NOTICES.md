# Third-Party Notices

E0 uses the following pinned runtime/build dependencies. Their types do not appear in the public MGL3D API.

| Dependency | Pinned version | License | Project |
| --- | --- | --- | --- |
| GLFW | 3.4 | zlib/libpng | https://github.com/glfw/glfw |
| GLAD | 2.0.8 | MIT; generated Khronos material carries its applicable notices | https://github.com/Dav1dde/glad |
| Emscripten SDK | 5.0.3 | MIT and bundled component licenses | https://github.com/emscripten-core/emsdk |

Release packaging must include the exact license texts from the resolved dependency revisions.
The project's original code and accompanying documentation are licensed under the
[MIT License](LICENSE), copyright (c) 2026 Andrii Zaikin. That license does not
replace third-party terms or grant rights to models, textures, or third-party
font-derived graphics.

## Demo character assets

The modified Mixamo Ninja character and its bundled animations are excluded from
Git and history. They must not be treated as project-owned, freely redistributable
assets. Users supply their own local character under its applicable terms; see
[character setup and Mixamo distribution references](apps/platformer_playable_demo/assets/README.md).
This exclusion does not establish a license for the other bundled models.
