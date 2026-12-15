# Changelog

All notable changes to this project are documented here. The format follows
[Keep a Changelog 1.1.0](https://keepachangelog.com/en/1.1.0/) and this project
adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## Unreleased

### Changed

- Esc opens the pause menu at the plant and resumes on a fresh press.
  Ctrl+C leaves the window open without checking the soil. Choose Quit or
  press Q on the title screen to leave.
- Gamepads come from the kilix host. The game no longer polls them itself.
  The mapping is unchanged, including "Right confirms". A headless run
  still ignores pads.
- Music follows the master and music buses. The sequencer keeps the loop's
  base level, and still re-sends that level after a loop starts, because
  starting a loop resets it. What you hear at the sliders is the same.

- **A new soundtrack.** The four mood loops are rewritten from scratch:
  sixteen bars each instead of eight, slower (54 to 80 bpm), on soft
  voices (a flute-like lead with a slow, shallow vibrato and a quiet echo,
  plucked broken chords, a round bass, and a pad that glides between
  chords) through a gentle lowpass. The 0.2.0 loops used a bright pulse
  lead with a two-semitone vibrato over a running sixteenth-note arpeggio,
  and play-testing called them poor. A growing day is in F major, night is
  a lullaby in A minor, dormancy is a music box in C with a borrowed minor,
  and trouble is E minor over a falling bass.
- The four loops are mixed to within 1 dB of each other, and a change of
  mood fades the old loop out before the next one starts instead of cutting
  it off.
- `make music-bounce` renders each loop to `build/music/<scene>.wav`.
- **Pad buttons** in Settings: "Right confirms" swaps the bottom and right
  face buttons (confirm and back) for pads and players that expect it. It
  is kept in the profile, which moves to v2; a v1 profile still loads,
  with the standard layout.

- **"No hole at the bottom" can no longer be won by doing nothing.** It was
  the easiest star in the game: the cachepot kept the peace lily wet for
  the whole run and its soggy-hours tolerance outlasted the deadline. The
  plant now arrives having stood in the trap for days (110 soggy hours,
  past its 96), so a liner left in the sleeve rots and the run is lost.
  Lifting the liner out, letting it drain and watering it out there wins
  it. The brief and the hint say so.
- The autopilot (the attract mode and the commission tests' caretaker)
  lifts a liner out of a pot with no hole as soon as it finds one there,
  puts it back only after a day out once lifting it says the bottom has
  drained, and no longer waters a pot whose bottom is still sodden.

### Fixed

- Large updates to the greenhouse now reach the displayed image when
  the terminal receives an edit in several pieces.
- Normal exits no longer send redundant frame resets to Kitty. An
  interrupted frame still triggers terminal recovery.
- Saves work when `~/.local/share` is a symlink. The profile test
  reopens the same record through both the linked data home and the
  directory used by an embedding game.
- After the first change of mood the music played about 12 dB too loud:
  starting a loop resets the sequencer's volume to full, and the game only
  re-sent its volume when the settings moved. It now re-sends it on every
  start (`pg_music_player`, tested in `test_music`).
- Starting in a terminal that is still opening its tab no longer fails:
  the graphics probe waits three seconds and runs once more when the
  reply comes late, so `kilix games play` reaches the title screen.
- A terminal without Kitty graphics gets a message instead of a silent exit.

## 0.2.0 — 2026-12-01

The overhaul: from a simulation with a screen to a game.

### Added

- **A title screen** with a menu, the plant you are keeping on the shelf, a
  running star count, and an attract mode: leave it for 25 seconds and the
  game plays a commission by itself until a key is pressed.
- **The Greenhouse**, a second mode: eight timed commissions on a virtual
  clock (Gentle, Brisk or Hurried), each a plant, a pot, a spot and a goal
  (keep it alive, bring it back from collapse, a new leaf, a growth stage, a
  first flower). Scored on how well the plant was kept, with a goal bonus,
  a time bonus and up to three stars; each star opens the next commission.
  It uses the same care model as the plant at home, on its own copy, so a
  commission never touches your plant.
- **Pause** (Esc or q) with resume, settings, help, give up, start again
  and back to the title.
- **Settings**: master, music and effects volume, backdrop (Auto follows the
  plant's spot), plant faces, reduce motion and Greenhouse speed.
- **Records**: sessions, time played, actions, waterings, feeds, leaves seen,
  plants started, commissions played and won, and the best score and stars
  for every commission. Kept in a new `profile.state` beside the save, which
  is fail-soft: a damaged one is replaced with defaults and never stops the
  game.
- **Music**: four original chip loops, one per mood (a growing day, night,
  dormancy, a plant in trouble), synthesized live by the vendored
  chip-sequencer, which was linked in 0.1 but never called.
- **Feedback**: splashes, falling soil, dust and sparkles; a camera shake on
  heavy actions; a bloom flash; a breeze sway; a gradual dusk instead of a
  switch at sunset; and a toast when the plant changes for better or worse.
- **A new interface**: a toolbar of the common verbs with icons, a nameplate,
  a readings card, a notebook with the last answer, an action list with a
  detail pane that says whether each verb is wise right now and why, pickers
  for moving, repotting and the water source, card-based plant and pot
  choosers, and a help card.
- **Mouse support** throughout: hover, click and the wheel, on every screen.
- **Gamepads** in the standalone game: stick or d-pad to move, the face
  buttons to confirm, go back, open the action list and check the soil,
  bumpers to page, start to pause. The game host delivers no pad events, so
  the frontend reads them from the kernel joystick interface through
  kitty-input. The mapping (`pg_pad`) is unit-tested.
- An autopilot (`pg_autopilot`) that plays by the care rules. It drives the
  attract mode and proves in the tests that every commission can be won at
  every speed without one warned action.
- `PLEB_PLANT_SKIP_TITLE=1` starts on the plant screen, as 0.1 did.
- `make screenshots` and `tools/screenshots.py`: the README pictures,
  rendered by the game through `--shot`.
- `make check-art-review-strict`, run by `make release-gate`: art may be
  "pending" review for `make test`, but not for a release.
- Tests: `test_greenhouse`, `test_profile`, `test_shell` (every screen
  driven with keys and the mouse), `test_music`, `test_pad` and
  `test_plant_clip`. The content myth scan
  now covers the new screens' text.
- An interface icon sheet and a greenhouse plate, model-generated and
  recorded in `assets/PROVENANCE.md`. Accepted 2026-12-04, with the
  re-composed bright-corner and kitchen-shelf plates.

### Changed

- A first run opens the plant chooser instead of a default plant.
- The journal and the "while you were away" screens share one layout and one
  heading.
- Interface text folds typographic dashes, quotes and the ellipsis to ASCII,
  since the pixel font has no glyphs for them.
- The music generator reads the mixer's sample rate instead of pinning it.
- The render goldens were re-frozen (119 fixtures).

### Fixed

- Putting a plant back in its sleeve was refused with the reason for lifting
  it out ("not in a sleeve-capable pot"). The two verbs now have separate
  rules and reasons.
- Key releases were read as keystrokes in terminals that report them, so
  one press could act twice.
- There was no way to quit from the keyboard except the terminal's own.
- The bright-corner and kitchen-shelf backdrops cut off the top of the
  plant. Both plates drew their counter 0.70 of the way down, and the plant
  is lifted to stand on it. On bright-corner the canopy went 23 pixels off
  the top of the frame at every growth stage; on kitchen-shelf the tallest
  sprites lost up to 7. Both plates were re-composed with the counter at
  0.80, in the same room and style, and their nudges were re-measured. The
  highest plant pixel on any backdrop is now at least 18 pixels inside the
  frame. `tests/test_plant_clip.c` walks every backdrop, species, stage and
  health row, by day and night and through every spathe state (2688
  placements), and fails if any sprite pixel leaves the stage. It measures
  through `pg_render_plant_extent`, which shares its placement code with
  the draw calls.

## 0.1.0

### Added

- The simulation: a 900 s care tick, a derived watering interval, nine care
  axes, the symptom ladders, and a catch-up engine that credits up to 30 days
  and resolves anything longer as abandonment.
- Transactional persistence with an A/B generation pair, so a crash mid-write
  costs the newest record and never the plant.
- A renderer with a ten-layer stack, a procedural stage for background-off, and
  115 render fixtures with frozen goldens.
- Seven screens, a calendar, a journal, and meters that read in words rather
  than numbers.
- An instruction surface that names competing causes and the observation that
  separates them, checked against a myth blocklist.
- A standalone terminal frontend on the kilix game host.
- A twenty-cue SFX bank generated with integer arithmetic only, byte
  reproducible, with per-cue provenance.
- Three procedural atlases authored at final resolution.
- `docs/EMBEDDING.md` and a tested archive-only embed contract.

### Fixed

- The calendar numbered its cells from the first grid cell, not from the
  first of the month, and at 2x and above its numbers drifted out of their
  cells. Both were kilix-ui bugs, fixed in kilix-ui 0.4.1. The SDK pin moves
  to that fix alone, so pleb-plant-grower and kilix-land still build from one
  SDK commit.
- `pg_graphics_shutdown` released the plant atlases and plates but not the
  four overlay sheets, so a host that zeroed its record afterwards leaked
  them. The embed test now checks every image is released, and
  `make sanitize` covers the render and embed tests as well.

### Not yet included

- The 37 model art generations. They are held behind the owner review gate
  (`make test-art-review`), which is the project's only deliberate hold.
- The kilix-land conservatory, pending that repository's own SDK pointer.
