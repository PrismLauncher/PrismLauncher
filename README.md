<p align="center">
  <img src="program_info/io.github.Username1253wq.SplashLauncher.svg" width="88" height="88" alt="Blue SplashLauncher water drop">
</p>

# SplashLauncher

**Public beta · macOS and Linux only · Minecraft: Java Edition**

SplashLauncher is an independent fork of [Prism Launcher](https://prismlauncher.org/). It gives you a black-and-dark-blue launcher, separate installations for different Minecraft versions and modpacks, and a **Create Local Player** option on first launch. You can try a single-player demo without signing in to Microsoft.

[Website](https://splashlauncher.ochrebatch.chatgpt.site/) · [Install on macOS](#install-on-macos) · [Install on Linux](#install-on-linux) · [Play offline](#play-offline) · [Troubleshooting](#troubleshooting)

## Download the beta

| Platform | Download | Which file to choose |
| --- | --- | --- |
| macOS · Apple silicon or Intel | [Download SplashLauncher.dmg](https://github.com/Username1253-wq/SplashLauncher/releases/download/v0.1.0/SplashLauncher.dmg) | The same universal disk image works on both. |
| Linux · Intel or AMD 64-bit | [Linux build artifacts](https://github.com/Username1253-wq/SplashLauncher/actions/runs/46139235573#artifacts) | Choose the artifact ending in `x86_64.AppImage`. |
| Linux · ARM64 | [Linux build artifacts](https://github.com/Username1253-wq/SplashLauncher/actions/runs/46139235573#artifacts) | Choose the artifact ending in `aarch64.AppImage`. |

The public beta currently supports macOS and Linux only. On Linux, sign in to GitHub to download the artifact as a ZIP. Use the entry ending in `.AppImage`; the separate `.zsync` file is update metadata. If an artifact has expired, check the [release assets](https://github.com/Username1253-wq/SplashLauncher/releases) or a [newer build](https://github.com/Username1253-wq/SplashLauncher/actions/workflows/build.yml).

## Install on macOS

1. In Finder, open **Downloads** and double-click **SplashLauncher.dmg**.
2. In the disk image window, drag **SplashLauncher** onto the **Applications** shortcut. Wait for the copy to finish.
3. Eject the SplashLauncher disk image in Finder’s sidebar. Open **Finder → Applications → SplashLauncher**.
4. If the setup wizard opens, continue to [Create your first player and world](#create-your-first-player-and-world). If macOS blocks the first launch, read the section below.

## Install on Linux

1. Run `uname -m` in a terminal. Match the result (`x86_64` or `aarch64`) to the AppImage in the download table.
2. Extract the downloaded ZIP and move the `.AppImage` file to a folder where you want to keep it.
3. Right-click the AppImage, open **Properties → Permissions** and allow it to run as a program. Double-click it to open SplashLauncher. If your file manager lacks that option, rename the file to `SplashLauncher.AppImage`, open a terminal in that folder and run:

   ```sh
   chmod +x ./SplashLauncher.AppImage
   ./SplashLauncher.AppImage
   ```

4. Continue to [Create your first player and world](#create-your-first-player-and-world).

## Why macOS may ask before opening

When you open an app downloaded from the internet, Apple’s **Gatekeeper** checks its signing identity and notarisation. The first SplashLauncher beta, build `0626cd1`, has an **ad hoc signature**. The signature can detect changes to the signed bundle, but it carries no Apple Developer ID identifying its publisher. macOS may therefore say it cannot verify the developer or check the app for malicious software. Being in beta or being based on Prism Launcher does not establish an app’s safety. [Apple’s guide to opening downloaded apps](https://support.apple.com/en-au/102445)

### Check your download

For build **`0626cd1`**, the SHA-256 fingerprint of the extracted **SplashLauncher.dmg** is:

```text
1d3ae52be95f35127cc083c86e9646e12b7412c3255ea64c44a381f4aabc07b9
```

If the disk image is in your Downloads folder, open **Terminal** and run:

```sh
shasum -a 256 "$HOME/Downloads/SplashLauncher.dmg"
```

A match confirms that your disk image has the same bytes as this build’s installer. A checksum does not scan for malware. If the value differs for this build, stop and download a fresh copy from this repository. Later builds will have different fingerprints. [Source for this build](https://github.com/Username1253-wq/SplashLauncher/tree/0626cd131f54d48dabbd104c3930961777781a0a)

### Open a trusted copy for the first time

If the warning is about an **unverified developer**, and you trust the source and have checked the file:

1. Try opening **SplashLauncher** from **Applications** once, then dismiss the warning.
2. Open **Apple menu  → System Settings → Privacy & Security** and scroll down to **Security**.
3. Find the message that specifically names **SplashLauncher**. Click **Open Anyway**, authenticate if asked, and confirm **Open**.
4. On later launches, open SplashLauncher normally from Applications. The approval applies to this app; Gatekeeper stays enabled for other downloads.

**If macOS says the app “will damage your computer,” reports malware, or says the app is damaged, stop.** Discard that copy and check the download source before continuing. The **Open Anyway** steps above apply to the unidentified-developer warning. [Apple’s explanation of the different alerts](https://support.apple.com/en-au/102445)

## Create your first player and world

1. Open SplashLauncher and follow the setup wizard. If it offers automatic Java management, leave that selected for your first instance.
2. Choose **Create Local Player**, enter your player name, and finish setup. To add another player later, open **Settings → Accounts → Add Local Player**.
3. Click **Add Instance**. An *instance* is a separate Minecraft installation with its own worlds, mods and settings. Give it a name, choose a demo-compatible Java Edition release such as **1.21.1**, and confirm.
4. Select your new instance and click **Launch** while connected to the internet. The first launch needs to download game files, libraries and assets, plus Java if needed.
5. When Minecraft opens, choose the demo-world option to start playing.

**What a local profile unlocks:** A player name is enough for the Minecraft single-player demo. Full offline play requires Minecraft ownership already verified by the launcher. The first beta build (`0626cd1`) ships without a Microsoft sign-in client ID, so a fresh installation should expect demo access. A local player profile cannot authenticate to Realms or servers that require a Microsoft account.

## Play offline

While you still have internet, launch the exact instance you plan to use and wait until Minecraft reaches its title screen. Quit the game. Later, select your local player, right-click that same instance and choose **Launch Offline**. The launcher uses the game files already on your computer. A demo profile continues in demo mode.

Prepare each Minecraft version or modpack separately. If you change the game version, mod loader or Java runtime, launch online once more before taking it offline.

## Mods, modpacks and appearance

- **Add mods:** Create an instance with the Minecraft version and loader your mods require, such as Fabric. Right-click it and choose **Edit → Mods → Download Mods**, then pick compatible mods from Modrinth. Try new combinations in a separate instance so your main world is easy to return to. [Mod installation guide](https://prismlauncher.org/wiki/getting-started/download-mods/)
- **Install a modpack:** Click **Add Instance**, choose **Modrinth** in the sidebar, select the pack and version, and confirm. If you already have a supported modpack file, choose **Import**. CurseForge integration requires separate API credentials. [Instance and modpack guide](https://prismlauncher.org/wiki/getting-started/create-instance/)
- **Change the theme:** Open **Settings → Appearance** and choose **Splash Midnight** for the black and navy palette. This changes the launcher interface. In-game textures and colours are controlled by Minecraft resource packs.

## Updates, backups and removal

**Back up a world.** Quit Minecraft. In SplashLauncher, select the instance and click **Folder**. Copy the entire instance folder to a backup location to preserve the world, mods and settings together. To back up just the worlds, look for the game directory’s `saves` folder inside the instance.

**Update the beta.** Back up your worlds and quit SplashLauncher. On macOS, drag the new app into **Applications** and choose **Replace**. On Linux, download the new AppImage for your architecture and make it executable as above. Open the new version and check your instances before removing the old AppImage.

**Uninstall.** Use **Folders → Launcher Data** to locate your worlds and instances before quitting. On macOS, move SplashLauncher from **Applications** to the Bin. On Linux, remove the AppImage. Keep the launcher data folder to preserve your worlds.

## Troubleshooting

| What you see | What to do |
| --- | --- |
| GitHub shows source ZIPs but no installer | Choose the link for your platform under **Download the beta**. Sign in to GitHub if the artifact name appears as plain text. |
| The download ends in `.dmg.zip` | Double-click it once to extract `SplashLauncher.dmg`, then double-click the disk image. |
| **Open Anyway** is missing | Try opening the copy in **Applications** first, then return to **Privacy & Security**. A managed school or work Mac may require administrator approval. |
| Linux reports “Permission denied” or “Exec format error” | Check execute permission and compare `uname -m` with the AppImage filename. |
| Minecraft starts in demo mode | This is the expected result for a new local profile. A player name alone does not verify a Minecraft purchase. |
| The instance fails while offline | Reconnect and launch that instance normally until you reach the title screen. This lets the launcher finish fetching the files for that version. |
| A modded instance crashes | Check that each mod matches the Minecraft version and loader. Try a new unmodded instance of the same version, then add mods back in small groups. |

For a beta bug report, include your macOS version or Linux distribution, processor architecture, SplashLauncher build, Minecraft version and the steps that reproduce the issue. If Minecraft crashes, include the relevant error lines from the instance console. Remove personal paths, server addresses and account tokens before posting logs. Report SplashLauncher-specific problems to this fork’s maintainer.

## Build from source

Clone the fork with its submodules so the build system has all required source dependencies:

```sh
git clone --branch develop --recurse-submodules https://github.com/Username1253-wq/SplashLauncher.git
cd SplashLauncher
```

For a local build, follow the dependency and CMake instructions in the [upstream build guide](https://prismlauncher.org/wiki/development/build-instructions/). To reproduce the hosted build, use this repository’s [build workflow](.github/workflows/build.yml) and the packaging action for [macOS](.github/actions/package/macos/action.yml) or [Linux](.github/actions/package/linux/action.yml).

## Credits and licence

SplashLauncher is an independent community fork. Prism Launcher, Mojang and Microsoft do not endorse this project. Thanks to the Prism Launcher, PolyMC and MultiMC contributors whose work made this launcher possible.

The launcher code is distributed under **GPL-3.0-only**. The repository includes separate notices for incorporated components and branding assets. [Prism Launcher](https://prismlauncher.org/) · [Licence](LICENSE) · [Third-party notices](COPYING.md) · [Branding licence](program_info/LICENSE)
