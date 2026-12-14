<p align="center">
  <b>Midnight Launcher</b>
</p>

<p align="center">
  Midnight Launcher is a Minecraft launcher for installing and playing a curated selection of modpacks.<br />
  <br />It is a <b>fork</b> of <a href="https://github.com/PrismLauncher/PrismLauncher">Prism Launcher</a> (itself a fork of MultiMC) and is <b>not</b> endorsed by either project.
</p>

## Selecting which modpacks are offered

Midnight Launcher only installs modpacks from a fixed list. To change it, edit
[`launcher/modplatform/CuratedModpacks.h`](launcher/modplatform/CuratedModpacks.h) and add the Modrinth
project ID of each modpack you want to offer. Creating custom instances and importing other modpacks or files is disabled.

## Building

Midnight Launcher is built like Prism Launcher; see the
[Prism Launcher build instructions](https://prismlauncher.org/wiki/development/build-instructions).

## License

Midnight Launcher is licensed under the GNU General Public License, version 3 (see [LICENSE](LICENSE) and [COPYING.md](COPYING.md)).
It includes work by the Prism Launcher, PolyMC and MultiMC contributors; their copyright and license notices must stay in place.
