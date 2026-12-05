# Rocksmith Audio Bridge

![Rocksmith Audio Bridge](.github/images/rocksmith-audio-bridge-banner.jpg)

<br>

A mod for Rocksmith 2014 Remastered that runs inside
[RSMods](https://github.com/Lovrom8/RSMods)' mod framework. Play any song without
retuning, run your own amp sim, record your playing, and practise note by note,
with stable audio on speakers and headphones Rocksmith can't normally use. Everything is controlled from an in-game
overlay.

Formerly RSModsPlus, renamed because the old name was easily mistaken for
Rocksmith+ and its expanded into a suite of features now.

---

<p align="center">
  <a href="https://buymeacoffee.com/cheesewizard">
    <img src=".github/images/buy-me-a-beer-alt-amplifier-v2.png" alt="Buy me a beer" width="200">
  </a>
</p>

<p align="center">
  I build this mod in my own time and I'm currently looking for work.<br>
  If it has helped you, please consider <a href="#support">supporting its development</a>. Thank you
</p>

---

## Demo

https://github.com/user-attachments/assets/1b51d057-285e-4ded-a113-5c25af1f3346

**Features**

- [Stable audio on any speakers](#stable-audio-on-any-speakers)
- [Drop Pedal](#drop-pedal)
- [Speaker Mode](#speaker-mode)
- [Note by Note](#note-by-note)
- [Tone designer](#tone-designer)
- [External amp](#external-amp)
- [Recording](#recording)
- [Mixer](#mixer)
- [Guitar input cleanup](#guitar-input-cleanup)
- [Output switching](#output-switching)
- [Latency readout](#latency-readout)

## Install

1. Close Rocksmith and RSMods.
2. Download `RocksmithAudioBridge-Setup.exe` from the
   [latest release](https://github.com/Cheesewizard/RocksmithAudioBridge/releases).
3. Run it and press **Install**. Accept the Windows admin prompt; it registers
   the Audio Bridge ASIO driver and installs UsbDk, which the Real Tone Cable's
   direct USB read uses.
4. **Restart your PC** when the installer asks. UsbDk only starts after a
   restart; until then the cable still works, but with Windows' usual delay.

The installer includes RSMods (its game DLL and its own settings app), so you do
not need to install RSMods first. Run it again to **Reinstall / Repair** (for example after a Steam
file check) or **Uninstall**. Uninstall asks before removing your settings and
UsbDk, and never touches your recordings.

Requirements: the Steam version of Rocksmith 2014 Remastered on Windows (the
September 2022 build or the Learn & Play edition), and the MS Visual C++
2015-2019 redistributable. Works with a Real Tone Cable, another USB guitar
cable, or an ASIO interface through [RS_ASIO](https://github.com/mdias/rs_asio),
including interfaces whose ASIO driver is 64-bit only.

**ASIO users need RS_ASIO 0.6.1 or newer**; the
[latest release](https://github.com/mdias/rs_asio/releases/latest) is
recommended. Your version is on the first line of `RS_ASIO-log.txt`. To update,
replace `RS_ASIO.dll` and `avrt.dll` and keep your `RS_ASIO.ini`.

### After installing

With Rocksmith closed, open **Rocksmith Audio Bridge** from the Start menu. On
the **Input** page, set **Guitar input** to **Real Tone Cable** or
**ASIO interface** to match how your guitar is connected.

<img src=".github/images/audio-bridge-app-input.png" alt="The Input page of the Rocksmith Audio Bridge app" width="600">

With an ASIO interface, the **Output / ASIO** page shows that the bridge driver
is installed and which interface it is using. **Overview** sums up the whole
set-up at a glance.

The **Audit** page checks the basics for your guitar input (Rocksmith's audio
settings, RS_ASIO or the cable) and offers a fix where it can. If something goes
wrong, **Make bug report** on the **About** page zips your logs and settings and
opens an email to the developer. Every Audio Bridge setting is also on the
**Settings** page; RSMods' own settings stay in the RSMods app.

## The overlay

Press `Insert` in game to open the Audio Bridge overlay (`F9` opens RSMods' own
menu). While it's open, clicks, scrolls and typing go to the overlay, not the
game. Each feature below says which page of it to use. Overlay settings are
saved to `RSMods.ini`. The overlay reopens on the last page you used. To open it
with another key, use General > **Overlay key** (letters and digits are refused,
since they would type into the song search).

Keys can also be changed in the Rocksmith Audio Bridge app, on the **Settings**
page. Upgrading from an earlier version keeps the keys you already had,
including `\` for the overlay.

---

## Stable audio on any speakers

<img src=".github/images/no-audio-output-device.png" alt="Rocksmith's No audio output device error" width="450">

"No audio output device" is the most common reason a fresh Rocksmith install
won't start. The Audio Bridge gives Rocksmith its own input and output devices,
so one badly behaved Windows playback device can't stop the game from starting,
even with no speakers connected at all.

Rocksmith always sees the standard 48 kHz stereo device it expects, and the
Audio Bridge converts to whatever your real speakers or headphones use. So
devices at other sample rates (such as 44.1 kHz) or with surround layouts (such
as 5.1) play without errors or crackling. Sound goes to your Windows default
playback device, or to whichever one you pick in
[Output switching](#output-switching).

**Needs:** nothing with a Real Tone Cable. With an ASIO interface, set the
Audio Bridge driver in `RS_ASIO.ini` (**Set up for me** on the Audit tab can do
it for you).

## Drop Pedal

Shifts your **guitar** to match the song, from -24 to +24 semitones, without
touching a tuning peg. Note detection, the tuner and scoring follow the shift,
and any tone works. In multiplayer each player has their own shift and base
tuning; a player who doesn't need a shift leaves theirs at 0.

To play an Eb song on an E-standard guitar, press `F7` once, then `,` once.

| Action | Player 1 | Player 2 |
|---|---|---|
| Cycle Drop Pedal / Speaker Mode / Off (both players) | `F7` | |
| Shift down / up one semitone | `,` / `.` | `Ctrl+,` / `Ctrl+.` |

**Overlay page:** Drop Pedal. Everything the keys do has a control there too:
**-** and **+** for the shift, **Off / Drop Pedal / Speaker Mode** for the mode,
and **My guitar is in** for the tuning your strings are really in, which is
saved for the next launch. In multiplayer a **Player 2** card sets Player 2's. **Match song** (in the tuner or during a song) sets
the shift that puts your guitar in the song's tuning. The page also holds the
readout and its colours.

## Speaker Mode

Shifts the **song** to match your guitar instead. Made for playing through
speakers, where you hear the guitar itself in the room. The song is
pitch-rendered ahead of time, so there is no added latency. Drop and open
tunings work too: the tuner tells you which strings to retune.

Press `F7` until the readout says `Speaker`, then use `,` and `.` as with the
Drop Pedal.

Speaker Mode is a global setting that only Player 1 can change; in
multiplayer, both players tune to Player 1's tuning. For separate settings per
player, use the Drop Pedal.

## Note by Note

A Riff Repeater practice mode that checks every note you play. Detection
combines the game's own matcher, a raw pitch verifier and a bundled
machine-learning detector, which starts on its own.

- **Flow mode** (on by default): the song keeps playing while you hit the
  notes, and stops at the first note you miss until you play it. The Riff
  Repeater speed is capped to what detection can keep up with.
- **Flow mode off:** the song waits at every note until you play it.

Turn it on in game with the **NOTE BY NOTE** switch in Riff Repeater Advanced
Settings; this menu is the only place to switch it on. The **FLOW MODE** switch
sits just below it.

| Action | Key |
|---|---|
| Emergency skip, if you ever get stuck on a note | `Right Arrow` |

**Overlay page:** Note by Note (settings only: readout, target style and size,
colours, and dragging the on-screen readout into place). The page shows while
Note by Note is switched on.

Choose **Look ahead** as the target style for a tablature window of the whole
song. Drag its title to move it and its edges or corner to resize it; the
window remembers its size, and **Dock to top** pins it across the top of the
screen. Scroll it, or click and drag the notes sideways, to read ahead without
seeking or advancing Note by Note;
**Back to current** follows the current note again. The target Size control
changes the tab text size.
- It shows each phrase at the difficulty you are playing it at, following
  Dynamic Difficulty and the Riff Repeater slider. **Compare with 100%**
  switches to the full chart and **Back to my level** switches back, keeping
  your place in the song.
- Notes are spaced by time, so a fast run reads as a tight group and a rest as
  a gap. Hammer-ons and pull-offs (h, p), slides (/ and \), taps (T),
  fret-hand mutes (x), harmonics (<12>), pinch harmonics (PH) and palm mutes
  (P.M.) are marked.
- Bends rise above the staff with their size (1/2, full), and show a pre-bend
  as a straight arrow and a release as an arrow back down. A note held over
  from the one before is a tied note in brackets, like (7). Vibrato is a wavy
  line over the note, with accents (>) and tremolo picking (slashes) above it.
  Marks above the staff stack instead of running into each other.
- Chord names sit over the chords when the chord changes or a new bar starts.
- Bar lines with measure numbers come from the chart's beat grid, heavier lines
  mark the song's sections with their names (Verse, Chorus), and the Riff
  Repeater loop is shaded. When the whole
  loop fits, it starts at the left edge and stays put on every repeat. Notes you
  have played are dimmed and the current note is highlighted.
- Make the window taller and the tab becomes a page: rows of whole bars that
  fill the window's width, stacked to fill its height. Each row is only as
  tall as its own bends, marks and chord names need. The current note's row
  stays near the top, a loop starts its own row, and the mouse wheel moves a
  row at a time. Dragging the page sideways (or up and down) moves it a row at
  a time too.
- While the window is open, note detection is off: Note by Note holds each
  note whatever you play, so you can read and play over the tab at your own
  pace. `Right Arrow` moves on to the next note. Collapse the window (the arrow
  on its title bar) to play as normal again.
- The colour square on the toolbar picks the highlight colour for the current
  note and the loop from a colour wheel, if the default blue is hard to see.
  The number on the current note switches between white and black to stay
  readable, and **Default** goes back to blue.
- The window never takes the keyboard, so the mod's hotkeys and `Right Arrow`
  keep working while it is open, and the mouse cursor only shows while you use
  the mouse.

Works on guitar and bass arrangements. Bass support is experimental: it uses
the game's own detection with a bass-trained machine-learning model.

## Tone designer

Play through your own VST3 amp sims and pedals instead of Rocksmith's amp. The
plugins run in a separate 64-bit host, so 64-bit plugins work in the 32-bit game
and a plugin that crashes never takes the game with it. Build a chain of up to
8 plugins, save it as a tone, and give songs their own tone that loads when the
song starts.

Works with an ASIO interface and with the Real Tone Cable. With the cable, the
bridge reads it directly over USB through UsbDk when it can, about 10 ms sooner
than the Windows cable input, and uses the Windows input otherwise.

**Overlay page:** Tone designer, Tone designer tab. If a plugin stops responding,
**Restart Tone designer** reloads the last saved chain without restarting the game.
The restart control remains available while a plugin is loading.

## External amp

Play through your own amp sim, such as AmpliTube 5, instead of Rocksmith's amp,
while the game keeps the clean signal for note detection. It shares your
interface with the game, adding one buffer of latency at your interface's
buffer size. When the amp sim closes, the game's amp comes back. The
[Drop Pedal](#drop-pedal) works with it too: the amp sim gets your shifted
guitar.

In the amp sim's audio settings, pick **Rocksmith Audio Bridge ASIO** as both
the input and output device. Set the input channels to **Rocksmith guitar** and
the outputs to **Rocksmith out L** and **Rocksmith out R**.

<img src=".github/images/external-amp-amplitube-setup.png" alt="AmpliTube 5 audio settings using Rocksmith Audio Bridge ASIO" width="600">

**Overlay page:** Tone designer, External app tab (status, return level). The safety
buffer is on the page's Amp link card.

**Needs:** an ASIO interface with the Audio Bridge driver set as the `Driver` in
`RS_ASIO.ini`. **Set up for me** on the settings app's Audit tab can do this: it
backs up your file first, and **Restore** puts the original back. Nothing else
in the mod changes `RS_ASIO.ini` on its own, apart from a fresh install setting
up a file nobody has set up yet (backed up the same way).

## Recording

Record what you play without leaving the game. An audio take saves the full
game mix and your dry guitar together as a pair. A video take saves an MP4 with
the game sound.

The recording is exactly what you hear: the song, your guitar and, with
[External amp](#external-amp), your amp sim's tone. It works the same whichever
playback device the sound goes to. The dry take is your clean guitar, ready to
re-amp later. In multiplayer each player gets their own dry take (`-dry.wav`
and `-dry-p2.wav`), in step with the game mix. Each game launch saves into its own dated folder under
`Recordings` in your Rocksmith folder. Pick another folder on the **Recorder**
page of the Rocksmith Audio Bridge app. For video, the overlay's Record page sets the quality:
**High** (sharpest), **Standard** (about half the size) or **Small** (1080p, for
sharing).

Press `F6`, or the record button on the overlay's Record page. A red REC
indicator shows while recording.

**Overlay page:** Record (audio or video, the record key).

**Needs:** with an ASIO interface, the Audio Bridge driver set in
`RS_ASIO.ini` to record the game mix.

## Mixer

Seven volume faders: Master, Player 1, Player 2, Song, Microphone, Voice-over
and Effects. Player levels change only what you hear, never note detection.
Levels reset when the game closes.

**Overlay page:** Mixer.

## Guitar input cleanup

Fixes a quiet or noisy guitar signal before Rocksmith hears it: make-up gain, a
noise gate that keeps your sustain, a compressor, and an override for
Rocksmith's own noise gate. Works with a Real Tone Cable or an ASIO interface.

The noise gate is a pedal: **Open pedal** shows it as a stomp box over the game
with four dials (Threshold, Decay, Reduction, Attack), a light, a level meter
with the threshold marked on it, and a footswitch. It also cleans the signal the
Tone designer and external amp sims get, and each Tone designer tone can keep
its own gate settings.

In Cable mode, a cable that is not a Real Tone Cable plays through the Windows
default recording device, and the **Input device** picker chooses another one.

**Overlay page:** Input (one tab per player, with a live level meter).

## Output switching

Move the game's sound to another playback device while you play, with no
restart. The change lasts until you close Rocksmith. An optional limiter caps
the maximum volume. ASIO interfaces are listed too, labelled **ASIO 32-bit** or
**ASIO 64-bit**; a 64-bit-only driver runs in a separate 64-bit program and
plays one buffer later.

**Overlay page:** Output.

## Latency readout

The overlay header shows the delay from your guitar to your ears. In ASIO mode
the bridge measures it: it times the game's amp (and the Tone designer or an
external amp sim) with a second of test chirps in the menus, once per interface
and buffer size, and can time your interface itself through a cable from the
headphone jack into the guitar input. Each figure is marked **measured**,
**est.** or **guess**. In Cable mode the game tones figure is a rough estimate.

**Overlay page:** General (Latency card: **Recalibrate**, **Measure the
interface...**). General > Display > **Latency readout** shows a compact one on
the game screen.

---

Everything else (extended range, custom song list titles, toggle loft and the
rest) comes from RSMods and works as
[upstream documents it](https://github.com/Lovrom8/RSMods#readme). The overlay's
General page can also rescan the song list after you add a new song, without
restarting.

## Support

Rocksmith Audio Bridge is free, and I develop it entirely in my own time while
looking for work. If the mod has made Rocksmith better for you, a beer goes a
long way towards keeping it going. Thank you!

<a href="https://buymeacoffee.com/cheesewizard">
  <img src=".github/images/buy-me-a-beer-alt-amplifier-v2.png" alt="Buy me a beer" width="200">
</a>

## Reporting problems

The quickest way is **Make bug report** on the settings app's Rocksmith Audio
Bridge tab. Or report bugs [here](https://github.com/Cheesewizard/RocksmithAudioBridge/issues), not on
the RSMods tracker. A bug in an inherited RSMods feature that also happens on
plain RSMods belongs [upstream](https://github.com/Lovrom8/RSMods/issues).

Attach the logs from `%LOCALAPPDATA%\Rocksmith Audio Bridge\Logs` and `RSMods_debug.txt` from
the Rocksmith folder. With an ASIO interface, also attach `RS_ASIO-log.txt` and `RS_ASIO.ini`. The debug log is locked while the game runs, so quit
first.

## Credits

RSMods is the work of **Lovrom8** and **ffio1**, with contributions from
ZagatoZee, Kokolihapihvi and L0fka.
[RS_ASIO](https://github.com/mdias/rs_asio) by **mdias** makes the ASIO path
possible. [Signalsmith Stretch](https://github.com/Signalsmith-Audio/signalsmith-stretch)
by **Signalsmith Audio** does Speaker Mode's pitch shifting. Full third-party
notices are in [NOTICE](NOTICE).

Code written for this project is MIT licensed ([LICENSE](LICENSE)). RSMods code
remains its authors' property. The trained Note by Note models are not covered by the
MIT License: they are all rights reserved, for use only within Rocksmith Audio Bridge
([MODEL-LICENSE.txt](MODEL-LICENSE.txt)).
