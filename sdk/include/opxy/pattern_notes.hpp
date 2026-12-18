#pragma once
#include <opxy/types.hpp>

// The pattern_notes build capability (docs/extensions.md#patterns-from-pad-notes):
// the Launchpad Mini MK3 pad page (0: patterns 1 to 8, 1: patterns 9 to 16),
// track bank (0: tracks 1 to 8, 1: tracks 9 to 16), the view mode (0 Pattern
// view, 1 Keys mode, 2 Scene mode, 3 User pad settings), the selected track
// (0..7, chosen by the right column CCs 19..89 in Keys mode), and the pad LED
// state. In Pattern view the right column is the track column: the top four
// buttons show/set the active pattern's length (bars 1 to 4), the fifth and
// sixth are the FX I and FX II send buttons (temporary faders while held; the
// level stays across bar boundaries while held), the
// seventh is the amber mixer button (hold for track volume faders and mute
// pads), and the bottom is purple and saves the current scene. Scene mode
// turns all 64 pads into scenes 1 to 64; only used scenes are lit. An extension that
// turns on pattern_notes can show/reset the page, bank, mode and track, read the
// active pattern, send fader and scene overlay state, read one or all 64 pad
// states, and poll queued User settings actions.
namespace opxy { namespace pattern_notes {

// Mode values for mode() and set_mode().
const u32 kModePatterns = 0, kModeKeys = 1, kModeScenes = 2, kModeSettings = 3;
// Pattern view fader modes for send_mode(): FX I and FX II send faders while
// their buttons are held, and track volume faders while the mixer (CC 29) is held.
const u32 kSendModeOff = 0, kSendModeFx1 = 1, kSendModeFx2 = 2, kSendModeVolume = 3;
// Keys mode state bit: a chromatic-mode note outside the stock Brain scale
// (shown off; the root stays light blue).
const u32 kLedOutOfScale = 32768;
// User settings pad role bits and Scene mode state bits in key_state().
const u32 kLedWhiteKey = 512, kLedBlackKey = 1024, kLedScale = 2048,
          kLedQuant = 4096, kLedBrain = 8192, kLedEnable = 16384;
const u32 kLedSceneCurrent = 65536, kLedSceneUsed = 131072,
          kLedSceneOrder = 262144;
// Scene save overlay state for scene_overlay().
const u32 kSceneOverlayNone = 0, kSceneOverlayConfirm = 1,
          kSceneOverlayPicker = 2;
// Scene mode shows 64 pads: scenes 1 to 64 (stock scene indices 0 to 63).
const u32 kSceneUiScenes = 64;
// In the Pattern view confirm/cancel overlay these bottom-row pads (row_up 0)
// to the left of the purple save button show confirm green and cancel red.
const u32 kSceneConfirmColumn = 6, kSceneCancelColumn = 7;

// Launch XY on or off (the enable setting). Off, the extension blanks LEDs.
u32 enabled() __asm__("sdk_pattern_notes_enabled");

u32 page() __asm__("sdk_pattern_notes_page");
void set_page(u32 value) __asm__("sdk_pattern_notes_set_page");

// Pattern view track bank: 0 is tracks 1 to 8, 1 is tracks 9 to 16. Left and
// Right arrows select them; connect and turning Launch XY off reset to 0.
u32 track_bank() __asm__("sdk_pattern_notes_track_bank");
void set_track_bank(u32 value) __asm__("sdk_pattern_notes_set_track_bank");

// 0 is Pattern view (Session), 1 is Keys mode (Keys), 2 is Scene mode (Drums
// button, purple scene button) and 3 is the User pad settings mode (User).
u32 mode() __asm__("sdk_pattern_notes_mode");
void set_mode(u32 value) __asm__("sdk_pattern_notes_set_mode");

// The selected track 0..7 (track 1..8). The right column selects it in Keys
// mode, and stock's selected-track byte follows it so pattern and Keys routing
// use that track.
u32 selected_track() __asm__("sdk_pattern_notes_selected_track");

// Pattern view LED data. The active pattern as track * 16 + pattern + 1, or 0
// when unavailable: the last pattern triggered from the pad, or else the
// current pattern of stock's selected track. A pattern's length in bars
// (1..4), or 0 for an invalid track or pattern. The active bar (1..4) of the
// track's current pattern while playing, or 0 while stopped or unavailable.
u32 active_pattern() __asm__("sdk_pattern_notes_active_pattern");
// Compatibility alias for active_pattern().
u32 held_pattern() __asm__("sdk_pattern_notes_held_pattern");
u32 pattern_bars(u32 track, u32 pattern) __asm__("sdk_pattern_notes_pattern_bars");
u32 pattern_playing_bar(u32 track) __asm__("sdk_pattern_notes_pattern_playing_bar");
// Pattern view fader state. send_mode is kSendModeOff, kSendModeFx1,
// kSendModeFx2 or kSendModeVolume. send_fader(track) is the track's current
// level as a fader row, or 0xffffffff when unavailable or no fader button is
// held. Send faders use rows 0 (bottom, off) to 7 (top, 100%). Volume faders
// use rows 1 (-60 dB, seventh row from the top) to 7 (top, maximum volume),
// with row 5 the third row from the top at 0 dB; row 0 (bottom) is the mute
// pad and is not returned as a level.
u32 send_mode() __asm__("sdk_pattern_notes_send_mode");
u32 send_fader(u32 track) __asm__("sdk_pattern_notes_send_fader");

// Scene save overlay in Pattern view: kSceneOverlayNone, kSceneOverlayConfirm
// (the two bottom-grid pads left of the purple button are confirm/cancel) or
// kSceneOverlayPicker (holding the purple button shows the 64-scene screen and
// a pad press saves the current snapshot to that scene).
u32 scene_overlay() __asm__("sdk_pattern_notes_scene_overlay");

// Pad LED state for a pad at column 0..7 and row_up 0..7 (0 bottom). Keys
// mode: bit 0 = note in range, bit 1 = root pitch class, bit 2 = held,
// bit 3 = drum pad (bottom-left 6x4 box on a drum track), bit 4 = punch-in FX
// pad (top-left 6x2 group on a drum track), bit 5 = muted drum pad, bit 6 =
// volume slider pad, bit 7 = current volume slider position, bit 8 = a note is
// sounding on the selected track, bit 15 = a chromatic note outside the stock
// Brain scale (off). User settings mode: bit 9 = white piano key,
// bit 10 = black piano key, bit 11 = scale pad, bit 12 = quantization pad,
// bit 13 = Brain pad, bit 14 = enable pad; bit 1 marks the selected or
// enabled pad; bit 18 = scene order pad (bit 1 marks ascending). Scene mode
// (and the Pattern view scene picker overlay): 0 for an unused scene;
// otherwise bit 0 is set, bit 16 = current scene, bit 17 = used/saved scene.
// Other pads are dark.
u32 key_state(u32 column, u32 row_up) __asm__("sdk_pattern_notes_key_state");
// Fills all 64 pad states in one pass (index row_up * 8 + column). Use this
// instead of 64 key_state calls when redrawing a frame.
void key_states(u32* states) __asm__("sdk_pattern_notes_key_states");

// Call once per update (for example from motion with the low 32 bits of
// motion time in microseconds): applies a queued User pad setting change, saves
// it, shows the stock popup and advances the hold timer for the purple scene
// save button.
void settings_poll(u32 now_us = 0) __asm__("sdk_pattern_notes_settings_poll");

// Reset page, bank, held notes and any active fader (restoring saved send
// words when the same project and generation are still loaded). Call on
// disconnect or before reinitialising the pad.
void reset() __asm__("sdk_pattern_notes_reset");

}}
