# NobuOS in a browser

    web/build.sh

makes `build/web/nobuos.html`, one page with everything inside that can be opened without a
web server, and `build/web/site/`, the same for a web server. The first run takes a few
minutes, because it builds the emulator.

The workflow in `.github/workflows/web.yml` builds the page for every pull request, and
publishes it to GitHub Pages when something is merged into `main`. For that, "Source" under
Settings, Pages has to be "GitHub Actions".

The emulated machine starts from a hard disk of 16 MB with an AUTO program, an accessory,
all demo programs, and in the folder `TESTS` the test suite (`make suite`). The page offers
the ROM and this hard disk as downloads, `nobuos.img` and `nobuos-hard.zip`. `build.sh` makes it; nothing of it is in the repository. Visitors can
turn it off, or use disk images of their own: floppies (`.st`) and ACSI hard disks (`.img`).

| File | Contents |
|---|---|
| `index.html` | the page |
| `mkpage.py` | puts the page together |
| `hatari.js` | what the emulator is started with |
| `hatari.patch` | changes to Hatari, so that it builds for this page, and so that floppies can be formatted |

## License

The emulator is [Hatari](https://www.hatari-emu.org/), a separate program under the GNU
General Public License, version 2 or later. Its source is not in this repository:
`build.sh` fetches the exact version it names, and applies `hatari.patch`, which is under
the same license. Everything else here is part of NobuOS and under Apache 2.0.
