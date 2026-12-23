# Control Center menu

**In development:** most of the menu still shows sample data. It is not part of a release yet.

Standalone PS5 payload (`dist/dcord-control-center.elf`) that injects a **Dcord** icon and interactive menu directly into the actual PS5 **Control Center** (`NPXS40003`), designed to **work alongside `nexHEN`**.

## How it works (and how it coexists with nexHEN)

`nexHEN` adds its own PS5 Control Center entry by patching the Hermes bytecode (`.hbc`) of `NPXS40003` inside `JavaScriptBundleDecryptor::Decrypt`. Patching HBC bytecode a second time would collide on donor strings and function shapes — and HBC patching can only build static `FunctionControl` link lists.

Instead, this payload uses the other RNPS extension mechanism `nexHEN` uses for HomeUI/Library folders:
1. **Parent loader (`src/parent.cpp`)** extracts the embedded icons to `/data/dcord-panel-poc/`, acquires the cooperative `/data/shellui-coord/pt.lock` lock, maps an RWX trampoline pool, and injects `dcord-panel-worker.elf` into `SceShellUI`.
2. **ShellUI worker (`src/worker.cpp`)** hooks `ReactNative.JavaScriptCore.Executor.JSJavaScriptExecutor::RunScript` (plus `ConsoleLog`, `SetIconSource`, and a one-shot `Application.Update` to call `ReloadApp("NPXS40003")` on the UI thread).
   - Uses atomic 16-byte `lock cmpxchg16b` patching (`src/hook.hpp`) that recognizes and chains over `nexHEN`'s 13/14-byte `mov r11, addr; jmp r11; nop` detour — and relocates >=14 bytes so `nexHEN` can also load *after* this payload without `SIGILL`.
3. **Control Center JS (`scripts/capture.js` + `scripts/panel.js`)** runs only when `BundlePath` matches `/NPXS40003/`:
   - Uses isolated `__dcord*` globals and `__dcordWrapped` JSX wrappers so `nexHEN`'s `__nexhen*` hooks remain untouched.
   - Sniffs Control Center's stock `ControlButton` component and injects `{ id: "dcord", Component: DcordControl }` into `unfilteredFunctionControls` right after `"nexhen"` (or at slot 0 if `nexHEN` is not loaded).
   - Renders the Dcord menu (home, Rooms, voice mixer, chat, Go Live, settings, leave) with demo data inside Control Center's native `getMenu` popup, using Sony's own react-native components. Falls back to a native `FunctionControl` list if the custom view fails.

## Usage on PS5

1. Send `dist/dcord-control-center.elf` to your PS5's ELF loader (port `9021`), before or after `nexHEN`.
2. Control Center (`NPXS40003`) reloads automatically. Press the **PS button** to open Control Center — the **Dcord** icon appears in the bottom dock next to `nexHEN`.
3. Check diagnostics on console if needed:
   - `/data/dcord-panel-poc/loader.log`
   - `/data/dcord-panel-poc/worker.log` (includes `[dcord]` JS logs from inside Control Center)

The dock icon shows a slashed mic when muted, a slashed headset when deafened, and your Discord status: online, idle, do not disturb, invisible or streaming. It shows offline while Dcord is not running.

Dcord hides itself in Control Center's Customize screen, so it is not saved to the console's settings. Tested on FW 13.00 only.

## Host test

```sh
make -C control-center test
```

Build with `make -C control-center PS5_PAYLOAD_SDK="$(pwd)/.deps/ps5-payload-sdk"`. The loader sources and the kernel
shim are shared with `overlay/` and `src/platform/`.
