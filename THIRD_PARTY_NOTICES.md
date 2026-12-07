# Third-party notices

## Included in this repository (source)

**ViGEmClient** - `third_party/ViGEmClient/` - MIT License, Copyright (c) 2018 Benjamin Höglinger-Stelzer.
Unmodified snapshot of https://github.com/nefarius/ViGEmClient (see `third_party/ViGEmClient/VERSION.txt`).
Its license text is in `third_party/ViGEmClient/LICENSE`.

## Needed at run time (bundled only in the "with drivers" release zip)

These are separate programs by Nefarius Software Solutions that the user installs. TwinShockXInput does not
modify them. The "with drivers" package contains the installers exactly as published on the projects' GitHub
Releases pages (SHA-256 checked, identical to the hashes in Microsoft's winget manifests), together with their
license texts, as the licenses require.

- **ViGEmBus 1.22.0** - virtual game controller driver. BSD 3-Clause, Copyright (c) 2016-2020 Nefarius Software
  Solutions e.U. Source: https://github.com/nefarius/ViGEmBus - license text: `licenses/ViGEmBus_LICENSE.txt` (in the release zip: `drivers/`).
  The upstream project is archived; 1.22.0 is its last release.
- **HidHide 1.5.230** - hides devices from other programs. MIT, Copyright (c) 2020 Eric Korff de Gidts and
  (c) 2021-2024 Benjamin Höglinger-Stelzer. Source: https://github.com/nefarius/HidHide - license text:
  `licenses/HidHide_LICENSE.txt` (in the release zip: `drivers/`).

The installers may contain further components under their own licenses; see the upstream repositories.
Files, versions, hashes and links: `third_party/drivers/SOURCES.txt` and `third_party/drivers.lock`.

## Trademarks

"Xbox 360" is a trademark of Microsoft; "PlayStation" is a trademark of Sony Interactive Entertainment.
They are used here only to describe what the software does. This project is not affiliated with or endorsed
by Microsoft, Sony, Nefarius Software Solutions or the makers of the adapter.
