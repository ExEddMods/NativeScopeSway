# True Through Scopes - Native Scope Sway Patch

A lightweight F4SE plugin that restores Fallout 4's native scope sway and breath-holding mechanics when using True Through Scope.

## Features

- Native scope sway affected by weapon Aim Models and attachments.
- Native breath holding, AP consumption and breathing sounds.
- Keyboard and controller support using existing control bindings.
- Built-in compatibility with Modern Weapon Behavior.
- No ESP or additional configuration required.

## Requirements

- Fallout 4 Anniversary Edition (1.11.240.0)
- [Fallout 4 Script Extender (F4SE 0.7.9)](https://f4se.silverlock.org/)
- [True Through Scope](https://www.nexusmods.com/fallout4/mods/100201)

[Modern Weapon Behavior](https://www.nexusmods.com/fallout4/mods/109700) is supported but not required.

Old Gen and Next Gen are currently unsupported.

## Download

The compiled plugin is distributed through Nexus Mods.

[True Through Scopes - Native Scope Sway Patch](https://www.nexusmods.com/fallout4/mods/113328)

## Building from Source

### Build Requirements

- Windows
- Visual Studio C++ build tools with C++20 support
- Windows SDK
- Python 3

### Build Instructions

1. Download or clone this repository.
2. Open an x64 Native Tools Command Prompt for Visual Studio.
3. Navigate to the source directory.
4. Run `build.cmd`.

The build script compiles the plugin and runs binary verification. The resulting file is `NativeScopeSway.dll`.

The DLL is installed under `Data/F4SE/Plugins/`.

## Credits

- XiFeiLi - True Through Scope
- LuBuCake - Modern Weapon Behavior
- The F4SE Team - Fallout 4 Script Extender

## AI Disclosure

AI was used to write the C++ plugin code based on my design and technical requirements, as well as assist with research, troubleshooting and debugging. I directed the mod's design, functionality and development and conducted all in-game testing.

## Permissions

Source code is provided for reference and developer review. Please contact me before redistributing modified versions or publishing derivative projects, subject to GitHub's terms. See the Nexus Mods page for additional permissions.
