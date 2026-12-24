# Firmware extensions

Use `<opxy/extension/Extension.hpp>` and [symbolic hook points](architecture.md).
Treat extension contracts separately from the machine version range. Check
the hook and firmware profile when updating an extension. See the
[prototype workflow](#local-platform-extensions) for unmerged SDK changes.

Extensions change how the OP-XY itself behaves: recording, controls, the
sequencer. Extensions observe firmware events and act through stock. Dedicated
audio adapters can also process monitored input or the master mix. Like
machines, extensions live in repositories of
their own and reach builds through the catalog
in `catalog/extensions/` (see [Capture](../catalog/extensions/capture.json)). Capture is the first,
in [open-xy-core-machines](https://github.com/etcetc000/open-xy-core-machines/tree/main/extensions/capture), and the worked example for the next.

An extension is ordinary C++17 compiled into the firmware. It has no firmware
addresses, assembly, platform conditionals or OS headers. The SDK installs each
authenticated hook once and forwards stock input unchanged. This interface is
experimental and source-level; it is not a dynamic loader or binary ABI.

## How the SDK exposes the firmware

Three layers, kept apart:

1. **Patch sites** are private and belong to one OS release: the hooks in
   [`profiles/opxy-1.2.1.json`](../profiles/opxy-1.2.1.json). The SDK owns every
   site, each exactly once; the build rejects two edits that overlap. No
   extension or machine patches the firmware.
2. **Events** are public and outlive an OS release: the callbacks of
   [`Hooks`](../sdk/include/opxy/extension/Extension.hpp). Each extension hook in the
   profile lists the events it feeds (`events`); the build checks every hook
   names known events and every event has a site. An OS port moves the sites;
   the events stay.
3. **Subscribers** are extensions and, later, machines. They take events and
   filter them; they never see a site.

### Name an event by where it happens, and by its scope

"Note on" is ambiguous: a note passes several stages, each its own event.

| Stage | Happens when | Event |
| --- | --- | --- |
| Input | A key or MIDI note arrives, before recording and the sequencer | `recordable_note_on` and `selected_note_off` (selected track only); `input_activity` (any track, optionally with note details) |
| Sequencer | A pattern step plays | Not exposed |
| Track | Live and sequenced notes reach a track, before its instrument | Not exposed |
| Voice | The instrument starts a voice | A machine's voice callbacks |

An event's name says what it delivers. `recordable_note_on` is not every note
on: it is a live onset stock accepted for recording, on the selected track,
while playing. A subscriber that wants a narrower scope filters; one that needs
a wider scope widens the event (below), never adds a nearby site. The same
holds for time (transport, GUI tick), controls (queued keys, keyboard keys,
encoder edits, page keys) and the project lifecycle (loading, starting a new
project, saving); of these, only queued keys are exposed.

Adjacent sites are still separate sites. The controller update behind `context`
follows stock's GUI tick in the same main loop; a GUI-tick event would be a site
of its own beside it.

### Access: observe, transform or claim

| Access | Rule | Here |
| --- | --- | --- |
| Observe | Read-only; every subscriber, in collection order | Every event |
| Transform | One ordered chain that may change or drop the event | None yet |
| Claim | One owner per build; a second claimant fails the build | `record_double_tap`; the `monitor_input` action also has one owner |

### Thread and host

Each event runs on one thread: audio, GUI and controller, or project load and
save. All current events run on the controller path. A subscriber is either
firmware-wide, as an extension, or hosted by a machine on a track, which
filters to that track for it.

### Four kinds of interface

| Kind | What | Here |
| --- | --- | --- |
| Events | Something happened | The `Hooks` callbacks |
| Actions | Change something through stock | `Actions::insert_notes`, `Actions::replace_notes`, `Actions::checkpoint`, `Actions::notify`, `Actions::monitor_input`, `MotionActions::launch_pattern` |
| Surfaces | Add to the screen | None for extensions yet: menu rows, pages, overlays |
| Saved state | Data kept with a project | None for extensions yet |

An event says something happened; an action asks stock to do something. Sending
a note to a track, clearing a pattern or changing a parameter is an action, not
an event. A feature that needs a kind with nothing here yet (a setting the user
chooses, saved state, note input for effect machines) starts with an SDK pull
request for that interface, which the feature then uses.

## Events

Callbacks run synchronously on the controller path, in collection order. Keep
them bounded: no allocation, blocking, I/O or logging. Borrow event references
only for the callback. The SDK does not sandbox native code.

| Event | Delivers | Sites |
| --- | --- | --- |
| `context` | Project, pattern, selected track, length, scale, quantization and play state, and whether its pattern is `editable` and its live notes `recordable` (not while the recorder is in a step or sample workflow). Also the live `grid`: the current scene's pattern per track, each track's pattern count and which patterns hold notes. Also `transport`: advisory tempo, 96-per-quarter ticks and play state. Before every other event | Controller update, Stop |
| `recordable_note_on` | A live onset stock accepted for recording, on the selected recordable instrument track, while playing; with stock's pickup position and collision radius | Live onset, accepted-note bookkeeping |
| `selected_note_off` | A live release on the selected track, playing or not; may have no preceding onset | Live release |
| `recording_tick` | The selected track's scaled Q8 recording time, while playing and recordable; a discontinuity asks the subscriber to discard timing | Recorder tick |
| `input_activity` | Any live note input, accepted or not, on any track; for cancelling gestures. A detailed subscriber receives track, integer note number, velocity and press/release, including while stopped | Live onset and release |
| `queued_control` | A queued key (not keyboard keys 26–49) after stock handled it or the SDK consumed a registered chord, with a microsecond time. `accepted`: stock took it as input, or the chord was accepted; `unmodified`: no other key or Shift held. `modifier` is the chord's modifier key, otherwise `keys::none`. Key numbers are in `keys` | Key queue |
| `motion` | Three signed stock motion channels and a monotonic microsecond time, plus live input-monitor status and scoped actions; once after each stock controller update, playing or stopped | Existing controller update |
| `usb_host_ready` | Once, while the stock USB host stack starts and before any device is enumerated: add USB host class drivers to the `Registry` ([USB host drivers](#usb-host-drivers)). Not on the controller path | Host stack start |

Project and pattern IDs are opaque equality tokens. Lengths use pattern ticks;
scale 1 has 480 ticks per step. Stock's pickup gives negative positions near
pattern zero. Quantization belongs to stock playback; subscribers must not
invent a second grid conversion. Sequenced notes and step entry are not live
onsets.

`with_input_activity` accepts either the existing `void()` callback or
`void(const InputActivity&)`. The detailed form reports the note identifier
passed into the stock live-input path; release velocity is zero. It does not
read a pitch-wheel value or report the sounding frequency, and does not promise
that an earlier stock input stage has not transformed the note. It observes
input even when stock later rejects it. It cannot suppress or reroute the note.
Passing `nullptr` clears both input-activity callbacks.

## USB host drivers

Experimental, OS 1.2.1 only. The stock host stack matches each enumerated device against a
list of class drivers; an extension that takes `usb_host_ready` adds drivers to that list
([`opxy/extension/UsbHost.hpp`](../sdk/include/opxy/extension/UsbHost.hpp)). A `Driver` has a name, a table of
`Match` entries (the fields the stack compares: device or interface class, subclass and
protocol, vendor and product ID), a `probe` and an optional `remove`. At most two drivers
are added per build.

The stack tries a device's configurations in order and keeps the first for which a probe
returns non-zero, so a driver for a standard class (say CDC-ECM, which an RTL8153
adapter offers as its configuration 2) needs no code to select it. A probe that returns 0
declines, and the stack goes on as it would without the driver.

`probe` and `remove` run on the host stack's task, not the GUI's: no allocation or file
I/O. `Services::log` writes to the device's own log (the `logs/` file it starts at each boot,
visible over MTP), tagged `usb_host_ext`. `Services::control` (a control transfer on the
default pipe), `set_interface` and `transfer` (one bulk or interrupt transfer) block until the
device answers; a copy of the `Device` that `probe` received stays usable with them, from any
task, until `remove` runs for it. How the stack works is in
[the firmware contract](abi-1.2.1.md#usb-host-drivers).


### Subscribe to motion

Set `"motion": true` in `extension.json` and export a separate
`extern constexpr MotionHooks motion_hooks = {observe, nullptr};` in
`opxy::extensions::<id>`. Keep the ordinary `hooks` export, even if it has no
other subscriptions. The SDK calls the motion observer after each stock
controller update, including while stopped.

```cpp
void observe(const Motion& sample, const InputMonitor& monitor,
             const MotionActions& actions);
```

The sample contains three signed channels, a monotonic timestamp in
microseconds, and a validity flag. Motion alone selects no audio processor or
monitor hooks. A motion observer can ignore the monitor status and actions.
An extension that declares the exclusive `monitor_input` action can supply
its monitor text as the second member of `MotionHooks`. The motion action table
has no note-edit or popup actions. Its other action is `launch_pattern`.

### Pattern launch

`launch_pattern` declares `event: "motion"` and is not exclusive. It lets a
motion extension launch an existing pattern like a session clip:

```cpp
bool ok = actions.launch_pattern(context, track, pattern);
```

It follows the same rules as the MIDI CC pattern grid:

- The track must hold the pattern. The action refuses a pattern at or past
  `Context::grid.counts[track]`; it never creates a pattern.
- The launch changes the current scene's pattern on that track. The screen does
  not move and transport does not stop or restart. Stock's paste releases the
  old notes and plays the new pattern from the current clock position.
- The project must be loaded, and the context must still be current. Calls
  outside a motion callback, or with an old `Context`, return false.
- A pattern already assigned to the track returns true and changes nothing.

The SDK does not schedule launches. Extensions read `Context::transport`:
`ticks96` advances 96 per quarter note while `playing`, so one 4/4 bar is 384
ticks. Wait for the next bar line, or launch at once while stopped. The action
calls stock's pattern paste, then refreshes and publishes that one track.

## Claims and actions

[`profiles/extensions.json`](../profiles/extensions.json) holds the registry: the
SDK's claims and actions. Each extension's `extension.json` lists those it uses.

- **A claim** is an exclusive control on one key: a `label` the site shows and
  the `key` it governs. One owner per build; two extensions with the same claim
  cannot be built together, and the site will not offer both. The owner
  recognizes its gesture itself; the shared
  [`DoubleTap`](../sdk/include/opxy/extension/DoubleTap.hpp) helper handles taps, holds,
  repeats and timeouts on any key without delaying stock controls.
  `record_double_tap` is capture's.
  A claim may declare `chords`, the queued keys used with its `key` as a
  modifier. The SDK defers that modifier's press on normal performance screens.
  A matching chord bypasses stock and reports its modifier in `Control`;
  repeats are suppressed and releases stay balanced in either order. An unused
  modifier tap replays on release; another combination replays the modifier
  before its next key. Shift, extra held controls and modal screens keep stock
  dispatch. With no owner selected, there is no deferral. The
  `metronome_checkpoint` claim owns Metronome + plus/minus/Record.
- **An action** is permission to change stock state. The runtime grants an
  extension's actions inside its `queued_control` callback for a key it claims,
  once stock accepted the event; an action's `requires` limits that to one
  claim, and without it any claim its holder owns grants it.
  - `edit_notes` uses the `record_double_tap` claim by default. In SDK 2.x,
    set `noteEditClaim` in `extension.json` to select another claim in your
    `claims` list. Only its owner can edit notes when that claim fires.
    Include `edit_notes` in `actions` to use `Actions::insert_notes`
    (add beside the existing notes) and `Actions::replace_notes` (clear the
    track's notes, then add), on any instrument track whose pattern is
    editable. The SDK checks the caller's context is still current, validates
    the bounded batch, opens one stock undo transaction, keeps stock collision
    and capacity behavior, returns the inserted prefix length and publishes
    once. Replacing is refused, changing nothing, while stock is still
    recording a held note there.
  - `notify` unlocks `Actions::notify`: one short popup per callback.
  - `checkpoint` allows one extension to call `Actions::checkpoint` from an
    accepted queued control event that it claims. The claim defines the shortcut:
    `CheckpointCommand::store`, `restore` or `undo`. It stores one temporary
    scene checkpoint, recalls it or recovers the state before the last recall.
    The action returns a `CheckpointResult`; a refusal changes no live pattern.

- **An event action** declares its callback with `event` in the registry;
  it does not need a key claim. `monitor_input` declares `event: "motion"` and
  `exclusive: true`: only one extension in a build may request it, and that
  extension must subscribe to `motion`. Motion callbacks cannot edit notes or
  post popups, including when the same extension also owns a key claim.

  `MotionActions::monitor_input(true)` requests temporary internal-mic monitoring;
  `false` starts a 200 ms fade-out and releases it after the fade. Renew the
  request in each motion callback: omitting a renewal starts the same release. A second call in one callback is refused.
  The SDK requires the internal mic already selected on the external-audio
  track, no sample workflow or project load, enabled input and stock permission
  to monitor. The user must also opt in: on the external-audio Aux track,
  hold **Shift** on its input page to reveal the monitor owner's control. Turn
  the dark encoder counterclockwise to disable it or clockwise to enable it.
  The extension supplies the row and status captions. Changes save separately
  from projects in `user/<extension-id>.cfg`; failed saves retain the previous choice.
  Off is the default. **Shift + M1** also opens the stock selector; cancelling
  that selector leaves the preference unchanged.
  The Aux input track shows short native live/idle confirmations as automatic
  monitoring changes; the normal manual-monitor control remains available.
  It never changes the selected source, gain, routing or project
  parameters. `InputMonitor.active` reports stock monitoring;
  `owned` distinguishes monitoring the SDK enabled; `available` reports the
  current eligibility. Existing manual monitoring is never acquired or stopped.
  A manual monitoring stop or an eligibility/project change cancels an owned
  request; release it before trying again. Lowering before rearming is the
  subscriber's responsibility. Automatic monitoring fades in over 50 ms and
  out over 200 ms before the input reaches the dry mix and FX sends. Manual
  monitoring bypasses this envelope. Safety/manual cancellations release
  immediately; switching Auto off never switches off manually owned monitoring.

  `Motion.valid` rejects zero/uninitialized channels and disabled input. Channels
  are signed stock units before LFO smoothing; the interface does not claim a
  physical scale or infer face proximity. Observe timestamps to reject controller
  gaps. The event samples the existing controller stage and installs no nearby
  sensor hook.

  Calls outside their callback scope, with a stale context, or a second write or
  popup in one callback are refused.

Observers cannot transform notes or suppress stock input.

### Scene checkpoints

The SDK captures the scene's active instrument/aux patterns, linked sound-source
patterns, assignments and mute flags, plus SDK control-machine saved data and
the captured aux patterns' kept stock-role controls. Full pattern records include
notes, locks, components, length/scale, sound/sample assignments and per-pattern
mix parameters. Shared patterns and linked sources also affect other scenes
that use them. Tempo, song arrangement, global mixer/master settings, sample
files and transient voices/DSP state are outside the checkpoint.

A checkpoint is RAM-only, bound to its project generation and scene. Track and
page changes preserve it; visiting another scene preserves it but cannot recall
it there. Project replacement, including reloading the same project, clears it
and releases retained samples. Changed pattern counts refuse recall. A store
failure preserves the previous checkpoint. Normal saves/autosaves do not move
the checkpoint and still save the working project normally.

Restore validates the complete state before changing any pattern, preserves a
recovery state including displaced original targets, then refreshes all tracks
through stock's pattern-paste path at the current clock position. It discards
stock's stale single-track undo identities; `undo` recovers the complete
pre-recall state once, without redo. A redundant recall preserves that recovery.
Recording/held recording notes refuse the action. Stock paste can release voices;
device timing must be tested on the exact image.

Checkpoint allocates a bounded 640 KiB pool on the first store. It releases
the pool when both snapshots are discarded. A successful file load discards
the old snapshots before the loaded project is published. Recovery stores
differences from the checkpoint where they are smaller
than a full compressed pattern. Each snapshot can use up to 384 KiB for patterns
and 64 KiB for SDK saved data, subject to the free space in the pool. A replacement
capture also has to fit alongside both committed snapshots until it succeeds.
Failure preserves both the previous checkpoint and its undo state. SDK
saved data uses its actual serialized size, and only builds with control support
reserve the 8 KiB serialization scratch buffer. Capacity exhaustion refuses the
operation before live edits. Sample files must already be resident when captured.
The SDK retains their cache references without copying PCM or reading files.

## Add an extension

An extension is a folder in a repository of its own, beside this SDK checkout:

1. `extension.json`: its `id`, the site's row and details panel (a `name`, a
   one-line `description` saying what it does and how to use it, 140 characters
   at most, and optionally a `note` for its one limit, 100), and the `claims`
   and `actions` it uses from the registry, and optionally its `capabilities`
   ([settings extensions](#settings-extensions)). People scan this; put the full
   behavior in your repository's README.
2. `extension.cpp`, exporting `opxy::extensions::<id>::hooks`, naming only the
   events it takes:
   `extern constexpr Hooks hooks = Hooks().with_context(context).with_queued_control(queued_control);`
   Keep its helpers in the folder.
3. `tests/`: host tests (below). An extension without them is refused.

Check it with `python ../open-xy/sdk.py test --extension <folder>`, and build it
into your own firmware with `--extension <folder>` beside `--machine` on
`compile`, `build` and `kit`. To offer it in the builder, tag a release and open
a pull request that adds its entry to `catalog/extensions/<id>.json`: the same
format as [machines](catalog.md#entries), with `"kind": "extension"` and no
`cpu`. Origin follows the catalog: Open-XY's own (`catalog.OFFICIAL_EXTENSIONS`)
show as Core, others as Community, and folders outside the catalog as Yours.
The SDK's own extensions (`extensions/`, such as `cpu`, tracked and unchanged in
the checkout) show as Core without a catalog entry ([builder](builder.md)).

A build's collection lists its extensions after its machines; that order is the
callback order. Native builds include the whole collection. The site's Extensions step follows
Machines, starts with none selected, saves choices with the layout and omits
unselected extensions entirely. The SDK's extension hooks form the profile's
`extensions` service: a build with no extension selected and no track-control
machine subscribing to input notes links none of the runtime and leaves every
one of its stock call sites unchanged.

## Settings extensions

Some firmware behavior is a setting, not something an extension does: the SDK
implements it, and a build either includes it or not. A **capability** in
[`profiles/extensions.json`](../profiles/extensions.json) names such a setting;
it is the firmware profile's service of the same name. (These registry
capabilities are fixed firmware edits, unlike the master-processor and
`drumline_page` capabilities below, which link an extension's code.) An
extension turns capabilities on with `"capabilities": [...]` in `extension.json`.

A settings extension holds only `extension.json` (and optionally README.md and
LICENSE): capabilities, no claims or actions, no `extension.cpp` and no tests.
It appears in the builder's Extensions step and the catalog like any extension,
but links no code: selecting only settings extensions leaves the extension
runtime out. An extension with code may declare capabilities too.

A capability may have one whole-number **setting** (a label, unit, range and
default in the registry). An extension chooses its value with
`"settings": {"<capability>": <value>}` in `extension.json`; the builder shows no
slider for it and writes the extension's own value (`sdk.py settings apply --set`
can change it in an image). Only `release_floor` has a setting; a build capability
has none (a value given for one is ignored with a warning).
Each value has its own reviewed bytes in the profile edit's `choices`, so the
builder reads a setting back from an image exactly. Two extensions in one build
may not declare the same capability that has a setting, whether or not they write a
value (one without a value chooses the default); a capability without a setting, such as
`long_samples`, may be declared by several.

| Capability | Setting | Effect |
| --- | --- | --- |
| `long_samples` | | A file loads up to 1,048,575 frames (2^20 - 1, 23.78 s at 44.1 kHz), the most a stock sample object holds, instead of stock's 882,000 (20 s). Recording still stops at 20 s. |
| `release_floor` | Idle threshold, -66..-20 dB (default -48) | A released note stops, and frees its voice, once its amplitude envelope falls below the threshold, fading over one block; stock stops at -66 dB. The level is the envelope's own, before velocity, filter and track volume. Held notes, stolen-voice fades and drum kits are unchanged; the filter envelope's release stops at the same level. It works on its own. With [`idle`](cpu-capabilities.md#idle) (deprecated, not in `cpu`) the idle cut also stops voices at this threshold. |
| `hot_code` | | Copies the stock code regions of the collection's plan into L1 code memory and links each machine's audio code first ([CPU capabilities](cpu-capabilities.md#hot_code)). Experimental, never measured on a device; a build capability: `sdk.py build` and the builder (with the SDK's shipped plan for `cpu`, otherwise the collection's plan or the shipped one; a build that cannot apply it stops), never `settings apply`. |
| `fast_memory` | | Stock's mix buses and engine state in L1 data memory instead of cached DDR ([CPU capabilities](cpu-capabilities.md#fast_memory)). Experimental; a build capability: chosen by `sdk.py build` or the builder, never by `settings apply`. |
| `aux_brain` | | The Brain also transposes and snaps the notes of the MIDI and CV aux tracks, as it does an instrument track's: sequenced steps, keys and MIDI in, at each note's start ([Aux Brain](#aux-brain)). A build capability: `sdk.py build` or the builder, never `settings apply`. |
| `bend_keys` | | A Shift double tap makes `-` and `+` a momentary pitch bend of the selected track instead of stock's octave and track transpose, and the next double tap gives them back ([Bend keys](#bend-keys)). A build capability: `sdk.py build` or the builder, never `settings apply`. |
| `odd_meter` | | Drops unused steps of each 16-step bar in non-4/4 projects so each bar plays only its first steps: 12 in 3/4, 6/8 and 12/8; 10 in 5/4; 14 in 7/8. Notes in dropped steps do not play; playback jumps from the last played step of a bar to the next bar's step 1. 5/4 and 12/8 use stock's 1/2 track scale when the track scale is still 1/1. Playback only; project bytes stay unchanged. 4/4 and an invalid or missing project signature do nothing. A build capability: use `sdk.py build` or the builder, not `settings apply`. |
| `fast_helpers` | | The faster fill, copy and divide routines every native machine calls ([CPU capabilities](cpu-capabilities.md#fast_helpers)): on, the build links hand-written versions in place of the plain ones. Experimental; a build capability with no image site: chosen by `sdk.py build` or the builder, never by `settings apply`, and `settings show` cannot read it. |
| `pattern_cc` | | A MIDI control change, 108 to 123, plays pattern 1 to 16 on track 1 to 16, and a value above the track's pattern count is ignored ([Patterns on MIDI CC](#patterns-on-midi-cc)). A build capability: `sdk.py build` or the builder, never `settings apply`. |
| `pattern_notes` | | A Launchpad Mini MK3 pad note plays the pattern its grid cell names, or creates, copies, mutes or resizes patterns in Pattern view, and is not played by the track; Scene mode selects, saves and deletes scenes, Keys mode on a `loopview` machine track shows send, filter and loop mute controls, and the User button opens pad settings for root, scale, launch quantization, new pattern length, scene launch quantization, scene order and enable ([Patterns from pad notes](#patterns-from-pad-notes)). A build capability: `sdk.py build` or the builder, never `settings apply`. |

`python sdk.py settings show --image os.ldr` lists the capabilities an OS image
has on; `python sdk.py settings apply --image os.ldr --extension <folder>
[--set release_floor=-40] --out <dir>` writes a copy with settings extensions
applied, to stock OS 1.2.1 or any open-xy OS made from it, without rebuilding its
machines. Every capability site must hold stock or reviewed bytes.

A **build capability** (`"build": true` in the registry) is switched the same way,
by a settings extension naming it, but only when the firmware is built
(`sdk.py build` or the builder): its edits are hooks into SDK code its service links (or, for
`load_governor` and `pitch_constants`, fixed bytes the firmware profile marks as
the build's; every limit edit of a build capability carries that mark; for
`fast_memory`, data moves, an edit kind only a build capability has), or,
for `fast_helpers`,
it has no edit and, on, chooses which source two SDK units compile from. A build
capability has no setting: declared by a selected extension, it is on.
So it cannot be written into an existing image (`settings apply` refuses it;
`settings show` reports whether an image was built with it, except for
`fast_helpers`, which no image site shows). The builder offers every build
capability but those that change every machine's generated code (`"adapters":
true`, `idle`, which is deprecated and not in the `cpu` extension): `sdk.py kit`
refuses an extension that names one ([builder](builder.md#capabilities)).
Off, every one of its sites stays stock and the SDK units of its service are not
linked (`load_governor` and `pitch_constants` have none). `fast_helpers` has no site and no unit of its
own: its two units, `divide` and `memory`, are linked in every native build, off
(0, the default) from the plain `divide.s` and `memory.cpp` and on (1) from
`divide_fast.s` and `MemoryFast.cpp`, under the same object names. Each
is listed, with what it changes, saves and risks and the firmware versions it has
addresses for, in
[CPU capabilities](cpu-capabilities.md). Selecting a capability that has no sites
in the build's firmware profile fails the build with a message naming it.

## Aux Brain

The `aux_brain` build capability gives the MIDI aux track and the CV aux track the
Brain that stock gives the eight instrument tracks. Every note that starts on either
aux track, a sequenced step, a key, MIDI in or a preview, goes through stock's own Brain
map before stock's project transpose, as stock's remap of the instrument tracks' notes
orders them: the Brain's key transposes it, then its chord or scale snaps it. With no
Brain set, notes pass unchanged. There is no per-track switch: selecting an extension
that names it turns it on for both aux tracks.

A note keeps the pitch it started with. Its release, and stock's cut of it when the same
key starts again, send the pitch its start sent, so a chord change while a note is held
never leaves a MIDI or CV note on; held notes do not follow the new chord, as stock's
MIDI instrument's do not. The SDK keeps one byte per aux track and source pitch (256
bytes) for this. If two notes of the same source pitch overlap on one aux track and the
chord changed between their starts, the first one's release sends the second one's pitch.

A settings extension turns it on:

```json
{"id": "aux_brain", "name": "Aux Brain",
 "description": "The Brain also transposes and snaps notes on the MIDI and CV aux tracks.",
 "claims": [], "actions": [], "capabilities": ["aux_brain"]}
```

Off, its three sites keep stock's bytes and its units (`aux_brain`, `aux_brain_hooks`)
are not linked. The sites, and why each is where it is, are in
[the firmware contract](abi-1.2.1.md#aux-brain). OS 1.2.1 only.

## Patterns on MIDI CC

The `pattern_cc` build capability plays a pattern on a track from a MIDI control
change, so any controller that can send a CC can call any pattern that exists.
CC 108 plays track 1 and CC 123 plays track 16; the value, 1 to 16, is the
pattern. The channel does not matter.

A message that names a pattern the track does not hold is ignored. Stock's paste
would not refuse it: it clamps the value to the last pattern and plays the wrong
one. Value 0 does nothing, and a pattern that is already playing is not pasted
again. A launch writes the current scene's pattern choice, exactly as changing a
scene's patterns on the XY does: the screen does not move, and the change is
saved with the project. Stock acts on no CC above 107, so a launch changes no
other setting.

A settings extension turns it on:

```json
{"id": "pattern_cc", "name": "Patterns on MIDI CC",
 "description": "CC 108 to 123 play pattern 1 to 16 on track 1 to 16.",
 "claims": [], "actions": [], "capabilities": ["pattern_cc"]}
```

Off, its two sites keep stock's bytes and its units (`pattern_cc`,
`pattern_cc_hooks`) are not linked. The sites, and why each is where it is, are
in [the firmware contract](abi-1.2.1.md#patterns-on-midi-cc). OS 1.2.1 only.

### Patterns from pad notes

The `pattern_notes` build capability includes the stuck-note probe compiled
into `pattern_notes.cpp` under `__bfin__` (on the OP-XY): `probe` keeps a
rolling `user/keys_probe.txt` text log written through stock's file calls
`8fed0348`/`8fed0780`/`8fed00ae`, flushed on mode/track/transport changes and at
most once a second while state is active. It logs raw USB-MIDI packets (`kp
usb`), every parsed MIDI input (`kp midi`, including status/channel), note
on/off handling (`kp ev on/off`, including output note, returned track, held
state, and map/table flags), Brain map calls (`kp brain`), and snapshots (`kp
snap`) with held pads, selected-track gate-map and sounding-table notes, and
per-track `mapTr`/`tblTr` counts. Snapshots repeat once a second while any
track has a held pad, a note in the gate map, or an entry in the sounding-note
table, so a stuck note on a non-selected track still produces fresh snapshots.
A stuck note shows as a note remaining in `mapTr` or `tblTr` after pads
release; channel 5 is visible in the `st` status byte (for example `94` or
`84`).

**Keep the stuck-note probe.** It is a permanent diagnostic in `pattern_notes`,
not a temporary test. Keep the `#if defined(__bfin__)` `probe` block and its
`probe::` calls in `pattern_notes.cpp`, and keep the MIDI-in hook
`sdk_pattern_notes_midi_in_hook` and `sdk_pattern_notes_midi_in` (site
`8d579cfe` in `pattern_notes_hooks.s` and its profile patch named
`Probe only: log every incoming MIDI message...`). Copy
`user/keys_probe.txt` off the device after a stuck note. The USB-MIDI hook at
`8c06a5a0` also drops cable-1 USB-MIDI duplicates through
`filter_usb_midi_packets`; keep that call and the cable-1 filter tests.

The `pattern_notes` build capability maps a Launchpad Mini MK3 pad note, in
Programmer mode, to the same launch the `pattern_cc` capability makes from a CC.
Column c (0 to 7, left to right) is track `bank * 8 + c + 1`. Row r (0 to 7,
top row first) is pattern r + 1 on page 0 (patterns 1 to 8) and pattern r + 9
on page 1 (patterns 9 to 16), so the top-left pad of page 0 is track 1,
pattern 1 and the bottom-right pad is track 8, pattern 8 on bank 0. In CC terms
a pad acts as CC 108 + track with value `page * 8 + r` (0 to 15). The grid notes
are 11 to 18 on the bottom row and 81 to 88 on the top row, on channel 1.

The top arrows, channel 1 CC 91 (up), CC 92 (down), CC 93 (left) and CC 94
(right) with a nonzero value, select the page and track bank in Pattern view:
up and down select page 0 (patterns 1 to 8) and page 1 (patterns 9 to 16), and
left and right select bank 0 (tracks 1 to 8) and bank 1 (tracks 9 to 16). In
Keys mode Up and Down shift notes by one octave per press. In drum and keys page
instrument Keys mode Left and Right switch the top-corner pages in order:
arpeggiator controls (the default) and filter controls. Shift+Left and
Shift+Right cycle the column 8 views in order: patterns 1 to 8 (pattern launch),
patterns 9 to 16 (skipped when empty), velocity, volume, send 1 and send 2. In
expanded view and loopview the arrows do nothing. Value 0 is the
button release and keeps the page or bank. The page and
bank start at 0. Session (CC 95) switches on release: releasing it in Pattern
view opens Performance mode (mode 4), releasing it in Performance returns to
Pattern view (mode 0), and releasing it in another mode selects Pattern view.
Holding Session 0.4 s in Pattern view enters the Pattern delete view. The
Drums/Scene button (CC 96, green when
active) selects Scene mode (mode 2), Keys (CC 97) selects Keys mode (mode 1)
and User (CC 98) selects User settings mode (mode 3).
Keys mode follows stock's selected (active) track byte `840a0534` across tracks
1 to 16. The capability stores no separate Keys track, and the right column
does not select a track. Changing the XY active track changes the Keys track
and clears held notes and column 8 holds.
In Pattern view and Keys mode the right column, channel 1 CC 19, 29, 39, 49,
59, 69, 79 and 89, works on the active track. The top four buttons (CC 89, 79,
69, 59) arm and confirm the active pattern's length (the top button is bar 1):
the first tap arms a target from bars 1 to 4, or bars 5 to 8 when the Shift pad
(CC 19) is held at that tap; only the target pad pulses red and every other bar
pad is dark, so the armed target does not look like playing bars. A second tap on the same pad confirms the length; a tap on another bar
pad replaces the armed target. Release, and a press of a pattern pad while a
length is armed, changes no length. In Pattern view they act on the active
pattern (the last launched pattern, or the selected track's current pattern);
in Keys mode they act on the active track's current pattern on the right
column. The fifth
(CC 49) and sixth (CC 39) are the light pink FX I and light blue FX II send buttons,
and the seventh (CC 29) is the amber mixer button. The button for the active
send or mixer page pulses in its colour: the latched or held fader page in
Pattern view, or the active column 8 send or volume view in Keys mode. In Pattern view they latch
or preview send and volume faders for all track columns with mute pads on the
bottom row. In Keys mode they turn grid column 8 into that fader for the active
track: a tap switches column 8 to its send or volume view, a tap of the same
button closes it, and a tap of another switches it. Holding one previews live
values in column 8 only; release restores the live value and the previous
column 8 view. In Expanded view and loopview, `keys_column8()` is
`kKeysColumn8None`, so the Send 1, Send 2 and Mixer buttons and their previews
do nothing there; the bar buttons and the Shift pad still work. The mixer bottom row
toggles the active track's mute and stays muted after release. The bottom button (CC 19) is red and is the generic
Shift pad; in Keys mode it also gates the create pad in column 8 pattern views.
The active pattern is the last pattern triggered from the pad, or
else the current pattern of stock's selected track. Selecting another track on
the XY clears the last-triggered pattern cache, so the bar display
follows the newly selected track's current pattern. The top four LEDs always
show the active pattern's length (off when there is no active pattern): bars 1
to 4 are white with the playing bar pulsing light blue; while a bar from 5 to 8
plays, the four pads show bars 5 to 8 in pink with the playing bar pulsing pink.
While a length target is armed, the LEDs show the target preview instead: only the
target pad pulses red and every other bar pad is dark; bit 4 of
`pattern_length_hold()` still records a bars 5 to 8 target.
In the Pattern view grid, the selected track's column is highlighted: the
playing pattern is light blue-green (33, pulsing), other pattern pads with
notes are dim light blue-green (35), and empty, create and missing pads keep
their normal states; a muted column stays red.
The fifth and sixth LEDs are light pink and light blue; the mixer button is amber
and the bottom Shift pad is red. In User
settings mode the arrows and right column do nothing; Session, Scene, Keys and
User still change mode. While Launch XY is on, the mode buttons, arrows and
right-column CCs are consumed instead of reaching stock's control-change
handler, so CC 19, 29 and 39 do not also change stock track parameters. When
Launch XY is off, only User (CC 98) is consumed; all other CCs pass through,
including `pattern_cc` (CC 108 to 123). Keys mode writes no separate Keys track:
stock's selected-track byte `840a0534` is the Keys track. Keys notes route to
the active track, and the column 8 fader views, arpeggiator and filter act on
the active track and its current pattern. `selected_track()` reads
stock's selected-track byte while it is 0 to 15, so XY track selection is
visible to extensions; `keys_track()` returns the same active track 0 to 15, and
`keys_recording()` returns nonzero while stock has live recording armed or
Record held.
`<opxy/extension/PatternNotes.hpp>` gives an extension `page()`, `set_page(page)`,
`track_bank()`, `set_track_bank(bank)`, `mode()`, `set_mode()`,
`selected_track()`, `keys_track()`, `keys_recording()`, `keys_corner()`, `active_pattern()`, `held_pattern()`
(alias of `active_pattern()`), `send_mode()`, `send_fader(track)`,
`pattern_bars(track, pattern)`, `pattern_playing_bar(track)`,
`pattern_delete_view()`, `pattern_delete_hold()`, `pattern_length_hold()`,
`keys_loopview()`, `keys_column8()`, `keys_column8_fader()`,
`key_state(column, row_up)`, `key_states(states)`, `settings_poll(now_us)` and
`reset()`; the Launchpad
extension resets the page, bank and mode to 0 at connect, reads all 64 pad
states in one pass per frame, and calls `reset()` on disconnect (ending any
active fader and restoring held temporary faders and performance send previews
when the same project and generation remain loaded). `settings_poll(now_us)`
takes the low 32 bits of motion time in microseconds for the delete-hold timer
and refreshes held temporary faders. `pattern_length_hold()` returns 0 while no
right-column bar button is armed, otherwise the lower bar 1 to 4 in bits 0..3
and bit 4 (`0x10`) when the first tap happened with Shift held, selecting bars
5 to 8.

In Pattern view the note is silenced: stock's note-on handler sees velocity 0,
takes its release path and finds no held note, so the track plays no regular
MIDI note. Messages that are not channel 1 note-ons in that range pass
unchanged. A launch follows the `pattern_cc` rules: a pattern the track does not
hold is ignored, the screen does not move and the transport does not stop. A
pad at the track's pattern count (the only red create pad, just below the last
pattern, while Shift is held) creates the next pattern by copying the last
pattern, clearing its notes with `notes::clear`, setting its length to the new
pattern length setting (1 to 8 bars), clearing its edited flag bit and raising
the count, marks the project changed with `8d585ee8`, and queues the new pattern
for launch. Pads after it do nothing. Holding a used pattern pad and pressing
an empty pad in the same track (an existing empty pattern, or the create pad for
the next slot) queues a raw copy of the source record into that slot without
launching or clearing it; a non-empty target launches normally. The physical
release of the source pad ends the copy chord.

In Pattern view the right column sets the active pattern's length, sends, mute
and scene save. A first tap on a bar button arms the target: bars 1 to 4, or
bars 5 to 8 when the Shift pad is held at that tap (bar 3 with Shift held arms
7 bars; releasing Shift after the tap keeps the high target). A second tap on
the same pad confirms the length; a tap on another bar pad replaces the armed
target. Release does not apply a length, and pressing a pattern pad while a
length is armed still launches it normally without changing its length. The
armed target clears when the active pattern changes, when the active track or
mode changes, when switching between the keys page and expanded view, in the
delete view and on reset. The
length is the
record's first byte in 16th steps (`bars * 16`, 16 to 128); bit 3 of byte `+0x14` is
cleared, the project is marked changed and the track is refreshed and published.
Holding the amber mixer button turns the grid columns into per-track volume
faders for the current track bank. Stock's track volume is a linear Q31 gain
(its CC 7 handler maps 0..127 linearly to 0..0x7fffffff), so rows 1 to 7 are
seven equal linear steps from near-zero to maximum and the bottom row (row_up
0) is a mute pad for that column's track. Stock's default volume sits on the
third row from the top (row_up 5), leaving two rows above it. A tap on the
mixer button changes no mute. Values are written to stock's track parameter 41
at fixed `0x86bd027c + 0x4080` with stock's persistent setter
`8d5acf28(0x86bd027c, ...)`, as stock's CC 7 handler does. Pressing a fader pad
sets that track's volume; pressing the bottom pad toggles that track's mute
with `8d5934fc`. `send_mode()` returns `kSendModeVolume` (3)
and `send_fader(track)` returns the nearest fader row_up 1 to 7 while the mixer
is held; the bottom row is not returned as a level. Release returns to Pattern
view and keeps the volumes. Pressing a send or mixer button immediately shows
its temporary fader page with live values only: if the button is released
without changing a level, the page latches with persistent values (a tap
toggles it as before). If a level changes while the button is held, release
restores all saved live words and does not latch the page. The scene
flag byte is at `+16+track` (bit `0x02`; stock writes `2` muted and `0`
unmuted). The capability calls stock's mute setter `8d5934fc`, the same call
stock's CC 9 handler makes, which writes the flag (`8d585394`) and publishes the
mute state to the audio side (`8d4dc8d2`). Press the bottom mute pad again to
unmute. Pressing a playing pad without a modifier does not mute it. Holding the
fifth (CC 49) or sixth (CC 39) send button turns every track column into an
8-step temporary send fader (bottom pad off/0%, top pad 100%): pressing a pad
writes that track's FX I or FX II send word (stock track parameter words 22 and
23 at fixed `0x86bd027c + 0x4080`) with the live setter
`8d5acea8(0x86bd027c, ...)`, which publishes without changing the stored base
word. Pressing a send button shows the temporary page at once, saves all 16 tracks'
live words and their target levels, and marks whether a level changed. Every
controller update while held (`settings_poll`) reapplies a target whose live
word stock's per-bar reload reset, so the level stays across bar boundaries.
Releasing the send button restores the 16 saved live words with `8d5acea8`;
releasing without a change latches the selected page with persistent values
instead. Changing mode, turning Launch XY off or changing project ends the
fader. A changed project pointer (`840a0524`) or generation (`840a0538`) skips
the restore, and stored project data is never changed by the temporary send
fader.

The red bottom button (CC 19) is the generic Shift pad: a press sets
shift-pad-held and its release clears it, with no action of its own. It no longer
closes a latched fader page. Holding Session for 0.4 s in Pattern view enters
the Pattern delete view (`pattern_delete_view()` returns 1): existing patterns
with notes turn bright red, existing empty patterns amber, and missing/create
pads dark; right-column controls do nothing. A pattern pad press starts a
hold: after 0.4 s `settings_poll` arms the delete, `pattern_delete_hold()`
returns that pad as track * 16 + pattern + 1 so the extension pulses it, and
the physical release then queues deleting that pattern. A tap shorter than
0.4 s, or a release without an armed hold, deletes nothing. Stock's pattern records after it shift
down one slot, the track's count drops, the freed record is cleared, and scene
pattern bytes are remapped with `pattern_cc::pattern_after_delete`; deleting
the last remaining pattern empties it instead of leaving count 0. Deleting
clears the active pattern cache. Releasing Session keeps the delete view;
pressing Session again leaves it without switching mode, and another mode
button leaves it too. Holding Scene (CC 96) and tapping an empty scene pad
saves the live 33-byte scene record there; holding Scene and tapping Session
saves it to the lowest free scene slot. Releasing Scene after a save returns
to Pattern view. The screen and transport do not move.
`Context::grid.muted[track]` is 1 while the track is muted in the current
scene. A mute applies to the whole track: a pattern change keeps it muted, and
only the mute control toggles it. On a muted track the whole grid column is red,
including empty, missing and create pads (a queued or playing pad pulses red).

In Scene mode all 64 pads are scenes 1 to 64 and a pad press queues that scene
through `pattern_cc`, which applies the scene launch quantization and calls
stock's scene select path from its CC 85 handler: `8d5857ac(scene, 0)`,
`8d597ad0(controller, scene, 0)`, `8d55adf0()` and `8d584284()`. Scene order is
descending by default: scene 1 at the top-left, left to right across rows, to
scene 64 at the bottom-right. A User setting switches to ascending: scene 1 at
the bottom-left and scene 64 at the top-right. Holding Scene for 0.4 s while
already in Scene mode enters the delete view: every written scene pad shows the
delete bit and the extension turns it red and pulsing. A pad press in the
delete view clears that scene's used byte `+0x20` and marks the project
changed. Pressing Scene again leaves the delete view; changing to another mode
such as Keys also leaves it. `key_state` in Scene mode returns 0 for an unused
scene, and for a used scene sets bit 0, bit 16 for the current scene, bit 17
for a used or saved scene and bit 23 (`kLedSceneDelete`) in the delete view.
A queued scene sets bit 27 (`kLedSceneQueued`), even when unused, so its pad
pulses in the extension. Only used scenes are lit otherwise; an unused current
scene stays dark. The Scene button is green when active; arrows and the right
column are dark in Scene mode.

In Keys mode a grid note is mapped to an isomorphic key note and passed to
stock's live note path on the selected track; the release hook maps the release
back to the same MIDI note. If another pad maps to the same pitch on a track
while the note is sounding, its press is suppressed and it does not own the
note: the release of the pad that started the note always releases the stock
note, even if the suppressed pad's release is missing, and the suppressed
pad's own release is a no-op. Duplicate press and release messages, suppressed
releases and releases that started no stock note go through stock's release
path on a pitch that is not active, not held and not in stock's sounding-note
table; each pad keeps its own pending-suppression marker so overlapping
messages cannot consume another pad's suppression. The root starts in the bottom-left pad at MIDI 48 +
root pitch class and the arrows shift the selected track's octave by 12
semitones per press (clamped to MIDI 0 to 127 and octave limits -4 to +6).
Each track keeps its own octave; track 3 starts one octave down and the others
start at 0. Chromatic moves one semitone right and five semitones up each row;
`major` and `minor` move one scale degree right and three scale degrees up, so
each row starts on the 4th scale degree above the root. The root setting is C to B. The scale setting is
`chromatic`, `major`, `minor`, the seven Brain mode names (`major`, `dorian`,
`phrygian`, `lydian`, `mixolydian`, `minor`, `locrian`) or `custom`. Custom
keeps a 12-note mask relative to the root (bit 0, the root, is always on); any
number of notes from 1 to 12 can be on, and the Keys grid moves through the on
notes by scale degrees. Selecting `custom` while Brain is on copies the Brain's
last resolved key and note mask. `Brain` is one separate setting that replaces
both root and scale. When it is on, both follow stock's
resolved Brain triple (`860bf520`, selecting the +0x0c, +0x40 or +0x74 triple
by the bytes at +0 and +8, the same choice as stock's getter `8d58b324`): the
words are the parent scale root, the song key and the parent family (0 major,
1 minor). Stock's Brain note set is the parent root plus that family's seven
pitch classes (major mask `0xab5`, minor-family mask `0xb35`, as at
`840aa1f8` and `8d5ab190`); the key word chooses the mode (`major`, `dorian`,
`phrygian`, `lydian`, `mixolydian`, `minor`, `locrian` as at `8d5aafcc` and
`8d5aaeb8`). Keys mode uses those exact seven pitch classes and the same
isomorphic scale-degree layout as its major/minor modes, so every Keys pad
plays the same notes as stock's Brain. Selecting a root key or scale pad turns
Brain off and uses the manual root and scale. If the triple is unavailable
(parent or key -1/out of range, or the key outside the parent scale), the saved
root note is kept and only that root pitch class is lit; every other pad is
marked out of scale and stays dark. On a drum track (stock's drum predicate
`8d5b79f0` is true for the selected track's engine from `track_engine`; engine
3 drum sampler or 4 Drumline), Keys mode replaces the grid with a bottom-left
6-column by 4-row box of 24 drum pads for MIDI notes 53 to 76, plus the same
top-corner arpeggiator and filter pages in the top two rows (0-based columns 0
and 1), and the selected column 8 view in column index 7. Column 6 row_up 4 is the red Undo pad, and the
Clear notes and Clear parameters pads are column 6 row_up 3 and row_up 2 on both the keys page
and the drum page, and work on every top-corner page. Drum sampler keys whose pad record has
no sample (no record, zero frame count and an empty sample path) are dark and
silent. Drumline (engine 4) and synthesis drum tracks always light and play all
24 pads. Hold the Shift pad (CC 19) and tap a drum pad to mute that pitch. Muting
sets the drum pitch's pad level byte to muted (-30 dB), saves the old level,
marks the project changed (`8d585ee8`) and blocks live hits; the sample volume is
not changed. Tapping a muted pad again while holding Shift restores the saved
level, or 0 dB after a project reload. All other grid cells on a drum track are
dark and play nothing. Drum hits use a separate drum velocity level (default row 5 = 96; Keys tracks
keep default row 7 = 127), and column 8 velocity in drum mode sets that drum
level. Column 6 row_up 1 and row_up 0 are the two green drum
velocity modifiers (`kLedPitchBendUp`, `kLedPitchBendDown`): while one is held,
a drum hit adds 48 (upper pad) or subtracts 48 (lower pad) from the drum
velocity level, clamped to 1 to 127 (96 gives 127 up and 48 down); holding both
gives the base value.
While Launch XY is on, the two stock Brain note map
calls (`8d595c26` on note start and `8d58c4fc` on the held-note remap) return
the drum track's sample notes unchanged, so the 6x4 pads stay chromatic and
are not locked to the scale. `key_state(column, row_up)` returns bit 0 in range,
bit 1 root pitch class, bit 2 held, bit 3 drum pad, bit 4 punch-in FX pad, bit 5
muted drum pad, bit 6 (`kLedClear`, legacy alias `kLedDrumMute`) the dim amber Clear
notes and Clear parameters pads, bit 23 (`kLedUndo`) the red Undo pad (bit 2 set
when stock's single-track undo is available, bit 4 while its 0.4 s hold is armed), bit 7 (`kLedKeyMode`, legacy only; no longer
set by the capability), bit 8 a note sounding on the Keys track (from stock's note gate map, set by
sequenced and live note starts and cleared on note-off), bit 15 a chromatic-
mode note outside the stock Brain scale (shown off) or a User settings piano key
outside the chosen key/scale (dimmed), bit 24
(`kLedPitchBendUp`) and bit 25 (`kLedPitchBendDown`) on the keys page pitch bend
pads and the drum page velocity up/down pads (bit 2 set while held), bit 26
(`kLedPatternBar`, legacy only; no longer set by the capability), bit 27 (`kLedSceneQueued`), bit 28 (`kLedPerformancePercussion`
for the drum group), bit 29 (`kLedNewPatternLength`, bars - 1 in bits 1..3),
bit 30 (`kLedArpToggle`, bit 1 on) and bit 31 (`kLedArpOption`, bit 1 on), for
LED feedback.

Keys mode always starts on the keys page on an instrument track. Pressing Keys
again while already in Keys mode shows expanded view; pressing Keys again
returns to the keys page. Leaving Keys mode clears the keys page flag so the next
Keys entry starts on the keys page again, and changing the XY active track to an
instrument track also resets to the keys page. A drum track keeps its drum
layout. Expanded view hides the extra controls and shows only the 8x8
isomorphic grid.
The keys page layout uses the same root, scale and octave: columns 0 to 5
and rows 0 to 5 are the 6x6 isomorphic grid; the top-left 4x2 area holds the
arpeggiator page (default) and the filter page, with no top-left pattern bar
pads. Column 6 row_up 4 is the red Undo pad (`kLedUndo`; bit 2 set when stock's
single-track undo is available, bit 4 while its 0.4 s hold is armed). Column 6
row_up 3 is Clear notes and row_up 2 is Clear parameters, the dim amber Clear
pads (`kLedClear`; bit 4 set while their 0.4 s hold is armed); they are always
active on the keys page and drum page. Column 6 row_up 1 and row_up 0 are the
green pitch bend pads on an instrument track (row 1 up, row 0 down) and the
green drum velocity modifiers on a drum track (row 1 adds 48, row 0 subtracts
48 from the drum velocity level, default row 5 = 96), with bit 2 set while held
and the matching bit 24 or 25 set. The top
corner has the arpeggiator and filter pages. On the arpeggiator page, column
0 row_up 7 is the toggle (`kLedArpToggle`, bit 1 on), column 0 row_up 6 is Hold
(`kLedArpToggle`, bit 1 on when Hold is on with the arp on), column 1 row_up 7/6
are rate up/down, column 2 row_up 7/6 are type up/down and column 3 row_up 7/6
are range up/down (`kLedArpOption`, bit 1 on while the arp is on). On the filter
page, row_up 7 columns 0 to 6 are On/off, filter type left, filter type right,
Frequency, Resonance, Envelope and Key; row_up 6 columns 0 to 6 are a seven-pad
horizontal fader for the selected target. All eight pads of column index 7 are
the active column 8 view. The clear
pads arm on a 0.4 s hold (`clear_hold_pad`/`clear_hold_armed`): release keeps
the pulse, a press of the same pad clears the active track's current pattern
notes (keeping locks) or parameters (keeping notes), and a press of the other
Clear pad cancels the armed action. Clear parameters zeroes the step locks,
masks, union mask and slide, calls stock `8d587a68(record)` to reset the
lock-derived automation lists, and both clears call stock `8d591948(controller)`
to clear stale undo identities. The Undo pad arms on a 0.4 s hold (bit 4 set on
`kLedUndo`); a release while armed calls stock's single-track undo
`8d5929f0(controller)`. When it returns 1 the project is marked changed and the
active track is refreshed and published. A short tap does nothing. Playing a Keys note in Keys mode writes the
velocity view's value into record byte `+2` and clears bit 0 of flags
`+0x11` so stock uses it. Pitch bend follows the +/- key ramp: 600 cents a
second to +/-200 cents (pressure -8191 for down, +8191 for up, 0 centered), at
most one send every 20 ms, held pressure re-sent every 100 ms, and a ramp back
to 0 on release; a changed active track clears the old track at once. The
arpeggiator controls always act on the active XY track (`keys_track()`). The
toggle calls stock's player type/on setters
(`8d5861f0`, `8d5860a8`), selects type 2 and rebuilds default arpeggio
parameters (`8d57f114`, `8d57ef3c`, `8d5863d8`, `8d586474`) when the track
player is not already an arpeggiator, and option pads cycle the first three
parameter words with the stock discrete choice buckets. Keys page punch-in pads use bit 4 and the
grid notes keep the root, held, active and out-of-scale bits. An actively
playing instrument note in Keys mode is green normally and red while stock's
record armed flag (`0x860c9b3b`) or Record held flag (`0x860c9b3c`) is set;
the extension reads `keys_recording()`.

In drum and keys page instrument Keys mode, Left and Right arrows switch the
top-corner page (`keys_corner()`): `kKeysCornerArp` (arpeggiator controls, the
default) and `kKeysCornerFilter` (filter controls), then wrap. Expanded view,
loopview and other modes return `kKeysCornerNone` and ignore Left/Right.
`kKeysCornerBars` is kept for compatibility only and is never returned. Changing
the XY active track, switching between the keys page and expanded view or leaving Keys mode resets the
page to `kKeysCornerArp` and the filter target to Frequency.

On the filter page, row_up 7 column 0 toggles the stock filter on flag and
publishes the type and on state (`kFilterOnGet`, `kFilterOnSet`,
`kFilterPublish`); columns 1 and 2 step the filter type left and right through
the five types 10, 16, 9, 17 and 18 with wrap and publish
(`kFilterTypeGet`, `kFilterTypeSet`); columns 3 to 6 select Frequency,
Resonance, Envelope and Key. The seven fader pads in row_up 6 columns 0 to 6 set
that target's stored track parameter (16 cutoff, 17 resonance, 18 envelope and
19 key) to one of seven linear Q31 steps (0 to `0x7fffffff`) with
`set_stored_parameter`. Filter LEDs use `kLedLoopview` with the new roles
`kLoopviewRoleFilterEnvelope` and `kLoopviewRoleFilterKey`; the selected target
and the current fader step set `kLoopviewMark`.

Shift+Left and Shift+Right step the column 8 view (`keys_column8()`):
`kKeysColumn8Patterns1` (patterns 1 to 8, pattern launch, the default),
`kKeysColumn8Patterns2` (patterns 9 to 16, skipped when empty),
`kKeysColumn8Velocity`, `kKeysColumn8Volume`, `kKeysColumn8Send1`,
`kKeysColumn8Send2`, then wrap. Tapping Send 1 (CC 49), Send 2 (CC 39) or Mixer
(CC 29) selects that send or volume view for the active track; tapping the same
button closes it to `Patterns1`, and tapping another switches view. Holding a
send or mixer button previews live values while held and restores them and the
previous view on release. `Patterns2` is skipped when the track has eight or
fewer patterns or no pattern index 8 to count-1 has notes; if it becomes empty,
`keys_column8()` falls back to `Patterns1`. Expanded view, loopview and other
modes return `kKeysColumn8None` and ignore the arrows. Changing the XY active
track, switching between the keys page and expanded view or leaving Keys mode resets the view to
`Patterns1`.
- Patterns 1 to 8 / 9 to 16: row_up 7 is the page's first pattern (index 0 or
  8), row_up 0 the eighth. A press on an existing pattern calls
  `pattern_cc::control_change(108 + track, pattern + 1)` and sets the active
  pattern; only a press at the track's pattern count (1 to 15) with the Shift
  pad held queues creating the next pattern with `pattern_cc::queue_create` and
  selects it. Pads beyond the count do nothing. Pattern views are create-enabled
  only while the Shift pad is held (`pattern_create_shift()`); the extension
turns only the next pattern pad red then, and the other missing pads stay dark.
- Velocity: rows 0 to 7 set `keys_velocity_level` with `keys_velocity_value(row_up)`
  (16, 32, 48, 64, 80, 96, 112, 127), default row 7 (127). It survives track and
  mode changes and resets on capability reset.
- Volume: rows 1 to 7 store track parameter 41 with
  `pattern_volume_level_word(row_up)` through the persistent setter
  `8d5acf28`; row_up 0 toggles the track mute with `8d5934fc`.
- Send 1 / Send 2: all rows store track parameter 22 or 23 with
  `pattern_send_level_word(row_up)` through `8d5acf28`.
`keys_column8_fader()` returns the active track's current fader row 0 to 7
for the velocity view, or the volume/send row for those views (volume row 0
does not occur; it is the mute pad), or the live target value while a held
Send/Mixer button previews, or 0xffffffff for patterns and inactive views. `key_state` returns 0 for column 7 while a column 8 view is active, so
the extension draws those views. The extension shows the fader rows like
Pattern view faders and the pattern pages with the Pattern view pad colours.

On a track whose machine record (`sdk_machine_records`, matched by the track's
engine address from `track_engine` and the record name `loopview`) is
`loopview`, Keys mode replaces the note grid with a control layout.
`keys_loopview()` returns 1 while this layout is active. Columns 6 and 7
(row_up 0..7) are the track's FX I and FX II send faders (stored parameter
indices 22 and 23); columns 4 and 5 are the filter cutoff and resonance faders
(indices 16 and 17). Pressing a fader row stores `pattern_send_level_word(row_up)`
for the selected track. The top two rows of columns 0 to 3 hold the filter
controls: row_up 7 column 0 toggles the stock filter on flag (`8d587970` get,
`8d587934` set), and the other five pads select a filter type (`8d5878d4` get,
`8d58789c` set): row_up 7 columns 1..3 are SVF (10), ladder (16) and z lowpass
(9); row_up 6 columns 0..1 are z hipass (17) and dynamic (18). Selecting a
filter keeps the on flag. Filter changes publish through stock's
`8d4dc6dc(track, type, on)` to the audio side. The bottom row of columns 0 to 3
queues mute/unmute commands for loops 1 to 4 through the Looper side frame
(`live_input::side`, kind 1, command mark `0x1000`, kSlotMute op 4, 2-bit
sequence); `settings_poll` drains one command per call and retries until the
side frame is accepted. A loop is shown from `looper_mirror::gui()` word
`2 + 3 * loop`: bright red when its state is `kLoop` and its will-play bit is
clear, dim red for another `kLoop`, and dark otherwise; only `kLoop` loops
queue a command. Loopview pads set `kLedLoopview` (bit 14), bits 1..3 hold a
`kLoopviewRole*` role and bit 5 (`kLoopviewMark`) marks the current fader
level, filter on state, selected filter or muted loop; unused pads return 0.
Changing track or leaving Keys mode clears the queue and returns the normal
grid (the keys page toggle is skipped for this layout).

### User settings mode

The User button (CC 98) selects mode 3. Its pads show and change Launch XY
settings without the COM screen or any GUI input hook. Pads are counted from
the top row down:

- **Root keys**: row 2 (second from the top) has the seven white keys `C D E F G A
  B` in columns 0 to 6. Row 1 (top) has the black keys above their naturals:
  `C#` above `C` in column 0, `D#` above `D` in column 1, a gap in column 2,
  `F#`, `G#` and `A#` in columns 3 to 5, a gap in column 6, and `Brain` at
  column 7. Keys outside the chosen key/scale are dimmed (dim white for white
  keys, dim purple for black keys); chromatic has no dimmed keys, and an
  unresolved Brain shows only the saved root bright. Pressing a key sets the
  root note and turns Brain off. Pressing `Brain` turns Brain on and replaces
  both root and scale with the Brain's current root and scale; it shows
  `key/scale: brain`.
- **Scales**: row 3 columns 0 to 7 are `chromatic`, then `major`, `dorian`,
  `phrygian`, `lydian`, `mixolydian`, `minor` and `locrian`. Pressing a scale
  pad sets the scale and turns Brain off.
- **Custom scale**: the pad directly below `Brain` (row 2, column 8) selects
  `custom` (popup `scale: custom`). If Brain was on, it first copies the last
  known Brain key and mask; otherwise it keeps the current root and custom
  mask (all 12 notes by default). Holding the custom pad shows the 12-note
  keyboard in edit mode: the root stays green, included notes pulse white, and
  notes turned off are dim red. While the custom pad is held, pressing a note
  pad toggles that note off or on; the root cannot be turned off. Notes that
  are off are left out of the Keys scale. Releasing the custom pad ends the
  edit.
- **Launch quantization**: row 6, column 0 is one button that cycles through
  `off`, `1/32`, `1/16`, `1/8`, `1/4`, `1/2`, `1 bar` and `pattern` on each
  press.
- **New pattern length**: row 6, column 1 (next to launch quantization) cycles
  1 to 8 bars (default 1); new patterns created in Pattern view start at this
  length. It shows `new pattern length: N bars`.
- **Scene launch quantization**: row 6, column 3 (one-based column 4) cycles
  through the same choices as launch quantization.
- **Scene order**: row 6, column 4 (one-based column 5) toggles scene order
  between descending (purple, default) and ascending (light blue). It shows
  `scenes: descending` or `scenes: ascending`.
- Other pads are dark and do nothing. The old bottom-left Launch XY enable key
  and the old default Keys layout pad at row 6 column 7 are removed.

The selected root is green on the piano keys, the selected scale green, an
active launch or scene launch quantization button green, and the `Brain` pad
green when Brain is on. While Brain is on, the root and scale pads are not
selected. Custom scale edit pads set `kLedCustomEdit` (bits 5 and 6 together)
and bit 3 (`kLedCustomOff`) on off notes: the root is green, included notes
pulse white, and off notes are dim red. In the normal settings keyboard, white
keys are white and black keys purple; keys outside the chosen key/scale are dim
white or dim purple instead. Scale pads light blue, quantization buttons dim
white when off, Brain amber, and the scene order pad purple for descending or
light blue for ascending.
`key_state` sets bit 18 (`kLedSceneOrder`) for the scene order pad (bit 1 marks
ascending), bit 22 (`kLedSceneQuant`) for the scene launch quantization
button (bit 1 marks active) and bit 29 (`kLedNewPatternLength`) for the new pattern
length pad (bars - 1 in bits 1..3; green 1 bar, light blue 2, purple 3, amber
4, pink 5, bright pink 6, bright magenta 7, bright orange 8).

Each pad press is handled on the MIDI task and queued in order; the extension's
update callback calls `settings_poll(now_us)` on the controller path, which
saves the chosen values in `user/launchpad.cfg`, advances the scene delete hold
timer and shows a stock popup for about 2 seconds: `root note: C`, `scale:
dorian`, `key/scale: brain`, `launch quantization: 1/8`, `scene launch
quantize: 1/4`, `new pattern length: 2 bars`, `scenes: descending` or
`scenes: ascending`.
Quick presses apply in order; leaving settings mode clears queued actions.
Launch XY is on by default. Its enable setting has no pad key now and is
reserved for the COM menu. The settings are saved in
`user/launchpad.cfg` (`OXLP`, version 9 with the custom mask low/high bytes
and checksum; the saved Keys layout byte is legacy and every config version
loads on the keys page). Key and scale also save per project in the project
companion section `open-xy.launchpad` version 1 (`root`, `scale`, `brain`,
`custom_mask`), written only when `pattern_cc` is linked. Loading a project
resets to the saved config defaults, then applies that section without changing
`user/launchpad.cfg`; changing key or scale in User settings updates the config
defaults. Version 7 and older files load with the custom mask all 12 notes;
version 6 adds new pattern length; version 5 adds scene launch quantization;
versions 4 and older use scene launch quantization `1/32`; version 3 and older
use scene order descending; version 2 maps old Brain values to the Brain
setting; version 1 uses launch quantization `1/32`. Old scale
values keep their meanings: `chromatic`, `major`, `minor`, then the added
`dorian`, `phrygian`, `lydian`, `mixolydian`, `locrian` and `custom`; old Brain
value 3 and old root value 12 become the Brain setting. If Launch XY is off
in the saved settings, it releases held notes and resets page, bank and
per-track Keys octaves (track 3 starts one octave down again). The extension
blanks all other modes while Launch XY is off, except User settings mode stays
visible. No pad key turns Launch XY back on now. The stock COM and System menus
are untouched; a COM menu control for the enable setting is planned.

A launch follows the selected launch quantization. For a note division (`1/32`
to `1 bar`) the switch waits for the next boundary of that division in the
96-per-quarter transport clock, so `1/4` launches on the next quarter note.
`pattern` waits for the track's current pattern to wrap and play in full
before the new pattern starts. A launch pressed while stopped starts at once.
Each track keeps its own queued pattern; pressing another pattern on the same
track replaces it. `Context::grid.queued[track]` is the queued pattern index
plus 1, or 0 when none waits. Scene launches follow the separate scene launch
quantization setting in the same way.

In Pattern view the Launchpad LEDs show a playing or queued pattern with notes
pulsing in its notes colour (`status 0x92`): light blue on tracks 1 to 8 and
purple on tracks 9 to 16. Other patterns with notes are solid
light blue or purple; empty patterns and patterns the track does not hold are
dark, except an empty playing pattern which pulses dim white; on a muted track
the whole grid column is red, including missing pads (a
queued or playing pad pulses red). With Shift held only the next pattern pad
(the track's pattern count) is red and create-enabled; pads beyond it stay dark
and inert. In Scene mode the used current scene is
green, other used scenes purple and unused scenes dark; a queued scene pad
pulses like a queued pattern, green when current or purple otherwise, and in
the delete view every
written scene is red and pulsing. In Pattern delete view existing patterns with
notes are red, existing empty patterns amber, and missing/create pads dark; the
pad held past the 0.4 s delete hold pulses until release.
In Keys mode root pads are light blue, other notes white, chromatic notes
outside the stock Brain scale off, drum pads light blue (red when muted, off
without a sample), punch-in FX pads amber, the pitch bend pads on the keys page
and the velocity modifiers on the drum page green (pulsing while held), the
dim amber Clear notes and Clear parameters pads (pulsing while their 0.4 s hold
is armed), the red Undo pad above them (bright red when undo is available, dim
red when not; pulsing while its 0.4 s hold is armed),
keys page arpeggiator pads purple when on and dim white when off, and pads
outside the grid or MIDI range dark. In the Keys column 8 views the velocity
fader current row is light blue-green (33), the volume and send markers use light blue and light pink, the pattern pages show only the next pattern pad red while
Shift is held, the active send or mixer button pulses in its colour, and the
Left/Right arrows use the top-corner page colour (purple arpeggiator, light blue
filter).
On the filter page the on/off pad is green on and dim white off, the type pads
are light blue while on and dim white off, and the selected target and current
fader step use the target colour (amber cutoff, pink resonance, green envelope,
light blue key). A note actively playing on the selected track turns its keys pad
green, or red while stock has live recording armed or Record held (`keys_recording()`); on
a drum track the sounding drum pad flashes white unless it is muted. The active
mode button is green (including Scene mode) and the other dim white. In Pattern view the active page and bank arrows are
green and the others dim white. In User settings mode the active mode button is
green and the other three are dim white. In Keys mode the right column shows the
active track's pattern bars and the Send 1, Send 2, Mixer and Shift buttons, the
same as Pattern view, with no track-selection highlight. In both Pattern view
and Keys mode its top four length pads show the active pattern's bars 1 to 4
(white, with the playing bar pulsing light blue; dark without an active
pattern), or bars 5 to 8 in pink while a bar from 5 to 8 plays, and the grid highlights the selected track's
column (playing pattern light blue-green 33, other note pads dim light
blue-green 35); the fifth and sixth
send buttons are light pink and light blue, the seventh is the amber mixer button
and the Shift pad is red on the bottom; in Scene mode the right
column is dark; in User settings mode the right column is dark. In Scene mode,
unused scenes are dark, the used current scene is green and other used scenes
are purple. Performance mode shows the bottom-left 4x3 group of 12 percussion
punch-in FX pads red (`kLedPerformancePercussion`) and the bottom-right 4x3
group of 12 melodic punch-in FX pads amber, pulsing while held (white while
sounding); the three rows above
are the 24 tape-track keys (track 13, MIDI 53 to 76) purple, pulsing while
held and white while sounding; the top two rows are the FX I/FX II send rows
for tracks 1 to 8 (lower row 40% green, top row 80% light blue). Pressing a
send row previews both sends of that track live and releasing restores the
previous values. The Session button is amber.

This capability uses the `pattern_cc` queue and controller update, so an
extension turns on both:

```json
{"id": "launchpad", "name": "Launchpad session",
 "description": "Launchpad pads launch tracks' patterns with LED feedback.",
 "claims": [], "actions": [], "capabilities": ["pattern_cc", "pattern_notes"],
 "motion": true}
```

While Launch XY is on, every MIDI input that delivers a channel 1 note-on in the
grid range is taken, and any channel 1 CC 19 to 98 with a nonzero value changes
the track, page or mode, not only the Launchpad: a keyboard on channel 1 cannot
play notes 11 to 88. With Launch XY off, notes and controls behave as stock,
except that User (CC 98) can still open settings mode to re-enable it. Off, its
sites keep stock's bytes and its units (`pattern_notes`, `pattern_notes_hooks`)
are not linked. The sites, and why they are where they are, are in
[the firmware contract](abi-1.2.1.md#patterns-from-pad-notes).
OS 1.2.1 only.

## Bend keys

The `bend_keys` build capability gives `-` and `+` a second job: a pitch bend. Tap
Shift twice, the second release within 200 ms, and bend mode is set; the same double
tap clears it. A Shift press longer than 250 ms is a hold, not a tap. Each change
shows stock's popup in the middle of the screen: `+/- pitch bend activated`, then
`+/- pitch bend deactivated`.

While bend mode is set, a press of `-` or `+` is taken before stock sees it, so it
changes no octave and transposes no track. A press stays stock's when another control
or Shift is held, and on stock's tempo page, where the keys change the tempo; so bend
mode takes no other use of them, and Metronome's own job with them needs no case. A
held key bends the selected track at 600 cents a second, as far as the track's own
bend range, and letting go returns it the same way. A keyboard key held down does not
stop a bend. The latch holds no pitch, so a track left mid-bend is cleared at once.

The bend is stock's. The keys call the entry stock's strip dispatch calls,
`0x8d5974e0(0x860c6adc, track, pressure, 0)`, so the track's own bend range applies and
the voices of any engine move. Full deflection is 8191: a value goes out on a change, a
held one every 100 ms, and 0 on release. A settings extension turns it on:

```json
{"id": "bend_keys", "name": "Bend keys",
 "description": "A Shift double tap makes -/+ a momentary pitch bend; the next double tap gives back their stock keys.",
 "claims": [], "actions": [], "capabilities": ["bend_keys"]}
```

Off, its two sites keep stock's bytes and its unit (`bend_latch`) is not linked, so `-`
and `+` keep stock's job. OS 1.2.1 only.

## Master processor

A [master-processor extension](extensions/master-filter.md) supplies a stereo audio transform
and an authored panel through the SDK's shared master-processor capability, with one active processor at a time.
It uses the stock selector and the project companion service; it does not
intercept the controller recording events listed above.

## Live input processor

Declare `"live_input": true` to process the built-in mic, headset mic and
3.5 mm line input monitored on Aux 5. A collection may include one live input
processor. Selecting it in the builder or adding it with `--extension` enables
it whenever stock Aux 5 monitoring renders one of those sources.

Export `hooks` as usual (an empty `Hooks()` is valid) and supply these two
functions in `opxy::extensions::<id>`:

- `void reset_input()` discards retained audio. It runs before the first block
  and after a source change or a skipped block, immediately before processing resumes.
- `void process_input(i32* stereo)` transforms `opxy::block_frames` interleaved
  stereo Q31 frames at 44.1 kHz in place. Even indices are left. The buffer is
  borrowed for the callback.

To expose controls, declare `"live_input": {"controls": true}`, include
`<opxy/extension/LiveInput.hpp>`, and export `extern constexpr live_input::Controls
input_controls`. On Aux 5 M1, hold Shift to reach the first three rows on
encoders 2–4. The first encoder remains available to the monitor extension.
The last four rows are optional and use encoders 1–4 on a second page.
Shift + M1 switches pages when the second has a row, and releasing Shift
returns to the first page.

Each row declares its caption, choice captions, number of choices, and initial
index. Empty rows have no caption or choices. At least one row is required on
the first page. There are at most 32 choices per row and at most 18 total bits
of choice information (each row uses the smallest number of bits that fits
its declared count). The SDK checks defaults, storage, and the 31-byte
combined caption limit at build time. Choices last for the current session.

Supply `void prepare_input(const live_input::Parameters& parameters)`. It
receives the chosen indices in declaration order and the current Brain
pitch-class mask when available, with C in bit 0. The SDK does not interpret
choice indices; the extension decides what the controls and Brain mask mean.

The DSP callbacks run on the audio role. Use preallocated state and bounded work.
The callback runs before the monitored input is mixed into the dry and send
buses. Stock controls source selection, monitoring, feedback protection and
routing. This capability covers the Aux 5 monitoring path. The raw sampler
input uses its own path.

## Drumline page

A [Drumline-page extension](extensions/drumline-page.md) gives stock Drumline a second page
of one to four per-key parameters, with step locks, and processes each hit's
voice through the SDK's `drumline_page` capability. One extension per build owns
it; the builder offers it like a claim.

## Sample Studio

A [Sample Studio extension](extensions/sample-studio.md) puts an editor in stock's sample
library: `"sample_studio": {}` in `extension.json`, an editor and a player
exported from `extension.cpp`, and its artwork, `sample_studio.svg`. One
extension per build owns it. Beside a master processor, one handler runs both
on the master bus's sites (`MasterBus.cpp`): the master processor's stage, then
the studio's player.

## Change the SDK for an extension

Reuse first: read the events table. Most needs are a subscriber that filters an
existing event.

**Widen an event** when it fires too rarely for you: a track other than the
selected one, notes while stopped, keyboard keys. Relax the filter at the
existing site and add fields to its event struct (`LiveNote`, `Control`) that
let every current subscriber keep its behavior: a `selected` or `recordable`
flag it now tests. Do not add a second site for the same stage.

If the event's name stops being true, rename it, and change its parameters if
needed, in the same pull request. Extensions build from source in this
repository, so update every subscriber there, and the profile's `events` tags.
Prefer a new field in the event struct to a new callback parameter. For
example, notes from every track, playing or stopped, widen the onset event to
an `input_note_on` that carries `selected` and `recordable`; capture tests
`recordable`.

**Add an event** only for a stage, thread or kind no event covers: a member of
`Hooks`, its parameter in the full constructor and its `with_` builder (the
build reads the event list from the builders). The pull request states:

- the event's name, by what it delivers and its scope;
- its stage, access (observe, transform or claim), thread and host;
- each firmware site, tagged with `events` and the `extensions` service, and
  how it was found and verified in the stock OS;
- why widening an existing event would not serve.

Extensions name their callbacks, so adding one changes none of them. Renaming
or widening one updates every extension in the same pull request.

**Add a claim** with one registry entry in [`profiles/extensions.json`](../profiles/extensions.json): its
`label`, `key` and optional `chords` (queued keys only). Nothing else changes; the runtime reads claims from the
generated registry. Never add a per-claim field to the collection or a
per-claim branch to the runtime.

**Add a capability** for a build-time setting the SDK owns: a registry entry
(`{}`, or `{"setting": {...}}` with a range whose every value has reviewed bytes
in its edit's `choices`), a profile service of the same name used only by it,
and that service's reviewed edits. Its edits are fixed bytes, never hooks, and at
least one has no `choices` and differs from stock: that edit tells the builder and
`sdk.py settings` from an image whether the capability is on, even when a setting's
bytes equal stock's. Each capability also brings an audit module (like
[`tooling/release_floor.py`](../tooling/release_floor.py)) that checks its sites and
encodings, called from `configuration()` in `tooling/native/settings.py`. A build capability
whose service changes the code generated for every machine (as `idle` changes the
voice and effect adapters) says so with `"adapters": true`: a test compares every
fixture machine's generated sources with and without each build capability against
that mark, and browser kits refuse such a capability ([builder](builder.md#capabilities)).

**Add an action** with a registry entry (and its `requires`, if one claim must
grant it), a bit in
[`ExtensionRuntime.hpp`](../sdk/platform/common/extension/ExtensionRuntime.hpp) in registry
order (a test keeps them in step), its function appended to `Actions`, and its
stock work in the version adapter,
[`ExtensionStock.cpp`](../sdk/platform/opxy-1.2.1/extension/ExtensionStock.cpp), never
in the extension. The runtime already decides when it is granted. An action that drives a stock path the SDK hooks (playing a
note reaches the live-note sites) says how it avoids re-entry: events raised
during a callback are dropped. An action that changes stock state uses one
stock undo transaction. A claim exists only where stock behavior would
otherwise conflict: say what stock already does with that gesture.

## Verify

An extension's tests are its `tests/*.cpp`: each is a host program that returns
0 when its checks pass, built with the SDK headers and the extension's folder
on the include path. Drive the callbacks as the runtime does, with a fake
`Actions` table for the writes (capture's
[`gesture.cpp`](https://github.com/etcetc000/open-xy-core-machines/tree/main/extensions/capture/tests/gesture.cpp) does). `sdk.py test --extension`
and `sdk.py catalog test` run them. When constructing `Control` or `Actions` in a
host test, use their constructors. Designated initializers are unavailable
because these types have constructors.

For SDK changes, run `python sdk.py check`, then the full
[native release verification](build.md#release-verification). The SDK's own
tests exercise callback ordering, exclusive claims, the registry, grants from
data, every hook's events, stale-context and unauthorized edits, and the
adapter end to end with stock boundary doubles and the SDK's probe extension
([`tests/fixtures/extension_probe`](../tests/fixtures/extension_probe/extension.cpp)). Device scheduling still requires
testing the exact built image.

## Named hook points

Declare `"hooks": [{"site":"player.note_on","to":"observe"}]` in `extension.json`.
Declare `constexpr Hooks hooks{};` and the named function in the extension's usual
namespace. The SDK checks its type and adds it to the extension's table. A table
must not subscribe twice to the same event. Dispatch follows collection order.
The existing claim and action checks still apply.

| Site | Function pointer type in `opxy::extensions` |
| --- | --- |
| `player.note_on` | `OnRecordableNoteOn` |
| `player.note_off` | `OnSelectedNoteOff` |
| `recorder.tick` | `OnRecordingTick` |

Each profile entry in [hooks.json](../profiles/opxy-1.2.1/hooks.json) references
the authenticated stock preimages and the existing dispatcher. Several subscribers
share one dispatcher at each site.

## Local platform extensions

To prototype a missing service, add `"platformExtensions": ["platform/demo"]` to
a local machine or extension and put this in `platform/demo/platform-extension.json`.

```json
{
  "schema": 1,
  "id": "demo",
  "status": "prototype",
  "sdk": {"version": "2.0.0"},
  "profile": "opxy-1.2.1",
  "headers": "include",
  "units": [{"source": "service.cpp", "role": "gui"}],
  "requires": []
}
```

Keep public prototypes under `include/opxy/experimental/demo/`. Only the owner
can include them. Omit `headers` for an implementation-only service. List each
C++ or assembly unit with a `gui`, `audio`, `sequencer` or `hook` role. The role
documents the callback restrictions. Named subscriptions use one C++ hook unit
with the target functions in the global namespace. A dependency names another
declared prototype ID. Missing dependencies and cycles fail.

Pass `--allow-local-platform-extensions` explicitly to `sdk.py test`,
`compile` or `build`. Supply `--stock-os` for local address hooks. These hooks
require `at`, four stock bytes in `expect`, `kind` (call or jump), a bounded
function symbol in `to` and a `reason`. The same instruction, range, loader,
reservation and reconstruction checks apply. Supply the flag again to verify
a development package. Output package directories must end in `-dev`. Startup
uses `DEV`. The compile report and manifest record prototype identities and
file hashes. The catalog, browser builder and site distribution reject prototypes.

For a necessary change to an existing platform source, list `patches` with
a relative unified diff `file` and a `baseline` mapping one SDK path to its
original SHA-256. An optional `sdk.commit` pins the exact checkout for patches.
Rebase when the baseline changes. Only the temporary compiler tree receives
changes. [Protected inputs](../sdk/protected.json), including the validation
code and profiles, remain under SDK control. Native code is trusted and
unsandboxed. A successful build gives no hardware or recovery guarantee.

### Hand a prototype to the SDK team

From the machine repository, run
`python ../open-xy/sdk.py test --machine . --allow-local-platform-extensions`.
Keep a regression test that shows the missing behavior. A local manifest
can declare a new service before the SDK has a feature name for it. The
`experimental` list is for features already recognized by this SDK.

Use the [SDK request form](https://github.com/etcetc000/open-xy/issues/new?template=sdk-request.yml).
Include the smallest public call site, SDK revision, target profile, test
command and observed result. Attach only redistributable sources and diffs.
Keep firmware, private machine code and device data out of the request.

Open a separate SDK PR against `staging` for the shared API, implementation,
adapter, tests and documentation. Reviewers can reproduce the local prototype
from its pinned inputs. After adoption, replace the experimental includes and
remove the local manifest entry, patches and units. Build again without the flag
and recheck sound, graphics, memory, saves and CPU before submission.
