# MVLFixes for GTA Vice City

MVLFixes repairs vehicle loading, tuning, paint, reflections, and collision checks in Maxo's Vehicle Loader. It also helps RemixCoreVC identify and attach lights on both stock and MVL vehicles.

## Vehicle lights

MVLFixes preserves the original names, hierarchy, and offsets of light nodes when the game preprocesses a vehicle model. RemixCoreVC uses that information to attach lights to the correct part, so a license plate light can follow the rear bumper. When an MVL tuning part changes, MVLFixes also notifies RemixCoreVC to refresh the light bindings. [Vehicle-light API](include/mvl_fixes_api.h)

## Other fixes

- Loads larger 7z archive entries and restores MVL model slots after a save loads.
- Supports tuning files through `tuning99.dff` and fixes vehicle paint materials and reflections.
- Fixes vehicle collision checks, the Riot mission cleanup, and WidescreenFix frame-limiter compatibility.

## Install

Place `MVLFixes.asi` in the GTA Vice City folder next to `gta-vc.exe`.

## Requirements

GTA Vice City 1.0 (English), an ASI Loader, and MVL 0.98e.

## Build

Set `PLUGIN_SDK_DIR` to the [plugin-sdk](https://github.com/DK22Pac/plugin-sdk) root, then build `MVLFixes.vcxproj` in Visual Studio using `Release GTA-VC | Win32`.

## License

[MIT License](LICENSE) · [Third-party notices](THIRD_PARTY_NOTICES.md)
