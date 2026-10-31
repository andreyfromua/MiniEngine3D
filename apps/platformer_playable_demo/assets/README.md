# Supplying a local character model

The playable demo and the native showcase need a character GLB supplied locally.
The original character was a modified Ninja from Adobe's Mixamo library, with
additional animation. It is intentionally excluded from Git tracking and history
because permission to use Mixamo content in a game is distinct from permission
to redistribute reusable character/animation files. Modifications do not by
themselves grant that permission. See [Adobe's content-file terms, section 3.6](https://www.adobe.com/legal/terms.html)
and the [Mixamo distribution guidance](https://community.adobe.com/questions-696/mixamo-faq-licensing-royalties-ownership-eula-and-tos-589400?lang=en).

No character is downloaded automatically. Obtain assets from their original
provider under the applicable terms, or supply a character you created. A fresh
clone does not include the original Ninja or its custom animation set.

## Private assets for project collaborators

The owner and collaborators on this project can obtain the original local asset
from [MiniEngine3DAssets](https://github.com/andreyfromua/MiniEngine3DAssets), a
separate private repository. Access must be granted by the owner; GitHub may show
a 404 page when you are not signed in with an authorized account. Public users
can supply their own character using the instructions below.

With `MiniEngine3D` checked out under `~/src`, clone the assets alongside it:

```sh
git clone git@github.com:andreyfromua/MiniEngine3DAssets.git ~/src/MiniEngine3DAssets
cp ~/src/MiniEngine3DAssets/Mixamo_Ninja_Animated_Optimized.webp2k.glb \
  ~/src/MiniEngine3D/apps/platformer_playable_demo/assets/
```

Skip the clone command if you already have that checkout. Back up any custom
character at the destination before replacing it. The copied GLB stays ignored
in this public repository. Rebuild the browser target after updating it.

Private access is for this project's team; it does not grant permission to
redistribute the underlying Mixamo asset. The private repository is optional and
is not a submodule or an automatic download dependency.

## Use the existing scene configuration

1. Export your character as a self-contained glTF 2.0 binary (`.glb`), including
   its mesh, skin, animations, and textures. An FBX renamed to `.glb` will not work;
   import it into a tool such as Blender and export a real GLB.
2. From the repository root, copy the GLB to the filename used by the manifests:

   ```sh
   cp /path/to/your-character.glb \
     apps/platformer_playable_demo/assets/Mixamo_Ninja_Animated_Optimized.webp2k.glb
   ```

   This legacy filename is only a lookup path; a custom character can use it.
   If you already have a local character there, keep a backup before replacing it.
3. Follow the [native or browser build instructions](../README.md). Run native
   applications from the repository root. After replacing the model, rebuild the
   browser target so the `.data` bundle includes the new asset.

## Use a different filename

Place your model in this directory, for example `MyCharacter.glb`, and update the
`assets.hero` value in the manifests you use:

| Application | Manifest | `assets.hero` |
| --- | --- | --- |
| Playable demo | `apps/platformer_playable_demo/scenes/corridor_infinite.json` | `../assets/MyCharacter.glb` |
| Native showcase | `apps/engine_showcase/scenes/{main,hero_showcase,corridor,corridor_infinite}.json` | `../../platformer_playable_demo/assets/MyCharacter.glb` |

Paths are relative to each manifest. Keep the model in this directory for browser
builds: CMake preloads this directory into the browser's virtual filesystem.

## Gameplay compatibility

The controller is tailored to the original animated character. A different GLB
can require rig, animation, scale, orientation, and movement tuning; supplying an
arbitrary model does not guarantee identical gameplay.

- Animation clips are looked up by exact name: `Idle`, `Run`, `Jump_High`,
  `RunningJump`, `RunningFlip`, `JumpDown`, `FrisbeeThrowRight`, and
  `FrisbeeThrowLeft`. Export matching names or adapt the lookups in
  `apps/engine_showcase/hero_controller.cpp`. Missing clips mean the corresponding
  animation transitions are unavailable.
- Hand sockets look for `mixamorig:RightHand` and `mixamorig:LeftHand`. Adapt these
  lookups if your skeleton uses different names. Root-motion handling uses the
  first skin's first joint; its hierarchy and motion must match your chosen
  locomotion strategy.
- Check the hero entity's initial `animation.clip` index in each manifest against
  your exported clip list. The controller subsequently selects gameplay clips by
  name. Custom throw clips may also need release timing adjustments in the
  controller.

Character GLBs in this directory are ignored by Git. Do not force-add restricted
models. Ignoring a file does not keep it out of an application build: the web
build embeds this asset directory, so include only files needed for that build
and check their distribution terms before sharing the resulting artifacts.
