# Modding

There are three ways into the port, from no code at all to changing the PC side itself.

## 1. Your own game files

The port reads its data from your own disc image. Changing a file there changes the game on your PC. Keep a backup of anything you replace. To share such a mod, share your new content and instructions or a tool, never files that came off the disc.

## 2. Textures and HD texture packs

GT4's textures can be written out as files and swapped for your own, at any size, the way HD texture packs are made for GT4 on PCSX2. This works with the DirectX 12 renderer (the default); the Vulkan renderer, and so Linux, doesn't do it yet.

**Dumping.** Add `set "PS2_TEX_DUMP=1"` to `GT4\settings.bat` (or `play.bat`) and play: every texture the game shows is written once to `GT4\textures\dump\`, on a background thread. Drive the tracks and cars you want, then take the line out again. A texture is written once it has stayed the same for 20 frames, so movies, the menus' animated backgrounds and anything else the game keeps rewriting are left out, as are render targets (pictures the game draws itself, like mirrors), cube maps and 3D textures. Files already in the folder aren't written again.

Each file is named `<hash>_<width>x<height>_<format>.<dds|png>`, for example `543D80602521D493_1024x1024_dxt5.dds`:

- The hash (the first 16 characters) is worked out from the texture's pixels, so a texture gets the same name every time, on every PC, wherever the game happens to keep it in video memory.
- DXT1, DXT3 and DXT5 textures (nearly everything on tracks and cars) are written as **DDS**: the compressed data exactly as the game has it, nothing lost. Paint.NET, GIMP, Photoshop (with Intel's Texture Works plugin) and Microsoft's `texconv` open them.
- Everything else (A8R8G8B8 and the 16-bit formats, mostly menus and the HUD) is written as **PNG** with alpha, in the colours the game reads.

**Replacing.** Put your own file with the same name in `GT4\textures\` and the game uses yours instead. The port checks the folder every frame; no restart needed. Keep the same dimensions and format, or the game may show garbage.

### The GT4 Retexture Mod v3.0.4

The [GT4 Retexture Mod v3.0.4](https://www.gtplanet.net/forum/threads/gran-turismo-4-retexture-mod-v3-0-4.408852/) by Hatersbby, GtafanWRLD and MrCassidyART is a 3.2 GB HD texture pack for GT4, made with AI upscaling. It is designed for PCSX2's texture replacement system.

**How to use it with the port:**

1. Download the pack from the GTPlanet thread (link above).
2. Extract it to `GT4\textures\` (the pack's folder structure should match the port's dump format).
3. Start the game. The port reads the textures from the folder and uses them instead of the game's own.

**Note:** The pack is for PCSX2; the port's texture system is compatible but not identical. Some textures may not match exactly. If a texture looks wrong, delete it from the folder and the game will use its own.

## 3. The PC side itself

The launcher and the runtime are in this repository. You can change them, rebuild, and run your own build. See [CONTRIBUTING.md](CONTRIBUTING.md) for the rules.

## Sharing your work

When you've made something, tell us with the [fork/mod form](https://github.com/SgtBilko76/gt4-vr/issues/new) or in the [Discord](https://discord.gg/yjPzAPBn6z).