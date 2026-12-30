# Releases

Packages are published in [GitHub Releases](https://github.com/troveminecraft/ShanHai/releases).
The repository contains source code, build scripts and required resources.

The product version and Minecraft compatibility target are independent. A product
release may include multiple packages, each labelled with its platform and exact
Minecraft build. Use one release per product version in each repository. Windows
client packages are public; BDS packages remain in the private upstream repository.
Android is no longer maintained.

## Pre-release discovery

For 1.26.60.05, select `0.4.24-rc.1` in LeviLauncher if the catalogue lists it. The GitHub tag is `v0.4.24-rc.1`. The package, mod manifest and diagnostic version use `0.4.24`. The release contains a single Windows client variant pinned to LeviLamina 26.60.6. The 26.51 and 26.20 variants remain on the 0.4.0 release.

## Asset names

Every downloadable package name includes the mod version, platform and exact game build. Use the format `mountains-and-seas-<mod version>-<platform>-MC<game build>.zip`.

- `mountains-and-seas-0.4.0-Windows-MC1.26.51.01.zip`
- `mountains-and-seas-0.4.0-Windows-MC1.26.20.04.zip`

The package table also records the LeviLamina version, kernel revision and executable source commit. A shared mod version does not imply identical contents across game builds. `ports/package_windows.py --output-dir <directory>` derives the filename from the manifest and runtime target. Explicit `--output` remains available for local archive compatibility.

## Publishing

1. Update manifests, version constants and the changelog. Pin the game build,
   loader and runtime-data versions for each package.
2. Build and check each package separately. Record source commits and package
   hashes; retain previous versions for rollback.
3. Use [the release template](RELEASE_TEMPLATE.md). Describe changes, compatibility,
   installation, save migration and concrete known issues in product language.
4. Run `python tools/check_release_text.py README.md README.zh-CN.md CHANGELOG.md`
   and run the same checker on the release notes before uploading.
5. Upload the matching packages and checksums. Set the release channel explicitly;
   documentation edits do not change its prerelease status.

Historical attachment documentation can be corrected while preserving every
executable and world-data byte. Keep the original archive and record both hashes;
update published checksums after replacing the archive. Source commits and tags
identify immutable code snapshots and must not be silently retargeted.

## Licensing

Original project code uses the [MIT License](../LICENSE). Keep third-party notices
and licenses in every package; see [THIRD_PARTY_NOTICES.md](../THIRD_PARTY_NOTICES.md).
Minecraft binaries and vanilla structure templates are not part of the mod package.
