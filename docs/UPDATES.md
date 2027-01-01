# Updates

The packages on the release page keep themselves up to date. A build from a
checkout never does: it has no `release.json`, which only the release
workflow writes ([BUILDING.md](BUILDING.md#making-a-release)).

## What happens

Twenty seconds after the start, and then every six hours, Neo98 asks GitHub
for the newest release, unless it did so in the last twenty hours. It
downloads the `latest.json` of that release. That file names the version, the package for each
platform (Apple silicon, Intel Mac and Linux) with its size and SHA-256 checksum, and the layout of saved states.
When the version is higher than the one that runs, Neo98 downloads the
package in the background, checks it and keeps it ready.

The next start of Neo98 puts it in place before Windows boots and goes on in
the new version, with the program or file that start was asked for. This takes
a second or two and asks nothing. It waits for a later start while another
Neo98 runs, a game machine for example, because that one still reads files of
the old package. The old version stays until the new one has run for twenty
seconds.

Neo98 asks first in one case: when game machines have saved states that the
new version cannot load, because they hold the memory of a machine that is
laid out otherwise there. The question counts them. The games themselves and
what they saved in their own files are not affected.

## The menu

On the Mac the two items are in the Neo98 menu, on Linux in the Help menu:

- **Check for updates …** asks GitHub now. It becomes **Install Neo98 … …**
  when a version is ready, and **Download Neo98 … …** when this copy cannot
  replace itself.
- **Install updates automatically** turns the daily look and the installing
  off. The item above still works.

## What is checked

On the Mac the new app must carry a valid Developer ID signature of the same
team that signed the running app, and its version must be the announced one.
The signature is checked after the download and again right before the
exchange. An app that was signed by nobody, such as one you built yourself,
does not update.

The Linux packages are not signed. There Neo98 checks the SHA-256 checksum
from `latest.json` and relies on the encrypted connection to GitHub.

On both systems the new version is started once with `--version` before it
counts as ready, so a package that does not run on this computer is never
installed. Older versions are never installed either.

## What this copy cannot do

Neo98 then only tells you about the new version, with a link to its page:

- the Mac app was started from the disk image or the Downloads folder; move
  it to the Applications folder first
- you may not change the folder the package is in
- the Linux archive `Neo98-linux-x64.tar.gz`; only the AppImage can replace
  itself
- the last try to install this version failed; the message says why

## Privacy

The only addresses are on `github.com` and the download servers it redirects
to. The request carries the name `Neo98` and nothing else: no version, no
identification of the computer. GitHub sees the network address, as with
every download.

## Files

`updates.ini` in the settings folder holds what you chose: whether updates are
automatic, a version you skipped, and when you last said "Later". Delete it to
start over.

The folder `Updates` holds the prepared package and its state. On the Mac it is
in `~/Library/Application Support/Neo98`, on Linux in `~/.cache/neo98`. The
previous version is in `Updates/previous` on the Mac, and beside the AppImage
under the name `.Neo98-x86_64.AppImage.previous` on Linux, until the new
version removes it.

## In the source

| File | What it does |
| --- | --- |
| `tools/update_app.py` | asks, downloads, verifies and exchanges; runs with the Python in the package |
| `tools/host_update.h` | decides when, at the start and in the main loop of the Mac and Linux hosts. The Windows host does not update itself yet |
| `tools/make_update_feed.py` | writes `latest.json` in the release workflow |
| `tools/test_update_app.py` | tests both with small stand-in packages |
| `tools/test_update_package.py` | updates a real package from one version to the next |

`--version` prints the version of a package, and `--state-engines` the layouts
of saved states it reads. A release changes the layout of DOS states whenever
`tools/build_dosbox_pure.py` or its patches change; everybody with such states
is then asked. Where a change leaves them readable, checked with states of the
last release, `COMPATIBLE_KEYS` in that file keeps their layout's name. Other
changes to the DOS machine are best kept together.
