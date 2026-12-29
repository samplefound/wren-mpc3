# Changelog

What changed in each version of Wren for MPC, newest first. It was Render until 0.8. The versions before 0.2 were test builds: they played chords captured from the web app rather than making their own.

## 1.1.2 (2026-12-29)

- **With Full Level on, two pads struck almost together both play.** Before, with Strum Off, the second could stay silent. Chord notes now stop at velocity 126, as the arp's do, so a chord at full force goes out at 126 where it was 127.
- **Turning the arp's Pattern on or off during a strum no longer leaves a note sounding.** It happened about once in a thousand such turns.
- **A Size or Bass you set yourself stays set after a project reopens.** Before, the next turn of Genre moved it. One set to what the genre picks anyway still follows Genre after reopening.
- **A chord held across a pad bank change stops when you let go,** even if you also play the pad that sends the same note on the other bank.
- **Two parts of the MPC can no longer change Wren's settings at the same moment.** Only a test ever forced it.
- **Projects saved on 1.0 to 1.1.1 open on the same chords.**

## 1.1.1 (2026-12-29)

- **Pads keep their SUS, COLOR, FLIP and voicing changes when a project reopens.** Before, a project saved with the top row's dial where it starts lost the changes on pads 13 to 16.
- **Touching a Q-Link on a dial you haven't moved no longer clears pads.** On a row's dial it could clear that row, and on Genre, Size, Bass or Deviation every pad's SUS, COLOR and FLIP. A touch on Genre could also move Size and Bass.
- **Wren's log file stops growing at 1 MB** and starts over.
- **Projects saved on 1.0 and 1.1 open unchanged.** A project that already lost its changes and was saved again can't get them back.

## 1.1.0 (2026-12-28)

- **An arp, on a second tab.** 25 patterns, ten rates from 1/4 to 1/64 triplet, 1 to 4 octaves, a gate, and Hold, the same as Wren's on the OP-1 Field. It is off until you pick a pattern. With the MPC's Timing Correct on, a recorded arp lands on the grid.
- **A new voicing is heard at once.** Turn the main wheel while you hold a pad and the chord changes under your finger. Before, it waited for the next press.
- **Turning a row's dial also puts that row's voicings back,** along with its versions.
- **A new Wren starts on a Tight strum.** Projects you have saved keep the strum they had.
- **Wren's symbol is now a bird,** on the tile in the Sounds browser, on the Track Edit icon and in the page's header.
- **Projects saved on 1.0 open unchanged.** The arp's settings come after the old ones and start switched off.

## 1.0.0 (2026-12-28)

- **First public release.** Chords, controls and saved projects are the same as 0.8.
- **A new page.** Every pad is a bird on a wire, and its color is the kind of chord. The wires are empty until you Learn. The controls are where they were.
- **SUS, COLOR and FLIP leave the main wheel on the pad,** so you can tap a version and go on turning the voicing.
- **New pictures:** Wren's own symbol on the tile in the Sounds browser, on the Track Edit icon and in the page's header.
- **For stock MPCs on MPC OS 3.10.1 or later.** The install for modified MPCs on older firmware is gone.

## 0.8 (2026-12-26)

- **Render is now Wren,** in the instrument list, on the page and on its tile. Chords, controls and versions are unchanged.
- **Its MIDI port is now Wren MIDI Out.** An instrument track or project set to Render MIDI Out has to be pointed at the new name.
- **A project saved with Render won't find it.** Put Wren on the track instead.

## 0.7 (2026-12-15)

- **Render versions: SUS, COLOR and FLIP.** Three touch cells in the page's header step a held pad through other versions of its chord while it keeps sounding, at the velocity you hit the pad. SUS is sus2, sus4, 7sus4 and 9sus4; COLOR keeps the chord's own third (plain, 6, add9, 7, 9); FLIP takes the other third. Let go and the pad keeps its version. The versions are Found OS's own, made by the same code.
- **A note out of the key is named on the pad**, after a middot: `A7 · C#`. The color bar follows the version's kind.
- **A row's dial puts that row back as dealt; Genre, Size, Bass and Deviation put every pad back.** Every pad's version is saved with the project.
- **Projects saved on 0.6 open unchanged.** The new settings come after the old ones, and with no version set every pad plays exactly what 0.6 played.
- **A tile of its own in the Sounds browser,** indigo pads under RENDER, and **an indigo icon on the Track Edit button,** where MPC drew a plain gray tile with the name.
- Not yet tried on an MPC.

