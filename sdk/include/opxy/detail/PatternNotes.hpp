#pragma once
#include <opxy/core/Types.hpp>

// The pattern_notes build capability (docs/extensions.md#patterns-from-pad-notes):
// the Launchpad Mini MK3 pad page (0: patterns 1 to 8, 1: patterns 9 to 16),
// track bank (0: tracks 1 to 8, 1: tracks 9 to 16), the view mode (0 Pattern
// view, 1 Keys mode, 2 Scene mode, 3 User pad settings, 4 Performance mode),
// the active track (0..15, stock's selected track in Keys mode too), and the
// pad LED state. In Pattern view and Keys mode the right column works on the
// active track; Keys mode has no track selection. The top four buttons arm and
// confirm the active pattern's length: the first tap starts only the target pad
// pulsing red (bars 1 to 4, or bars 5 to 8 when the Shift pad is held at that
// tap) with all other bar pads dark, and a second tap on the same pulsing
// button confirms the change; a different bar button replaces the armed
// target. The fifth and sixth are the FX I and FX II send buttons, the seventh
// is the amber mixer button, and the bottom red button (CC 19) is the generic
// Shift pad. In
// Pattern view pressing a send or mixer button shows a fader page on every
// track column: releasing it without a change latches the page with persistent
// values, while changing a value while held previews live and restores the
// previous live values on release. In Keys mode tapping Send 1, Send 2 or
// Mixer switches column 8 to that fader view for the active track, tapping the
// same button again closes it, and another switches it; holding one previews
// live values in column 8 only and restores them and the previous view on
// release. In Expanded view and loopview column 8 has no fader view, so Send
// 1, Send 2 and Mixer do nothing there; the bar buttons and Shift pad work. Empty existing patterns are dim white; with
// the Shift pad held, only the next pattern pad is red and tapping it creates
// and launches the next pattern. Scene mode turns all
// 64 pads into scenes 1 to 64; only used scenes are lit, and a queued scene
// pulses until it launches. Holding Scene and
// tapping an empty scene saves the active scene there; holding Scene and
// tapping Session saves it to the next empty scene. Releasing Scene after a
// save returns to Pattern view. Holding Scene 0.4 s in Scene mode turns used
// scenes red and pulsing; a pad press deletes that scene, and pressing Scene
// again or another mode button leaves delete view. Holding Session 0.4 s in
// Pattern view enters the Pattern delete view; holding a pattern pad 0.4 s
// makes that pad pulse, and releasing it deletes that pattern. In Keys mode on an instrument
// track, Keys mode always starts on the keys page and pressing Keys again
// toggles to expanded view, which shows only the 8x8 isomorphic grid. The
// keys page is a 6x6 isomorphic grid, pitch bend pads and the dim amber Clear
// pads and red Undo pad in column 7, and a top-corner page in rows 1 and 2:
// - Arp page (default): a 2x4 arpeggiator grid at top-left. Column 1 is on/off
//   (top) and hold (bottom); columns 2 to 4 are up/down pairs for rate, type
//   and range.
// - Filter page: all 7 pads of row 1 are On/off, filter type left, filter type
//   right, then Frequency, Resonance, Envelope and Key selectors; the 7 pads of
//   row 2 form a horizontal fader for the selected filter target.
// The Clear notes pad is column 7 row 5 and the Clear parameters pad is
// column 7 row 6, on every top-corner page (dim amber; long press 0.4 s arms
// the pad pulsing; tap the same pad to clear or the other Clear pad to
// cancel). The red Undo pad is column 7 row 4 above them: it is steady red when
// stock's single-track undo is available and dim red when it is not; hold it
// 0.4 s (the pad pulses) and release to undo the last recorded playing.
// Left/Right arrows switch the top-corner page between Arp and Filter;
// Shift+Left/Right steps column 8 instead. Column 8 is the selected column 8
// view (pattern launch by default, then velocity, volume and the FX I/II
// sends), changed by the right-column Send 1/Send 2/Mixer buttons and
// Shift+Left/Right. In expanded view and loopview there is no top corner or
// column 8 view, so arrows do nothing. The velocity fader sets the velocity of
// notes sent to the active track in Keys mode. In the keys patterns views the
// Shift pad gates creating: while Shift is held only the next pattern pad is
// red and tapping it creates and launches the next pattern; without Shift it
// is dark and inert.
// On a drum track the 6x4 sample box occupies the bottom-left of columns 1
// to 6, the top corner holds the same Arp and Filter pages, the Clear pads are
// at column 7 rows 5 and 6, and the selected column 8 view fills column 8.
// Column 7 rows 7 and 8 are the two green drum velocity modifiers: hold the
// upper one while you hit a drum pad to raise the hit velocity by 48, or the
// lower one to lower it by 48 (both held: no change). Drum hits normally use
// the drum velocity level (default row 5 = 96, separate from the Keys default
// of 127); column 8 velocity in drum mode sets that drum level. Holding the Shift pad
// and tapping a drum pad turns its level down to muted or restores its saved
// level. Performance mode opens when
// Session is released in Pattern view, and shows the 24 punch-in effects in the
// bottom three rows: 12
// percussion effects bottom-left (red, with the role bit
// kLedPerformancePercussion) and 12 melodic effects bottom-right (amber). The next three rows play the 24
// tape-track keys (track 14, zero-based 13), and the top two rows set the send
// levels of tracks 1 to 8 (lower row 40%, top row 80%) as a preview that
// restores the previous live values on release.
namespace opxy { namespace pattern_notes {

// Mode values for mode() and set_mode().
const u32 kModePatterns = 0, kModeKeys = 1, kModeScenes = 2, kModeSettings = 3,
          kModePerformance = 4;
// Pattern view fader modes for send_mode(): FX I and FX II send faders, and
// track volume faders for the mixer (CC 29).
const u32 kSendModeOff = 0, kSendModeFx1 = 1, kSendModeFx2 = 2, kSendModeVolume = 3;
// Note-outside-scale state bit: in Keys mode a chromatic-mode note outside the
// stock Brain scale is shown off (the root stays light blue); in User settings
// mode a piano key outside the chosen key/scale is shown dimmed.
const u32 kLedOutOfScale = 32768;
// Keys column 8 views in drum and keys page instrument Keys mode, in cycle
// order: patterns 1-8 (pattern launch, the default), patterns 9-16 when the
// active track has notes there, velocity, volume, send 1 and send 2.
// keys_column8() returns one of these values, or kKeysColumn8None outside
// drum/keys page Keys mode (including expanded view and loopview).
const u32 kKeysColumn8Patterns1 = 0, kKeysColumn8Patterns2 = 1,
          kKeysColumn8Velocity = 2, kKeysColumn8Volume = 3,
          kKeysColumn8Send1 = 4, kKeysColumn8Send2 = 5,
          kKeysColumn8None = 0xffffffff;
// Keys view top-corner pages in drum and keys page layouts: arpeggiator
// controls (default) and filter controls. keys_corner() returns one of these,
// or kKeysCornerNone in expanded view, loopview or another mode.
// kKeysCornerBars is retained for compatibility only and is never returned.
const u32 kKeysCornerBars = 0, kKeysCornerArp = 1, kKeysCornerFilter = 2,
          kKeysCornerNone = 0xffffffff;
// Keys mode on a track whose machine is loopview: a control layout replaces
// the note grid. kLedLoopview marks an active loopview pad or a Keys top-corner
// filter pad; bits 1..4 hold a role (kLoopviewRole*) and bit 5 (kLoopviewMark)
// marks the current fader level, filter on/off state, selected filter, selected
// filter target, fader step or muted loop. The Keys filter page uses Cutoff,
// Resonance, FilterEnvelope and FilterKey for its four selector pads and the
// horizontal fader, FilterOn for its on/off pad, and FilterChoice for the filter
// type left/right pads.
const u32 kLedLoopview = 16384;
const u32 kLoopviewRoleShift = 1, kLoopviewRoleMask = 0x1e;
const u32 kLoopviewRoleSendFx1 = 1, kLoopviewRoleSendFx2 = 2,
          kLoopviewRoleCutoff = 3, kLoopviewRoleResonance = 4,
          kLoopviewRoleFilterOn = 5, kLoopviewRoleFilterChoice = 6,
          kLoopviewRoleLoopMute = 7,
          kLoopviewRoleFilterEnvelope = 8, kLoopviewRoleFilterKey = 9;
const u32 kLoopviewMark = 32;
// User settings pad role bits and Scene mode state bits in key_state().
// kLedCustomEdit (bits 5 and 6 together) marks a custom-scale edit keyboard
// note; bit 3 (kLedCustomOff) marks a note that is off. The root keeps its
// white/black key role with bit 1 selected (green).
const u32 kLedWhiteKey = 512, kLedBlackKey = 1024, kLedScale = 2048,
          kLedQuant = 4096, kLedBrain = 8192,
          kLedKeyMode = 128, kLedCustomEdit = 96, kLedCustomOff = 8;
const u32 kLedSceneCurrent = 65536, kLedSceneUsed = 131072,
          kLedSceneOrder = 262144, kLedSceneQuant = 4194304,
          kLedSceneDelete = 8388608;
// Performance mode pad role bits in key_state().
const u32 kLedPerformanceTape = 524288,
          kLedPerformanceSendLow = 1048576,
          kLedPerformanceSendHigh = 2097152;
// Column 7 green modifier pads in key_state(): on the keys page row 7 (row_up
// 1) bends up and row 8 (row_up 0) bends down; on the drum page the same two
// pads raise and lower the drum hit velocity by 48 while held. Bit 2 marks the
// pad held.
const u32 kLedPitchBendUp = 16777216,
          kLedPitchBendDown = 33554432;
// Bit 23 (kLedUndo) marks the red Undo pad above the Clear pads (column 7 row
// 4) on the keys and drum pages: bit 2 is set when stock's single-track undo is
// available (bright red; dim red when clear) and bit 4 while the 0.4 s hold is
// armed (the pad pulses). Bit 6 (kLedClear) marks the dim amber Clear notes pad
// (column 7 row 5) and Clear parameters pad (column 7 row 6) on the keys and
// drum pages, with bit 4 set while the 0.4 s hold is armed (the pad pulses).
// kLedDrumMute is a legacy
// alias of the same bit for the removed drum mute pad. kLedPatternBar is
// retained for compatibility and is no longer set: the top-left pattern bars
// are removed and pattern length is armed from the right column instead.
// Pattern view: holding Session 0.4 s enters delete view (used patterns bright
// red, empty patterns amber); holding a pattern pad 0.4 s makes that pad pulse
// and releasing it deletes that pattern.
// Scene pad bit 27 marks the queued scene; the scene pad pulses in its colour.
const u32 kLedPatternBar = 67108864,
          kLedSceneQueued = 134217728,
          kLedPerformancePercussion = 268435456,
          kLedNewPatternLength = 536870912,
          kLedArpToggle = 1073741824,
          kLedArpOption = 2147483648u,
          kLedUndo = 8388608,  // same bit as kLedSceneDelete; Keys mode only
          kLedDrumMute = 64,
          kLedClear = 64;
// Scene mode shows 64 pads: scenes 1 to 64 (stock scene indices 0 to 63).
const u32 kSceneUiScenes = 64;

// Launch XY on or off (the saved enable setting). The Launchpad has no key
// that changes this now; it is kept for a future COM menu control. Off, the
// extension blanks LEDs.
u32 enabled() __asm__("sdk_pattern_notes_enabled");

u32 page() __asm__("sdk_pattern_notes_page");
void set_page(u32 value) __asm__("sdk_pattern_notes_set_page");

// Pattern view track bank: 0 is tracks 1 to 8, 1 is tracks 9 to 16. Left and
// Right arrows select them; connect and turning Launch XY off reset to 0.
u32 track_bank() __asm__("sdk_pattern_notes_track_bank");
void set_track_bank(u32 value) __asm__("sdk_pattern_notes_set_track_bank");

// 0 is Pattern view (Session), 1 is Keys mode (Keys), 2 is Scene mode (Drums
// button, green scene button), 3 is the User pad settings mode (User) and 4
// is Performance mode (Session released in Pattern view).
u32 mode() __asm__("sdk_pattern_notes_mode");
void set_mode(u32 value) __asm__("sdk_pattern_notes_set_mode");

// Nonzero while Keys mode shows the loopview layout: Keys mode is open and the
// selected track's machine is loopview. Leaving the track or Keys mode returns
// the normal Keys grid and clears pending loop commands.
u32 keys_loopview() __asm__("sdk_pattern_notes_keys_loopview");

// The XY's selected track as shown by stock (0..15 while valid, else the active
// Keys track). Pattern view highlights this track's column and falls back to
// its current pattern; Keys mode follows it.
u32 selected_track() __asm__("sdk_pattern_notes_selected_track");

// The Keys track 0..15 (track 1..16), the same as the XY's active track.
// Keys mode follows the XY selected track and the right column does not select
// a track. Keys notes route to this track, and the arpeggiator, pitch bend,
// Clear pads, column 8 fader views and right-column length buttons act on it
// and its current pattern.
u32 keys_track() __asm__("sdk_pattern_notes_keys_track");

// Nonzero while stock is recording live notes (Record held, or recording
// latched on with Record+Play). Actively playing instrument notes in Keys mode
// are green normally and red while this is set.
u32 keys_recording() __asm__("sdk_pattern_notes_keys_recording");

// Pattern view LED data. The active pattern as track * 16 + pattern + 1, or 0
// when unavailable: the last pattern triggered from the pad, or else the
// current pattern of stock's selected track. A pattern's length in bars
// (1..8), or 0 for an invalid track or pattern. The active bar (1..8) of the
// track's current pattern while playing, or 0 while stopped or unavailable.
u32 active_pattern() __asm__("sdk_pattern_notes_active_pattern");
// Compatibility alias for active_pattern().
u32 held_pattern() __asm__("sdk_pattern_notes_held_pattern");
u32 pattern_bars(u32 track, u32 pattern) __asm__("sdk_pattern_notes_pattern_bars");
u32 pattern_playing_bar(u32 track) __asm__("sdk_pattern_notes_pattern_playing_bar");

// Current column 8 view in drum or keys page instrument Keys mode, or
// kKeysColumn8None in expanded view, loopview or another mode. Column 8 view
// changes with the right-column Send 1/Send 2/Mixer buttons or
// Shift+Left/Right; Left/Right alone switch the top-corner page.
u32 keys_column8() __asm__("sdk_pattern_notes_keys_column8");
// Current Keys top-corner page (kKeysCornerArp or kKeysCornerFilter) in drum
// or keys page instrument Keys mode, or kKeysCornerNone in expanded view,
// loopview or another mode. Left/Right arrows switch between the two pages and
// wrap. kKeysCornerBars is never returned.
u32 keys_corner() __asm__("sdk_pattern_notes_keys_corner");
// Nonzero when pattern create pads are active: the Shift pad is held in
// Pattern view or in a Keys column 8 patterns view. Pattern LEDs use it: empty
// existing patterns are dim white, and with this set only the next pattern pad
// (the track's pattern count) is red; without it the next pattern pad stays
// dark and inert.
u32 pattern_create_shift() __asm__("sdk_pattern_notes_pattern_create_shift");
// Current fader row (0..7) for the velocity, volume or send fader column 8
// views, or 0xffffffff when no fader view is active. While a Send or Mixer
// button is held in Keys mode it returns the live preview row for the active
// track. Velocity rows give 16, 32, 48, 64, 80, 96, 112 and 127. Keys tracks
// default to row 7 (127); drum tracks have their own velocity row, defaulting
// to row 5 (96) so the velocity modifier pads can raise and lower it. Volume
// uses rows 1..7 with row 0 as the mute pad, as the Pattern view mixer does.
u32 keys_column8_fader() __asm__("sdk_pattern_notes_keys_column8_fader");
// Pattern view fader state. send_mode is kSendModeOff, kSendModeFx1,
// kSendModeFx2 or kSendModeVolume; a latched (tapped) page stays until closed
// and its values persist, while a held fader button turns every track column
// into a temporary fader and restores the previous live values on release.
// send_fader(track) is the track's current level as a fader row, or 0xffffffff
// when unavailable. Send faders use rows 0 (bottom, off) to 7 (top, 100%).
// Volume faders use rows 1 to 7 as seven linear Q31 steps (row 1 just above
// the mute pad, row 7 maximum), with stock's default volume on row 5 (third row
// from the top); row 0
// (bottom) is the mute pad and is not returned as a level.
u32 send_mode() __asm__("sdk_pattern_notes_send_mode");
u32 send_fader(u32 track) __asm__("sdk_pattern_notes_send_fader");

// Pad LED state for a pad at column 0..7 and row_up 0..7 (0 bottom). Keys
// mode: bit 0 = note in range, bit 1 = root pitch class, bit 2 = held,
// bit 3 = drum pad (bottom-left 6x4 box on a drum track), bit 4 = punch-in FX
// pad (Performance mode only), bit 5 = muted drum pad, bit 6 = Clear notes or
// Clear parameters pad (kLedClear, column 7 rows 5 and 6; bit 4 also set while
// the 0.4 s hold is armed and it pulses), kLedUndo (bit 23) = Undo pad
// (column 7 row 4; bit 2 set when undo is available, bit 4 set while the
// 0.4 s hold is armed and it pulses), bit 8 = a note is sounding on
// the selected track, bit 15 = a chromatic note outside the stock Brain scale
// (off) or a User settings piano key outside the chosen key/scale (dimmed);
// keys page instrument Keys mode adds kLedPitchBendUp (bit 24) and
// kLedPitchBendDown (bit 25) on the two pitch bend pads of column 7; the drum
// page sets the same two bits on its column 7 velocity up/down pads. In drum
// and keys page Keys mode the top-corner pages use arpeggiator or filter pads
// as described for kLedLoopview above; loopview Keys mode (keys_loopview())
// uses kLedLoopview roles in the same way; unused pads are 0.
// Performance mode: bit 0 = in the bottom-left 4x3 drum
// group or bottom-right 4x3 instrument group, bit 4 = punch-in FX pad, bit 2 =
// held; tape keys set kLedPerformanceTape (bit 8 sounding), and the top two
// send rows set kLedPerformanceSendLow (lower row, 40%) or
// kLedPerformanceSendHigh (top row, 80%). User settings mode: bit 9 = white piano key, bit 10 = black piano key,
// bit 11 = scale pad, bit 12 = quantization pad, bit 13 = Brain pad;
// bit 7 (kLedKeyMode) = legacy default Keys layout role, no longer set by the
// capability;
// kLedCustomEdit (bits 5 and 6) with bit 3 (kLedCustomOff) marks custom-scale
// edit keyboard notes;
// bit 1 marks the selected or active pad; bit 18 = scene order pad (bit 1
// marks ascending); bit 22 = scene launch quantization button (bit 1 marks a
// non-off choice). The new pattern length pad (bit 29) stores bars - 1 in bits
// 1..3 (1 to 8 bars). Scene mode: 0 for an unused scene; otherwise bit 0
// is set, bit 16 = current scene, bit 17 = used/saved scene, and bit 23 marks
// delete view (used scenes show red and pulsing). Other pads are dark.
u32 key_state(u32 column, u32 row_up) __asm__("sdk_pattern_notes_key_state");
// Fills all 64 pad states in one pass (index row_up * 8 + column). Use this
// instead of 64 key_state calls when redrawing a frame.
void key_states(u32* states) __asm__("sdk_pattern_notes_key_states");

// Call once per update (for example from motion with the low 32 bits of
// motion time in microseconds): applies a queued User pad setting change,
// saves it, shows the stock popup, and advances the button and pattern-delete
// hold timers.
void settings_poll(u32 now_us = 0) __asm__("sdk_pattern_notes_settings_poll");

// Pattern delete view: nonzero while Pattern view shows non-empty patterns red
// and empty existing patterns amber so a long press on a pattern pad deletes
// that pattern.
u32 pattern_delete_view() __asm__("sdk_pattern_notes_pattern_delete_view");
// Pattern delete hold: the held pattern as track * 16 + pattern + 1 while the
// pad has passed the 0.4 s hold threshold in the Pattern delete view, else 0.
// The extension pulses that pad until release.
u32 pattern_delete_hold() __asm__("sdk_pattern_notes_pattern_delete_hold");

// Nonzero while a right-column pattern length target is armed by the first
// tap in Pattern view or Keys mode: bits 0..3 hold the lower bar 1..4, and bit
// 4 (0x10) is set when the Shift pad was held at that first tap (bars 5 to 8).
// The extension turns every bar pad dark except the target bar pad, which
// pulses red. A second tap on the same button confirms the length; pressing
// another bar button replaces the armed target; releasing a button or pressing
// a pattern pad does not change the length.
u32 pattern_length_hold() __asm__("sdk_pattern_notes_pattern_length_hold");

// Reset page, bank, held notes and faders (restoring a held temporary fader
// and performance send preview when the same project and generation are still
// loaded). Call on disconnect or before reinitialising the pad.
void reset() __asm__("sdk_pattern_notes_reset");

}}
