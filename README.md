# MVLFixes for GTA Vice City

MVLFixes repairs vehicle-model loading, tuning, paint, and collisions in Maxo's Vehicle Loader (MVL). It also helps RemixCoreVC and compatible vehicle-light plugins identify light nodes on both standard game vehicles and MVL vehicles.

## Vehicle light support

When Vice City preprocesses a vehicle, it can merge a light mesh such as `brake_m_ok` into a parent frame such as `boot_dummy`. MVLFixes records the original node names, attachment hierarchy, and local light offsets. RemixCoreVC reads that information through `MVLFixes_GetApi` when it binds the lights. A license plate light attached to the rear bumper can then follow the bumper as it moves. When an MVL tuning part changes, the API notifies RemixCoreVC so it can refresh the light bindings.

## Features

- **Riot mission cleanup.** Sets the animation's deletion flag during fade-out and preserves MVL's callbacks and cleanup. This includes the fix previously shipped as `RiotAnimFix.asi`. [Technical notes](docs/RiotAnimFix.md)
- **Larger archives.** Removes MVL's 12 MiB per-file limit for 7z archives before MVL scans them, allowing larger TXDs to load.
- **Model slots after loading a save.** Re-registers MVL archive model information after the player and world finish loading, then handles any queued model requests. This prevents the restart from overwriting the restored model slots.
- **Vehicle collision spheres.** Fixes the Model B sphere lookup in MVL 0.98e's `CCollision::ProcessColModels`. It uses the loaded DLL base to identify the sphere operands after Windows relocation, restoring collision checks between characters and vehicles.
- **Tuning through `tuning99.dff`.** Manages files beyond MVL's original nine-slot buffer while retaining MVL's loading and switching behavior. It respects the model hierarchy and the intact, damaged, and detached states.
- **Paint material capacity.** Tracks and updates materials beyond MVL's original capacity to prevent green and pink marker colors from showing up on vehicles.
- **Paint reflections.** Includes the former MVLEnvMapFix behavior in the vehicle-rendering path. Use the integrated version for this setup. [Technical notes](docs/EnvMapFrame.md)
- **WidescreenFix compatibility.** Resolves the frame-limiter conflict. [Technical notes](docs/WidescreenFix.md)
- **Additional fixes.** Includes Stinger cleanup and restart handling, standard vehicle light hierarchy capture, and recovery of original RenderWare mesh names.

## Plugin API

`MVLFixes.asi` exports `MVLFixes_GetApi(version)`. Version 1 provides these functions to client plugins.

```cpp
struct MVLFixesApiV1 {
    uint32_t size, version;
    bool (__cdecl* ready)();
    void (__cdecl* prepareVehicle)(CVehicle*);
    bool (__cdecl* allowMaterialChange)(RpAtomic*);
    void (__cdecl* applyVisibility)(CVehicle*);
    bool (__cdecl* subscribe)(void (__cdecl*)(CVehicle*));
    const char* (__cdecl* originalName)(RpAtomic*);
};
```

## Requirements

- GTA Vice City 1.0 (English), an ASI Loader, and MVL 0.98e (`vehmod_retail.dll`).
- Building requires Visual Studio 2022 or 2026 and [plugin-sdk](https://github.com/DK22Pac/plugin-sdk).

## Install

1. Exit the game and back up any existing `MVLFixes.asi`.
2. Put `MVLFixes.asi` next to `gta-vc.exe` so the ASI Loader can load it. Keep MVL installed.
3. If you previously installed `MVLArchiveLimitFix.asi` or `MVLEnvMapFix.asi`, use the integrated fixes in `MVLFixes.asi`.
4. Restart the game. The plugin loads automatically and requires no separate INI.

MVLFixes applies its hooks in memory and checks the target instructions for compatibility. The on-disk `vehmod_retail.dll` stays intact.

## Build

1. Set `PLUGIN_SDK_DIR` to the root of plugin-sdk.
2. Open `MVLFixes.vcxproj` in Visual Studio and select `Release GTA-VC | Win32`.
3. Build `MVLFixes.asi`. The project uses `MVLFixes.def` to define the exported functions.

## Logs and documentation

- `MVLFixes_Archive.log` records the archive limit patch. A successful install reports `PASS: archive cap disabled before MVL DLL initialization`.
- `MVLFixes.log` records original mesh name recovery and tuning changes.
- [Overview](docs/Overview.md)
- [Usage](docs/Usage.md)
- [Vehicle reflections after restarting the game](docs/EnvMap-Restart-Fix.md)
- [Removal of legacy suffix binding](docs/Legacy-Suffix-Binding-Removal.md)

## Collision-model pool guard on frontend exit

MVL 0.98e can destroy a static collision model when quitting the frontend before a save initializes `CPools::ms_pColModelPool`. The membership query at RVA `0x6C83C` then dereferences a null pool.

`colmodel_pool_exit.h` redirects the destructor call at RVA `0x6BC62` after checking the image size and instruction bytes. An absent pool selects MVL's existing non-pool cleanup path. An available pool still uses the original membership function at RVA `0x6C800`. The hook installs when the DLL loads, with fallbacks at startup, RenderWare initialization, and game processing. The loader callback avoids logging and CRT allocation.

The Release GTA-VC Win32 build was checked at the redirected call and pool-global address `0x9753C0`. Both the frontend exit command and closing the window logged `Game closed.` with an uninitialized pool. A save-load test rendered the boatyard with an initialized pool and exited successfully as well. This guard covers collision-model cleanup.

## License

[MIT License](LICENSE). See [third-party notices](THIRD_PARTY_NOTICES.md).
