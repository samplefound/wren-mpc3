# Wren × MPC

Finds a voice for every chord.

![Wren's page: sixteen pads, each with a bird on a wire over its chord's name, a dial beside each row, knobs for the chords and how they play, and Learn with the key it read](https://raw.githubusercontent.com/samplefound/wren-mpc3/main/docs/page.png)

Sample Found's [Wren](https://samplefound.com/wren) chord generator, running inside an MPC as a plugin. Its sixteen pads hold four chord progressions, one to a row, and pressing a pad on Wren's track plays that pad's chord on any keygroup or plugin instrument on the MPC. The chords come from the web app's own engine, ported to C and checked against the web app chord for chord: seven genres, nine scales, triads to ninths, slash-chord basses and voice-leading. An arp on the page's second tab plays a chord's notes in turn. Wren makes no sound itself. It plays whatever instrument you point it at, with a strum and a humanize of its own.

It runs on a stock MPC with MPC OS 3.10.1 or later: switch on two preferences and copy one folder.

## Before you start

- **Not affiliated with, endorsed by or supported by Akai Professional, inMusic or Steinberg.** MPC is a trademark of inMusic Brands. VST is a trademark of Steinberg Media Technologies GmbH.
- **Plugins run inside the MPC's own software, so a plugin that crashes takes the MPC with it.** Save your project before you try one.
- **A firmware update may stop it working**, and nothing here can promise otherwise.
- It comes as is, with no warranty, as the license says.

## What it needs

- **An MPC on MPC OS 3.10.1 or later.** Wren 1.1.2 was tested on an MPC Live III on MPC OS 3.11.0, which takes the 64-bit build. The 32-bit build is in the same folder, for the MPC One, One+, Live, Live II, X, Key and Force. An earlier version, 1.1.0, ran on an MPC One+ on 3.11.0, and 1.1.2 hasn't been tried there yet. No other model has been tried. The MPC Sample loads effects only, so Wren does not run on it.
- An instrument for Wren to play: a keygroup program, or a plugin instrument, on a track of its own.

## Install

1. From the [Releases](https://github.com/samplefound/wren-mpc3/releases) page, download `Wren-<version>-mpc-sdk.zip` and unzip it. It holds one folder, `Sample Found - VST - Wren`. To check the download first, put the `.sha256` file beside it and run `shasum -a 256 -c Wren-<version>-mpc-sdk.zip.sha256`.
2. On the MPC, **Preferences > Enhancements (Beta):** turn on **Enable Enhancements** and **External Plugin Support**.
3. Copy the whole folder into a folder named `VST2 Plugins` at the top of one of the MPC's drives. Two ways to do that:
   - **A USB stick or SD card:** on a computer, make a folder named `VST2 Plugins` at the top of it and copy Wren's folder in. Put it in the MPC and leave it in, since the MPC loads Wren from there. On an MPC One+, Wren 1.1.0 was tested from a USB stick formatted as FAT32, with the files copied to it over the network, and it loaded again after the One+ was switched off and on. Copying them on from a computer and using an SD card haven't been confirmed here. If Wren isn't listed or won't load, try the internal drive. Akai's guide says the MPC's own file browser can copy the folder across, which is untried here too.
   - **Over the network, the way Wren was tested on the Live III:** this needs some experience with SSH, so use a stick or card if you have none. Turn on Akai's developer mode ([Akai's guide](https://github.com/inmusic-software/mpc-plugin-builder-sdk/blob/main/docs/install-and-test.md) says how) and copy the folder to `/nvme/VST2 Plugins`, the internal drive of a Live III. Developer mode lets anyone on the same network into the MPC with no password, so use a network you trust and turn it off afterward.
4. Save your project and restart the MPC. New plugins are listed only after a restart, in the plugin browser under **External Plugins**.

**If the MPC software crashes,** MPC OS 3.11 switches enhancements off. Turn **Enable Enhancements** and **External Plugin Support** back on before opening a project that uses Wren.

## Updating and removing

If you reopened a project in 1.1.0 and pads 13 to 16 lost their changes, don't save over it. Close it without saving, update, then open it again.

**To update:**

1. **Save your project.** The next steps close it, and anything unsaved is lost.
2. **If Wren is on a USB stick or SD card,** turn the MPC off and take the stick or card out. On a computer, delete the old `Sample Found - VST - Wren` folder from `VST2 Plugins` and copy the new one in. Put it back and turn the MPC on. If Wren isn't listed then, see step 3 of Install.
3. **If Wren is on the internal drive,** open a new, empty project so the MPC isn't using Wren. Delete the old folder, copy the new one in, and restart the MPC. Don't copy over the old folder while a project with Wren in it is open, since that could crash the MPC's software.

To keep the old version, move its folder somewhere outside `VST2 Plugins` instead of deleting it.

**To remove Wren,** first record any chords you want to keep, in every project that uses Wren, since they can't play once the folder is gone. Then follow the steps above without copying a new folder in. What the MPC shows when it opens a project that used Wren hasn't been tested. Save that project under a second name first, and don't save over the original while Wren is missing.

## Setting it up in a project

1. Put **Wren** on a track of its own. Leave its **MIDI Input** off **Wren MIDI Out**, so it never hears itself, and leave its **MIDI Send** empty: Wren reaches the instrument through its port, and a MIDI Send would also hand the instrument the single note each pad sends.
2. **Menu > Preferences > MIDI / Sync:** turn **Track** on for **Wren MIDI Out**. It only appears once Wren is on a track.
3. On the instrument's track, set **MIDI Input** to **Wren MIDI Out** and **Monitor** to **In**.
4. Set **Pad Perform** to your song's key and scale (the Pad Perform icon in the Track section of Main), and its type to **Notes**. A new project can open on Chromatic, which Wren doesn't read.
5. Select Wren's track, tap **Learn**, and play pads 1 to 8 (the bottom row left to right, then the row above it) (see below). Until then the pads are blank and play nothing.
6. Play the pads. Each plays the chord its pad shows on screen.

## The pads

A pad sends a note, and which note depends on MPC's **Pad Perform**, one setting for the whole project. A plugin cannot read it, so Wren has to be told, and **Learn** is how. Until something is learned, the pads are blank and play nothing, and Key, Scale and Bank read blank.

1. Set Pad Perform to your key and scale first, with its type on Notes. On Chromatic, Learn answers `Again from pad 1` after the eighth pad, however often you try.
2. Tap **Learn** (bottom right, under Key). It turns white and reads **Learning**, and the line under it reads `Play pads 1-8`.
3. Play pads 1 to 8 (the bottom row left to right, then the row above it). They play nothing while Wren listens, and the line counts them.
4. On the eighth, Learn goes back to an outline with `Learned` under it, **Key** and **Scale** show the key and scale Wren now plays in, **Bank** shows pad 1's note (`Pad 1: G#2`), and every pad plays its own chord. The layout is saved with the project.

**Start at pad 1.** Any eight pads in a row climb a scale, so a sweep from pad 2 is read as a different key one pad over, and Key and Scale are where that shows. A press lower than the one before starts the count again. If the eight do not fit, the line says why: `Unknown scale` for a scale Wren does not have (it has Major, Natural minor, Dorian, Phrygian, Lydian, Mixolydian, Locrian, Harmonic minor and Melodic minor), `Again from pad 1` for anything else.

**Wren follows the pad banks.** Each bank starts on the root two octaves above the last; play any pad but the four corners (pads 1, 2, 15 and 16, whose notes are the next bank's first two) and Wren reads from that bank, and Bank shows pad 1's note there. A project that reopens on another bank follows the same way. **Learn again after changing Pad Perform's key, scale or octave.** Its octave buttons move every pad one octave, which Wren cannot tell from a different pad. Keep Pad Perform's type on Notes, since on Chromatic a Wren that has learned plays the wrong chords or nothing.

A note outside the layout, such as a black key in a major key, plays nothing.

Each pad on the page shows its chord's name under a bird on a wire, and the bird's color is the kind of chord: red for major, light blue for minor, purple for dominant, orange for sus, green for augmented. Before you Learn, the wires are empty. **Tap a pad on the screen and turn the main wheel** to change its voicing: each click is one inversion, and a full turn of them (as many clicks as the chord has notes) is exactly an octave. The name shows how far it has been moved. Turn it while you hold the pad and you hear each voicing as it changes.

**The main wheel turns whatever you last tapped on the screen.** After tapping a knob or Learn, tap the pad on the screen again before you turn the wheel, or the voicing won't change. Playing the pad doesn't select it. SUS, COLOR and FLIP leave the wheel on the pad.

## Versions: SUS, COLOR and FLIP

The three cells in the middle of the page's header, **SUS**, **COLOR** and **FLIP**, step a pad through other versions of its chord.

1. Hold a pad.
2. Tap **SUS**, **COLOR** or **FLIP** on the screen. The chord changes while you hold the pad, played again at once at the velocity you hit it. The cell fills, with a square for each version it has and the one playing lit.
3. Tap the same cell again for its next version. After the last, the pad goes back to the chord Wren dealt, and the next tap starts again. Another cell starts at its own first.
4. Let go. The pad keeps its version and plays it from then on.

The three families:

- **SUS**: sus2, sus4, 7sus4, 9sus4.
- **COLOR**: the chord's own third, as plain, 6, add9, 7 and 9 (on a degree whose seventh is major, the 7 and 9 are maj7 and maj9).
- **FLIP**: the other third, so a minor chord turns major and a major one minor, as plain, 6, 7 and 9.

A family skips the chord Wren dealt, so it has three or four versions (COLOR always four). A version keeps the root and fifth where Wren put them and the register, moves a slash chord's bass with its note (Dm7/F becomes Dsus4/G), and moves as few notes as it can. It is a true chord shape, so it can hold a note outside your key: the pad names that note after a middot, as in `A7 · C#`, a reminder of a passing note for a melody. The bird's color follows the version's kind.

While you hold a pad, each cell's word and squares light up in blue, a square for each version that family has for the pad's chord. With several pads held, a tap changes the one you pressed last while you still hold it, and otherwise the lowest-numbered pad held. With no pad held, a tap does nothing.

What puts versions back:

- A row's dial: turning it puts that row's four pads back as Wren dealt them, their voicings included.
- Genre, Size, Bass and Deviation: each deals every row again and puts every pad's version back. Voicings stay.

Every other control keeps them, Learn included. Each pad's version is saved with the project.

## The arp

The page has a second tab, **Arp**, with the same pads and rows. The arp is off until you pick a pattern. With a pattern picked, a held pad plays its chord one note at a time instead of all together.

| Control | What it does |
|---|---|
| Pattern | Off, then 25: Up, Down, Up Down and Down Up, the last two also with their ends repeated; Random; Thumb and Pinky, which keep coming back to the lowest or highest note, four of each; Skip, which jumps over notes, four; Converge and Diverge, from the outside in and the inside out, and one after the other; As Played and its reverse, in the order the pads went down |
| Rate | 1/4 to 1/64, each also as a triplet |
| Octaves | 1 to 4: the pattern climbs through copies of the chord an octave apart |
| Gate | 5% to 100% of a step: how long each note is held |
| Hold | A button: the chord keeps playing after you let go. Press another pad and that chord takes over. The MPC's Stop doesn't end it; tap Hold again to stop |

- **While the sequence plays, the arp keeps to its grid.** Stopped, it starts with the pad you press and runs at the project's tempo.
- **Several pads held** give the arp all their notes, up to 16 different ones.
- **SUS, COLOR, FLIP and a new voicing** change what the arp plays while it runs.
- **The four knobs are on Q-Link bank 2 while the Arp tab is up,** and the rows stay on bank 1. Hold is touch only.
- **Turn on the MPC's Timing Correct to record the arp on the grid.** The MPC applies it to Wren's notes as it records them, so the take lands on the grid.

## The controls

The first tab, in the same look as Frank × MPC, on four Q-Link banks. The Arp tab's are under The arp, above.

| Control | Q-Link bank | What it does |
|---|---|---|
| Rows | 1 | One dial per row of pads, beside it. With all four at their first position, the grid is exactly one press of New chords on the web app; turning a dial steps its row through the next different progressions the web app makes, 20 positions. A narrow setting has only a few, and past the last they come round again |
| Genre | 2 | Ambient, Gospel, House, Lo-fi / Boom Bap, Neo-Soul / R&B, Pop / Rock, Trap. Each has its own progressions, chord vocabulary and voicing, and sets Size and Bass to its own until you set either to something else yourself, which stays set when you open the project again |
| Size | 2 | Triad, 7th or 9th |
| Deviation | 2 | Tight, Balanced or Loose: how far the chords stray from the genre's signature shapes |
| Bass | 2 | Off, Root, or Chord tone, which makes slash chords |
| Humanize | 3 | Mechanical to Drunk: each note a little late and a little louder or softer, by a random amount |
| Strum | 3 | Off, Tight, Medium, Wide or Roll: one sweep across the chord that speeds up as it goes, runs faster the harder you hit, leads with its first note and keeps the inner voices under the bass and the top, and varies a little every strike. A new Wren starts on Tight |
| Direction | 3 | The order of the strum: Up, Down, Outside-in, Inside-out or Random |
| Voice-lead | 3 | On moves each chord in a row the shortest way from the one before |
| Learn | | A button: tap it and play pads 1 to 8 to read Pad Perform's layout (see The pads). The line under it shows its progress |
| Key, Scale | | Read-outs: the key and scale Wren plays in, filled in by Learn |
| Bank | | A read-out: pad 1's note on the pad bank Wren is reading |
| Octave | 4 | -1, 0 or +1: gets you in the ballpark, and a pad's voicing does the rest |
| SUS, COLOR, FLIP | | Touch only, in the header: hold a pad and tap one to step that pad through other versions of its chord (see Versions) |

Every setting, pad voicings and versions included, is a plugin parameter, which MPC saves with the project. In 1.1.0, a project saved with the top row's dial at its starting place lost the voicings and versions on pads 13 to 16 when it reopened. It sends on MIDI channel 1, at the velocity you hit the pad, up to 126. Letting go stops the chord, and the arp too unless Hold is on; a strum still rolling out finishes, each late note held as long as you held the pad. Touching a Q-Link without turning it changes nothing.

## Recording

Wren plays live, so record the instrument's track to keep chords you like. Wren's pads only play while Wren's track is selected, so the instrument's track has to stay armed while it is not the selected one:

- **Menu > Preferences > Sequencer, set REC ARM BEHAVIOR to Multi.** On Single, MPC's default, selecting a track arms it and disarms every other, so playing Wren's pads moves the arm onto Wren's track and the chords never reach the instrument's.
- **In the Track Mixer**, turn the instrument track's record button on and Wren's off. Set the instrument track's **Monitor** to **Auto**, and record-arm becomes the switch: armed, the track plays Wren live so you can audition and record; disarmed, it plays what you recorded and ignores Wren.
- **Select Wren's track, press Rec, then Play,** and play the pads. The chords land on the instrument's track.
- **Timing Correct applies to what you record.** Turn it on to put an arp's notes on the grid, and off to keep the roll of a strummed chord as you played it.
- **When you have the take, set the instrument track's Monitor to Off** so the recorded chords play. On **In**, the setting you play live with, the MPC plays only what comes in and the recording stays silent. Set it back to **In** or **Auto** to play Wren through that track again.

## Limits

- **Its MIDI port is not an official Akai route.** MPC OS discards the MIDI a plugin sends the usual way, so Wren opens a port of its own. That port has worked on a stock MPC Live III on MPC OS 3.10.1 and 3.11 and a stock One+ on 3.11, and a later update could close it.
- **Two Wrens have a MIDI port each.** They are named in the order they load: `Wren MIDI Out`, then `Wren MIDI Out 2`. If you remove the first, the second takes the name `Wren MIDI Out` the next time the project is opened, so set its instrument track's **MIDI Input** to that.
- **Octave +1 does little on House**, which already sits its chords high.
- **Strum, humanize and the arp land on MPC's audio blocks,** a few milliseconds apart, rather than on the exact sample.
- **Wren drops what looks like its own output coming back in**, to stop a loop feeding itself: a note arriving within 60 ms of Wren sending the same note at the same velocity. A real press that matches both is dropped too. Wren never sends a note louder than 126, so a press at 127, which is every press with Full Level on, is never taken for one of its own. With Wren's own track set to take its own port on a Live III, each pad still played its chord once and stopped.
- **Pads are read from Pad Perform's Notes layout**, in one of Wren's nine scales, and only after a Learn. Chromatic, chord and progression layouts are not read.
- **A version's name can be wider than its pad.** A version that names notes out of the key can be, about one version in twelve at the starting dials. A name is also held to the 23 bytes of text MPC is given, so on the rare chord with four notes out of the key, the last one named can be left off.

## Building it yourself

A release comes built, so this is only for changing the source. It needs Docker. The page's fonts, Oswald and IBM Plex Mono, are in `fonts/` with their OFL licenses.

```bash
vst/build.sh
```

That runs an offline test under ASan and UBSan (every note of every pad checked to be in its key and scale, the MIDI in and out, the strum, the arp), then builds for both kinds of MPC and writes the finished folder to `vst/build/VST2 Plugins/Sample Found - VST - Wren/`.

On a Mac, with `RENDER_HTML` set to a saved copy of `https://samplefound.com/apps/wren`, it first runs the web app's own chord generator from the same seeds as the C engine and requires every chord to match (notes, name, numeral and class). Without them the build skips that check.

The chord tables in `vst/engine_data.h` are read out of that page by `python3 tools/extract_engine.py`, run only on purpose: new tables change which chords every Rows position gives, so a saved project would come back on different chords.

## Issues and pull requests

**Pull requests are not being accepted yet.** The bug report form is for bugs you can make happen again and for security problems. It asks for your MPC, its firmware and, if you can reach it, Wren's log, which is `/tmp/render-vst.log` on the MPC. Reports are read, and a reply isn't promised.

## Credits

Art direction by Worn PK, drawn with Claude.

Wren's MIDI reaches the MPC through a port of its own, a method proved in sd88me's [Open MPC](https://github.com/open-mpc/mpc-vst-plugins) project. Before Akai's own plugin support, NoQuestion and dustyslices first described loading plugins on MPC OS, on MPC-Forums. Early versions were tested on bonsaipanda's SSH firmware image, with SSH tools by TheKikGen.

## License

[PolyForm Shield 1.0.0](LICENSE.md). In plain words: use it for anything, including music you sell; change it for your own use; pass copies on with the license attached. What it does not allow is providing a product that competes with it, paid or free: no reselling it, no repackaged fork, no port of the engine into another tool. The license text is what governs.

Chords and progressions you make with it are yours.

The Sample Found name, its mark and Wren's glyph are not covered by the license.