## 0.6 (2026-11-22)

- **The KEY section is rebuilt around Learn:** a Learn button, with its progress in the box under it; Key, Scale and Bank as read-outs Learn fills in; Octave as before.
- **Nothing plays until something is learned.** The pads, their bands, Key, Scale and Bank are blank until then.
- **Render follows the pad banks.** Play any pad but the four corners on another bank and Render reads from there; Bank shows pad 1's note on the bank it reads. In 0.5 a learned layout read only the bank it was learned on.

## 0.5 (2026-11-22)

- **The pads work in any key.** Set Pad Perform to your key and scale, turn the new **Pads** dial to Learn and play pads 1 to 8: Render reads the layout from those eight notes, sets its own Key and Scale to match, and saves the layout with the project. Before, Pad Perform had to stay on C major, and in any other key every pad played another pad's chord.
- **The Pads dial** takes the Key bank's free fourth slot and shows the layout the pads are read in.

## 0.4 (2026-11-12)

- **A new page, in the look of Generate for MPC:** square cells on paper, the pads as hairline cells with their chord class as a bar across the top and their number printed in them, and solid indigo knobs, evenly spaced, with no red box around them. Controls, Q-Link banks, chords and saved projects are unchanged.

## 0.3.2 (2026-11-12)

- **Touching a knob brings its Q-Links under your hand.** The Q-Links switch to the bank that holds the knob you touched, as on Akai's own plugins; before, they stayed on the last bank until you stepped through with the Q-Link button.

## 0.3.1 (2026-11-12)

- **Built for MPC OS 3.10.1's plugin support:** a folder for `VST2 Plugins`, with a 64-bit build for the MPC Live III and XL beside the 32-bit one. Chords, controls and the page are unchanged.
- **Render no longer needs the MIDI library just to load.** It opens the library when it starts; where the library is missing, Render still loads and sends nothing.

## 0.3 (2026-09-29)

- **Strum plays like a hand.** One sweep across the chord whatever its size, from Tight to Roll. It speeds up as it goes, runs faster the harder you hit, leads with its first note, keeps the inner voices under the bass and the top, and varies a little every strike. It replaces an even gap between every pair of notes, which sounded mechanical.
- **Octave has three settings, -1, 0 and +1, a full octave apart.** The two highest settings did almost nothing, because the chords are held inside a fixed range. 0 now sits an octave lower than it did in 0.2, so a project saved on 0.2 can reopen an octave away.
- **Licensed under PolyForm Shield 1.0.0**, with a README for anyone installing it.

## 0.2 (2026-09-29)

- **The web app's own chord engine**, ported to C and checked against the web app chord for chord. Every control does what it says, Scale and Key included.
- **One Rows dial per row of pads.** With all four at their first position, the grid is exactly one press of Generate on the web app; turning a dial steps its row through the next different progressions.
- **Genre sets Size and Bass to its own**, as the web app does, until you set either yourself.
- **A pad's voicing reaches an exact octave** each time it has moved as many inversions as the chord has notes, over a bass note too.

## 0.1.3 test build (2026-09-29)

- **Strum, Direction and Humanize**, with the web app's numbers.
- **Letting go of a pad stops what is sounding**, and notes still waiting in a strum play out, each held as long as the pad was. Striking the pad again cancels what the last strike had waiting.
- The log records every note a pad sends.

## 0.1.2 test build (2026-09-29)

- **The pads are read right when MPC's pad layout moves.** A new project starts the layout at note 48 and it moves two octaves at a time, so Render reads each pad by its place in the layout. The four corner pads follow the position last seen.
- Letting go of a pad stops exactly the notes its press started.

## 0.1.1 test build (2026-09-29)

- **The pads are read as MPC sends them on a plugin track**: C major upward, one white key a pad. 0.1 guessed a chromatic run, so every press played another pad's chord.
- The guard against Render's own output coming back in matches velocity too, since the chords share the pads' note range.
- One click of the main wheel moves a pad's voicing one inversion.

## 0.1 test build (2026-09-29)

- **The first test build**: the page with live chord names and colors, tap-and-wheel voicing, pads in and chords out through **Render MIDI Out**, and a guard against its own output looping back in. It played ten grids of chords captured from the web app.
