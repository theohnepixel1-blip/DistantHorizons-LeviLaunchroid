# Hook notes

## What the supplied binary contains

The file from the task link is a valid Android AArch64 shared object:

- ELF64, little-endian, `ET_DYN`, machine `AArch64`.
- 343,574,896 bytes, 7 `PT_LOAD` segments.
- 93,530 defined dynamic symbols.
- Version strings include `1.26.70.03_RC2`, `1.26.20` and `1.21.130`.
- `LevelRenderer` appears as an RTTI name and as a source path, not as a
  function symbol. Function names are stripped.

`nm -D` is therefore not enough to find render functions. Use byte patterns.

## Verified signatures

The patterns below are from the MIT-licensed BedrockTools table
(`src/sdk/memory/Signatures.cpp`). Each one matched exactly once in the supplied
binary. Run `python3 tools/scan_signatures.py <lib>` to reproduce.

| Target | RVA | Use |
| --- | --- | --- |
| `RenderLevel` | `0xAD43EC4` | Once per frame. Detour type `void(void*, void*, void*)`. |
| `TessellatorBegin` | `0xA1C7D40` | Start a custom mesh. |
| `TessellatorColor` | `0xA1C82F4` | Per-vertex colour. |
| `TessellatorVertex` | `0xA1C8590` | Per-vertex position and UV. |
| `MeshHelpersRenderMeshImmediately2` | `0xAD0BCA8` | Draw the tessellator. |

The runtime address is the module base plus the RVA. Preloader's
`pl::memory::resolveSignature(pattern, "libminecraftpe.so")` does this for you
and avoids hard-coded bases.

The signature for `RenderLevel` in the mod is:

```
? ? ? D1 ? ? ? FD ? ? ? 6D ? ? ? 6D ? ? ? 6D ? ? ? A9 ? ? ? F9 ? ? ? A9 ? ? ? A9
? ? ? A9 ? ? ? A9 ? ? ? 91 57 D0 3B D5 F3 03 00 AA
```

The first bytes in the file are `FF 83 07 D1 EE AB 00 FD ...`, which is the
`SUB SP` / `STR` prologue the pattern describes.

## Why the mod does not hook yet

A detour changes the game's control flow. If the address is wrong, or the
signature matches a different function with the same prologue, the game crashes
before it can show an error. The mod only resolves the address when you turn on
**Check render target** and writes the result to logcat.

When you add the renderer:

1. Verify the signature on the exact game version first.
2. Install the hook only after the game has loaded the level.
3. Keep the original function pointer and always call it.
4. Wrap the detour body in `try/catch` and disable the hook on the first error.
5. Test on a copied game version, not on your main install.

The hook shape used by the Android community is:

```cpp
using RenderLevelFn = void (*)(void* levelRenderer, void* screenContext, void* view);
RenderLevelFn original = nullptr;

void renderLevelDetour(void* renderer, void* context, void* view) {
    if (original) original(renderer, context, view);
    // draw LODs here
}
```

`pl::memory::HookHandle` owns the detour and removes it in its destructor.

## Other useful targets

The full BedrockTools header lists about 140 targets. The next ones for this mod
are `BlockSourceGetBlock`, `BlockSourceGetBiome`, `LevelInit`,
`ClientInstanceUpdate` and `ClientInstanceGetLocalPlayer`. Each must be verified
for the target build; version-keyed tables are the safe way to do that.

## Pattern format

- Hex bytes separated by spaces.
- `?` is a wildcard byte.
- Prefer at least 16 constant bytes. Short patterns match many places.
- A unique match is required. Ambiguous patterns are not safe.

`tools/scan_signatures.py` reads `tools/signatures.json`, prints
`UNIQUE`/`AMBIGUOUS`/`NONE`, and returns a non-zero exit code if any pattern is
not unique. Use it in CI when you add a new version.
