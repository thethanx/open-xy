#pragma once
#include <opxy/types.hpp>

// The pattern_notes build capability (docs/extensions.md#patterns-from-pad-notes):
// the Launchpad Mini MK3 pad page (0: patterns 1 to 8, 1: patterns 9 to 16),
// track bank (0: tracks 1 to 8, 1: tracks 9 to 16), the view mode (0 Pattern
// view, 1 Keys mode, 2 Scene mode, 3 User pad settings, 4 Performance mode),
// the selected track (0..7, chosen by the right column CCs 19..89 in Keys
// mode), and the pad LED state. In Pattern view the right column is the track
// column: the top four buttons show/set the active pattern's length on release
// (short press bars 1 to 4, long press bars 5 to 8; bars 5 to 8 show pink),
// the fifth and sixth are the FX I and FX II send buttons, the seventh is
// the amber mixer button, and the bottom purple button (CC 19) is the pattern
// select modifier. A tap on a send or mixer button latches that fader page with
// persistent values; holding one turns every track column into a temporary
// fader and restores the previous live values on release. Scene mode turns all
// 64 pads into scenes 1 to 64; only used scenes are lit. Holding Scene and
// tapping an empty scene saves the active scene there; holding Scene and
// tapping Session saves it to the next empty scene. Releasing Scene after a
// save returns to Pattern view. Holding Scene 0.5 s in Scene mode turns used
// scenes red and pulsing; a pad press deletes that scene, and pressing Scene
// again or another mode button leaves delete view. In Keys mode on an instrument
// track, Keys mode starts in the saved default key layout (full or hybrid)
// and pressing Keys again toggles the hybrid layout: a 6x6 isomorphic grid,
// 12 melodic punch-in FX in a 2x6 box at the top, pitch bend pads in column 7
// (bottom row down, row above up), the arpeggiator toggle and three option
// pads above them in column 7, and the active pattern's eight bars in column
// 8. On a drum track the 6x4 sample box occupies the bottom-left of columns 1
// to 6, the arpeggiator controls are in column 7, the active pattern's eight
// bar pads fill column 8, and the red mute modifier pad is the bottom pad of
// column 7 (hold it and tap a drum pad to mute or restore that pad's saved
// volume). Performance mode opens when
// Session is released in Pattern view, and shows the 24 punch-in effects in the
// bottom three rows: 12
// percussion effects bottom-left (red, with the role bit
// kLedPerformancePercussion) and 12 melodic effects bottom-right (amber). The next three rows play the 24
// tape-track keys (track 14, zero-based 13), and the top two rows set the send
// levels of tracks 1 to 8 (lower row 30%, top row 75%).
namespace opxy { namespace pattern_notes {

// Mode values for mode() and set_mode().
const u32 kModePatterns = 0, kModeKeys = 1, kModeScenes = 2, kModeSettings = 3,
          kModePerformance = 4;
// Pattern view fader modes for send_mode(): FX I and FX II send faders, and
// track volume faders for the mixer (CC 29).
const u32 kSendModeOff = 0, kSendModeFx1 = 1, kSendModeFx2 = 2, kSendModeVolume = 3;
// Keys mode state bit: a chromatic-mode note outside the stock Brain scale
// (shown off; the root stays light blue).
const u32 kLedOutOfScale = 32768;
// User settings pad role bits and Scene mode state bits in key_state().
const u32 kLedWhiteKey = 512, kLedBlackKey = 1024, kLedScale = 2048,
          kLedQuant = 4096, kLedBrain = 8192, kLedEnable = 16384,
          kLedKeyMode = 128;
const u32 kLedSceneCurrent = 65536, kLedSceneUsed = 131072,
          kLedSceneOrder = 262144, kLedSceneQuant = 4194304,
          kLedSceneDelete = 8388608;
// Performance mode pad role bits in key_state().
const u32 kLedPerformanceTape = 524288,
          kLedPerformanceSendLow = 1048576,
          kLedPerformanceSendHigh = 2097152;
// Keys hybrid pitch bend pad role bits in key_state(): row 1 bends up, row 0
// bends down; bit 2 marks the pad held.
const u32 kLedPitchBendUp = 16777216,
          kLedPitchBendDown = 33554432;
// Keys hybrid/drum pattern bar pads (column 8, all eight rows): bit 2 marks
// bars 5 to 8 (pink), bit 4 marks the playing bar. Bit 6 marks the drum page's
// red mute modifier pad (bottom of column 7).
// Pattern view: holding Session 0.5 s enters delete view (used patterns bright
// red, empty patterns amber); tapping a pad deletes that pattern.
// Scene pad bit 27 marks the queued scene; the scene pad pulses in its colour.
const u32 kLedPatternBar = 67108864,
          kLedSceneQueued = 134217728,
          kLedPerformancePercussion = 268435456,
          kLedNewPatternLength = 536870912,
          kLedArpToggle = 1073741824,
          kLedArpOption = 2147483648u,
          kLedDrumMute = 64;
// Scene mode shows 64 pads: scenes 1 to 64 (stock scene indices 0 to 63).
const u32 kSceneUiScenes = 64;

// Launch XY on or off (the enable setting). Off, the extension blanks LEDs.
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

// The selected track 0..7 (track 1..8). The right column selects it in Keys
// mode, and stock's selected-track byte follows it so pattern and Keys routing
// use that track.
u32 selected_track() __asm__("sdk_pattern_notes_selected_track");

// Pattern view LED data. The active pattern as track * 16 + pattern + 1, or 0
// when unavailable: the pattern selected with the purple button or last
// triggered from the pad, or else the current pattern of stock's selected
// track. selected_pattern() returns the same value only while the pattern was
// chosen with the purple pattern select button, so its pad can show purple.
// A pattern's length in bars (1..8), or 0 for an invalid track or pattern. The
// active bar (1..8) of the track's current pattern while playing, or 0 while
// stopped or unavailable.
u32 active_pattern() __asm__("sdk_pattern_notes_active_pattern");
u32 selected_pattern() __asm__("sdk_pattern_notes_selected_pattern");
// Compatibility alias for active_pattern().
u32 held_pattern() __asm__("sdk_pattern_notes_held_pattern");
u32 pattern_bars(u32 track, u32 pattern) __asm__("sdk_pattern_notes_pattern_bars");
u32 pattern_playing_bar(u32 track) __asm__("sdk_pattern_notes_pattern_playing_bar");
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
// pad (top-left 6x2 group on a drum track), bit 5 = muted drum pad, bit 6 =
// drum mute modifier pad (bottom of column 7), bit 8 = a note is sounding on
// the selected track, bit 15 = a chromatic note outside the stock Brain scale
// (off); hybrid instrument Keys mode adds kLedPitchBendUp (bit 24) and
// kLedPitchBendDown (bit 25) on the two pitch bend pads of column 6.
// Performance mode: bit 0 = in the bottom-left 4x3 drum
// group or bottom-right 4x3 instrument group, bit 4 = punch-in FX pad, bit 2 =
// held; tape keys set kLedPerformanceTape (bit 8 sounding), and the top two
// send rows set kLedPerformanceSendLow (lower row, 30%) or
// kLedPerformanceSendHigh (top row, 75%). User settings mode: bit 9 = white piano key, bit 10 = black piano key,
// bit 11 = scale pad, bit 12 = quantization pad, bit 13 = Brain pad, bit 14 =
// enable pad; bit 7 (kLedKeyMode) = default key mode pad (bit 1 marks hybrid);
// bit 1 marks the selected or enabled pad; bit 18 = scene order pad (bit 1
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
// saves it, shows the stock popup, and advances the button hold timers for the
// send/mixer buttons and the Scene delete view.
void settings_poll(u32 now_us = 0) __asm__("sdk_pattern_notes_settings_poll");

// Pattern delete view: nonzero while Pattern view shows non-empty patterns red
// and empty existing patterns amber so a pad press deletes that pattern.
u32 pattern_delete_view() __asm__("sdk_pattern_notes_pattern_delete_view");

// Reset page, bank, held notes and faders (restoring a held temporary fader
// when the same project and generation are still loaded). Call on disconnect
// or before reinitialising the pad.
void reset() __asm__("sdk_pattern_notes_reset");

}}
