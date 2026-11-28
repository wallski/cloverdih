# cloverdih

An internal mod menu for the singleplayer Unity (Mono) game **CloverPit**.

It is a DLL injected into the game process. It hooks the D3D11 swap chain to draw an
ImGui overlay and talks to the game's managed code through the Mono embedding API at
runtime, so it does not depend on a specific game build or memory offsets.

## Layout

```
cloverdih.slnx               solution (DLL + loader)
cloverdih.vcxproj            cloverdih.dll
cloverdih.rc                 version/icon resources
src/
  entry/dllmain.cpp          injection entry, worker thread
  core/                      logging, crash handler, hooks, memory helpers
  mono/                      Mono runtime resolution and reflection wrappers
  game/state.*               game object/field model, read/write plumbing
  hooks/render.*             IDXGISwapChain Present/ResizeBuffers hooks
  hooks/input.*              native input interception
  ui/                        overlay, menu pages, widgets, style
loader/                      standalone injector (cloverdih_loader.exe)
resources/fonts/             embedded fonts
vendor/imgui/                Dear ImGui
```

## Requirements

- Windows x64
- Visual Studio 2026 with the MSVC v145 toolset (Desktop C++)
- C++20

## Build

Open `cloverdih.slnx` in Visual Studio and build the **Release | x64** configuration.
Both targets are part of the solution:

- `x64\Release\cloverdih.dll` — the injected module
- `x64\Release\cloverdih_loader.exe` — the injector

There is no CMake step. The loader expects `cloverdih.dll` to sit next to it.

## Usage

1. Start CloverPit.
2. Run `cloverdih_loader.exe` and click **Inject**. The loader finds `CloverPit.exe`,
   loads `cloverdih.dll` into it, and reports the result.
3. In game, press **Insert** to open the menu.
4. Press **End** to unload the module.

The loader has a **Debug cmd** toggle that opens a console window and mirrors the
`[cloverdih]` diagnostic output.

## Menu

Navigation is grouped into sections:

| Section   | Pages                            |
|-----------|----------------------------------|
| Overview  | Dashboard                        |
| Economy   | Coins, Store, Debt               |
| Slots     | Run, Symbols, Powerups           |
| Luck      | Luck, RNG                        |
| Progress  | Unlocks, Stats                   |
| System    | Explorer, Settings               |

Pages cover live run state, coins and tickets, store pricing and stock, debt index and
deadline, spins and bet, symbol multipliers, powerups, luck tuning, RNG seeds, unlock
steps, run stats, and a reflection-driven field explorer. Values are edited through
number fields, sliders, toggles, and buttons that act on the live game objects.

## Controls

| Key      | Action           |
|----------|------------------|
| `Insert` | Toggle the menu  |
| `End`    | Unload the module |

Both keys can be rebound on the Settings page, which also holds the accent color.

While the menu is open, game mouse and keyboard input is blocked and the mouse cursor is
released so it can be used with the menu.

## How it works

- `IDXGISwapChain::Present` and `ResizeBuffers` are hooked through the vtable. ImGui is
  rendered in `Present`, on whichever thread the game presents on.
- The Mono runtime (`mono-2.0-bdwgc.dll`) is located at runtime and its exports are
  resolved dynamically. Game classes and fields are discovered by reflection.
- All managed reads and writes are performed on Unity's main thread. The overlay posts a
  registered window message (`CloverDih::MainThreadTick`) that the game's WndProc
  processes, and that handler runs the game-state work.
- Game state is read through a periodic mirror and written through a deferred queue, so
  the render thread never touches Mono directly.
- Input blocking is done by removing the game's registered raw-input devices (mouse and
  keyboard) and restoring them when the menu closes. Cursor clipping is neutralized with
  native import hooks on `UnityPlayer.dll`.

## Diagnostics

- Runtime log: `%TEMP%\cloverdih.log`
- Crash log: `%TEMP%\cloverdih_crash.log`

Both are written by the injected module.

## License

MIT. See [LICENSE](LICENSE).
