# pleb-plant-grower

A realtime houseplant you actually have to look after. Plants grow on the wall
clock rather than a turn counter, so closing the game for a week means coming
back to a week of care — or of neglect. It is rendered as a software RGBA
framebuffer streamed through the Kitty graphics protocol: no SDL, no X11, no
ncurses anywhere in the dependency graph.

Kilix users can install and start it from the Kilix content catalog with
`kilix games play pleb-plant-grower` (the first run clones and builds it;
`--setup-only` installs without starting). The Kilix for Windows companion
lists it too (`pleb-plant-grower`, alias `plant-grower`). It also lives
embedded in [kilix-land](https://github.com/itsmygithubacct/kilix-land#readme):
the conservatory room links this repository's library archive (`kilix games
play kilix-land`). The catalog row's source is `packaging/kilix-content.json`.

![The title screen: a row of pots on a sunny shelf](docs/screenshots/title.png)

## Two ways to play

**Tend your plant.** One houseplant on the real clock. Pick a species and a
pot, then look after it. Close the game for a week and a week of care, or
of neglect, has happened when you come back. The journal tells you what
happened while you were not looking.

**The Greenhouse.** Eight short commissions on a fast clock: a day passes in
a minute or less. Each hands you a plant in trouble or on the edge of
something (a first leaf, a collapse, a pot with no hole, a radiator, a first
flower) and a goal. You are scored on how well the plant was kept, with
stars, and each star opens the next commission. The same care model runs
underneath, so what you learn here works on the plant at home.

| | |
|---|---|
| ![Tending a peace lily after watering](docs/screenshots/plant.png) | ![Every verb, with what it does and whether it is wise right now](docs/screenshots/actions.png) |
| ![Choosing a plant](docs/screenshots/chooser.png) | ![The Greenhouse commission list](docs/screenshots/greenhouse-list.png) |
| ![A commission in progress under glass](docs/screenshots/greenhouse.png) | ![A commission's results](docs/screenshots/results.png) |

Leave the title alone for half a minute and the game plays a commission by
itself, as an attract mode.

## Features

- **Watering is not a schedule.** Light and temperature drive the drying rate,
  so the interval is derived from conditions and never stored. A dim, cool room
  stretches it — which is why low light causes *overwatering* rather than merely
  slow growth, and why "water every seven days" is the commonest way to kill a
  houseplant.
- **Four plants and four pots**, and the pot is half the watering. Terracotta
  breathes; a cachepot with no hole keeps every drop you give it.
- **Every leaf is a record.** Its size, variegation and damage are fixed when it
  unfurls, so fixing the light only makes the *new* growth correct and a
  well-kept plant is legible as a history rather than as a number.
- **Advice that admits ambiguity.** Brown tips have four causes that look
  identical, so the game names all four and tells you how to tell them apart
  rather than picking one and being confidently wrong.
- **Feedback you can see and hear.** Water splashes, soil crumbles, a new leaf
  is announced, the plant sways in a breeze, dusk comes on gradually, and four
  quiet chip-music loops follow the mood: day, night, dormancy, and trouble.
- **Records.** Sessions, time played, waterings, leaves seen and your best
  score and stars on every commission are kept in your data directory.
- **A backdrop you can swap or switch off.** "Auto" follows where the plant
  stands. Plain is a designed look, not a degradation.
- **Runs standalone or embedded in kilix-land**, from one archive with no
  conditional compilation. See `docs/EMBEDDING.md`.
- **Headless checks for everything**: `--time-test`, `--calendar-test`,
  `--care-test`, `--rules-test`, `--advice-test`, `--sound-test`, `--selftest`,
  `--save-test`, `--render-test`. Each is deterministic and each is a gate.

## Build

```sh
git clone --recurse-submodules https://github.com/itsmygithubacct/pleb-plant-grower.git
cd pleb-plant-grower
```

```sh
sudo apt install build-essential python3
make
./pleb-plant-grower
```

`make test` runs every gate. `make release-gate` adds the sanitizers, a clang
build, the release-tree check and the strict art review. `make screenshots`
re-renders the pictures above from the game itself.

Run it in a Kitty-protocol terminal such as Kilix, kitty, Ghostty or WezTerm.
`make install PREFIX=/usr/local` installs the binary, its assets under
`share/pleb-plant-grower/` and the `pleb-plant-grower(6)` manual page.

| Variable | Effect |
|---|---|
| `PLEB_PLANT_CONFIG_HOME` | An absolute directory to keep the saves, settings and records in |
| `PLEB_PLANT_ASSETS` | Where to find `assets/`, if not next to the binary |
| `PLEB_PLANT_SKIP_TITLE` | Set to `1` to go straight to your plant |

## Controls

Everything works with the keyboard alone, everything can be clicked, and a
gamepad works too: stick or d-pad to move, bottom face button to confirm,
right to go back, left for the action list, top to check the soil, bumpers
to page, start to pause. Settings → Pad buttons swaps confirm and back
("Right confirms") for pads that expect it.
The toolbar along the bottom holds the common verbs; hover one to see what
it does.

| Key | Action |
|---|---|
| `c` | Check the soil — press a finger in. The most useful verb in the game |
| `l` | Lift the pot: what the whole root ball weighs |
| `w` | Water thoroughly, until it runs from the hole |
| `f` | Feed |
| `m` | Mist (it does exactly what misting really does, which is not much) |
| `r` | Rotate a quarter turn |
| `p` | Wipe the leaves — dust genuinely cuts light |
| `t` | Trim damaged tissue; the scar stays |
| `o` | Repot |
| `d` | Empty the saucer |
| `s` | Lift out of the sleeve, or put it back |
| `b` | Read the label |
| `Tab` | Everything you can do, with what each verb does and whether it is wise now |
| `k` / `j` | Calendar / journal |
| `h` | Help |
| `Esc`, `q` | Pause at the plant, or go back one panel. Esc resumes from pause. |
| Quit | Choose Quit or press Q on the title screen. Ctrl+C keeps the game open. |
| arrows, Enter, Space | Navigate, confirm |
| PgUp / PgDn, wheel | Scroll a list |

Every other verb — a sip, a bottom-soak, a flush, the water source, feed
strength, moving it, taking a cutting, treating pests — is on the action list.

Settings cover master, music and effects volume, the backdrop, plant faces,
reduced motion (no shake or sway, and fewer particles), the Greenhouse clock
speed and the gamepad's confirm button.

## How it works

```
 wall clock ──▶ pg_advance: catch-up engine (900 s care ticks, up to 30 days)
                    │
 keys ──▶ pg_update (60 Hz) ──▶ pg_state: plant, pot, soil, leaves, journal
                                    │
                                    ▼
                   pg_render ──▶ kilix-ui, kilix-top-down-engine, soft-raster
                                    │
   standalone: kilix-game-kit host ─┴─ embedded: the host's session and loop
```

The simulation advances in 900-second care ticks. When the game starts after a
gap, the catch-up engine credits up to 30 days of care and resolves anything
longer as abandonment; simulating a gap in ticks, in one step or in ragged
chunks must give the same plant. Saves are transactional, with an A/B pair of
generations so a crash during a write costs only the newest record. The library
archive `libpleb-plant-grower.a` contains no terminal session, event loop,
clock or exit path, so a host such as kilix-land supplies those and hands the
plant its canvas and keys; the standalone binary runs the same archive on the
kilix-game-kit host. Sound and the three procedural atlases are generated by
standard-library Python tools and regenerate byte for byte.

## Documentation

- [docs/EMBEDDING.md](docs/EMBEDDING.md): how another game runs this one in its
  own process, the Make fragment and the embed contract.
- [docs/CARE_MODEL.md](docs/CARE_MODEL.md): where every number in the care
  model comes from.
- [docs/asset-sources.md](docs/asset-sources.md) and
  [docs/audio-provenance.json](docs/audio-provenance.json): art and sound
  provenance.
- [docs/pleb-plant-grower.6](docs/pleb-plant-grower.6): the manual page.
- [CHANGELOG.md](CHANGELOG.md): release history.

## Related repositories

- [kilix-game-sdk](https://github.com/itsmygithubacct/kilix-game-sdk#readme),
  pinned at `third_party/kilix-game-sdk` (the other `third_party/` entries are
  symlinks into it), supplies kilix-game-kit, kilix-assets, kilix-story,
  kilix-top-down-engine, kilix-ui and kilix-game-tools, and through the game kit
  [kitty-terminal-session](https://github.com/itsmygithubacct/kitty-terminal-session#readme),
  [kitty-framebuffer](https://github.com/itsmygithubacct/kitty-framebuffer#readme),
  [kitty-input](https://github.com/itsmygithubacct/kitty-input#readme),
  [soft-raster](https://github.com/itsmygithubacct/soft-raster#readme),
  [pcm-mixer](https://github.com/itsmygithubacct/pcm-mixer#readme) and
  [kilix-state](https://github.com/itsmygithubacct/kilix-state#readme).
- [chip-sequencer](https://github.com/itsmygithubacct/chip-sequencer#readme) is
  pinned at `third_party/chip-sequencer`, compiled into the library archive,
  and plays the music.
- [kilix-land](https://github.com/itsmygithubacct/kilix-land#readme) pins this
  repository at `third_party/pleb-plant-grower` for its conservatory.

## Part of Plebian-OS

pleb-plant-grower is one of the repositories behind
[Plebian-OS](https://github.com/itsmygithubacct/plebian-os#readme), a Debian
install whose desktop is [Kilix](https://github.com/itsmygithubacct/kilix#readme)
running the [Kilix 95](https://github.com/itsmygithubacct/kilix-95#readme)
desktop through [Pleb](https://github.com/itsmygithubacct/pleb#readme).
It reaches a user inside Kilix Land, which installs on demand from the Kilix
content catalog. The map of every repository and how it ships is on the
[components page](https://github.com/itsmygithubacct/plebian-os/blob/main/docs/components.md).

## Provenance and licence

MIT (`LICENSE`). Sound and the three procedural atlases are generated by
stdlib-only tools in `tools/` and regenerate byte-for-byte; the music is
composed in `src/pg_music.c` and synthesized live; see
`docs/asset-sources.md` and `docs/audio-provenance.json`. The care model and
every number in it are traced in `docs/CARE_MODEL.md`.
