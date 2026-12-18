// The pattern_notes capability's pure part (pattern_notes.hpp): which pad note
// names which track and pattern on each page and track bank, which notes are
// not grid cells, which arrow control changes select which page or bank, the
// drum volume slider mapping, and the mute flag toggle.
#include <cstdio>
#include <cstdlib>
#include "pattern_notes.hpp"

using namespace opxy;
namespace pn = opxy::platform::pattern_notes;
namespace pc = opxy::platform::pattern_cc;

namespace {
void require(bool ok, const char* message) {
    if (!ok) { std::fprintf(stderr, "%s\n", message); std::exit(1); }
}
bool taken(u32 note, u32 page, u32 expected_track, u32 expected_pattern) {
    u32 track = 0xffffffff, pattern = 0xffffffff;
    if (!pn::request_for(note, page, track, pattern)) return false;
    return track == expected_track && pattern == expected_pattern;
}
bool taken_bank(u32 note, u32 page, u32 bank, u32 expected_track, u32 expected_pattern) {
    u32 track = 0xffffffff, pattern = 0xffffffff;
    if (!pn::request_for_bank(note, page, bank, track, pattern)) return false;
    return track == expected_track && pattern == expected_pattern;
}
}

int main() {
    // Page 0: top-left is track 0, pattern 0; bottom-right is track 7, pattern 7.
    require(taken(81, 0, 0, 0), "note 81 on page 0 is not track 1 pattern 1");
    require(taken(88, 0, 7, 0), "note 88 on page 0 is not track 8 pattern 1");
    require(taken(11, 0, 0, 7), "note 11 on page 0 is not track 1 pattern 8");
    require(taken(18, 0, 7, 7), "note 18 on page 0 is not track 8 pattern 8");
    // Page 1: the same pads are patterns 9 to 16.
    require(taken(81, 1, 0, 8), "note 81 on page 1 is not track 1 pattern 9");
    require(taken(88, 1, 7, 8), "note 88 on page 1 is not track 8 pattern 9");
    require(taken(11, 1, 0, 15), "note 11 on page 1 is not track 1 pattern 16");
    require(taken(18, 1, 7, 15), "note 18 on page 1 is not track 8 pattern 16");
    // Every grid cell names its own column and row on both pages and banks.
    for (u32 bank = 0; bank < pn::kTrackBanks; ++bank)
        for (u32 page = 0; page < pn::kPages; ++page)
            for (u32 row = 0; row < 8; ++row)
                for (u32 column = 0; column < 8; ++column)
                    require(taken_bank((7 - row) * 10 + column + 11, page, bank,
                                       bank * 8 + column, page * 8 + row),
                            "a grid cell named the wrong pattern or track");
    // Bank 1 is tracks 9 to 16, in the same columns.
    require(taken_bank(81, 0, 1, 8, 0), "bank 1 top-left is not track 9 pattern 1");
    require(taken_bank(88, 0, 1, 15, 0), "bank 1 top-right is not track 16 pattern 1");
    require(taken_bank(11, 1, 1, 8, 15), "bank 1 bottom-left is not track 9 pattern 16");
    require(taken_bank(18, 1, 1, 15, 15), "bank 1 bottom-right is not track 16 pattern 16");
    {
        u32 track = 0x1234, pattern = 0x5678;
        require(!pn::request_for_bank(81, 0, pn::kTrackBanks, track, pattern),
                "an invalid bank was taken");
        require(track == 0x1234 && pattern == 0x5678, "an invalid bank wrote an output");
    }
    // Notes outside the grid and invalid pages take nothing and leave the
    // outputs alone.
    const u32 outside[] = {0, 10, 19, 20, 29, 79, 80, 89, 90, 91, 99, 100, 127};
    for (u32 page = 0; page < pn::kPages; ++page) {
        for (u32 note : outside) {
            u32 track = 0x1234, pattern = 0x5678;
            require(!pn::request_for(note, page, track, pattern), "a note outside the grid was taken");
            require(track == 0x1234 && pattern == 0x5678, "a refused note wrote an output");
        }
    }
    for (u32 page = pn::kPages; page < pn::kPages + 3; ++page) {
        u32 track = 0x1234, pattern = 0x5678;
        require(!pn::request_for(81, page, track, pattern), "an invalid page was taken");
        require(track == 0x1234 && pattern == 0x5678, "an invalid page wrote an output");
    }
    // Arrows: up selects page 0 (patterns 1 to 8) and down page 1 (patterns 9
    // to 16) on a press; a release (value 0) and every other control keep the
    // page.
    require(pn::page_after(pn::kArrowUp, 127, 1) == 0, "up arrow did not select page 0");
    require(pn::page_after(pn::kArrowDown, 127, 0) == 1, "down arrow did not select page 1");
    require(pn::page_after(pn::kArrowUp, 0, 0) == 0, "up arrow release changed the page");
    require(pn::page_after(pn::kArrowDown, 0, 1) == 1, "down arrow release changed the page");
    require(pn::page_after(93, 127, 0) == 0, "left arrow changed the page");
    require(pn::page_after(94, 127, 1) == 1, "right arrow changed the page");
    require(pn::page_after(95, 127, 0) == 0, "Session button changed the page");
    // Left and Right arrows select track banks 1 to 8 and 9 to 16; releases,
    // page arrows and every other control keep the bank.
    require(pn::bank_after(pn::kArrowRight, 127, 0) == 1, "right arrow did not select bank 1");
    require(pn::bank_after(pn::kArrowLeft, 127, 1) == 0, "left arrow did not select bank 0");
    require(pn::bank_after(pn::kArrowRight, 0, 0) == 0, "right arrow release changed the bank");
    require(pn::bank_after(pn::kArrowLeft, 0, 1) == 1, "left arrow release changed the bank");
    require(pn::bank_after(pn::kArrowUp, 127, 1) == 1, "up arrow changed the bank");
    require(pn::bank_after(pn::kArrowDown, 127, 0) == 0, "down arrow changed the bank");
    require(pn::bank_after(pn::kSession, 127, 1) == 1, "Session changed the bank");
    // Grid cells: column from units, row_up from tens (0 is the bottom row).
    for (u32 row = 0; row < 8; ++row)
        for (u32 column = 0; column < 8; ++column) {
            u32 c = 0xffffffff, r = 0xffffffff;
            require(pn::grid_cell((7 - row) * 10 + column + 11, c, r) && c == column && r == 7 - row,
                    "a grid cell named the wrong pad");
        }
    {
        u32 c = 1, r = 1;
        require(!pn::grid_cell(10, c, r) && !pn::grid_cell(89, c, r),
                "a note outside the grid was taken");
    }
    // Mode buttons: Session selects Pattern view and Keys selects Keys mode;
    // releases and every other control keep the mode.
    require(pn::mode_after(95, 127, pn::kModeKeys) == pn::kModePatterns,
            "Session did not select Pattern view");
    require(pn::mode_after(97, 127, pn::kModePatterns) == pn::kModeKeys,
            "Keys did not select Keys mode");
    require(pn::mode_after(98, 127, pn::kModePatterns) == pn::kModeSettings,
            "User did not select settings mode");
    require(pn::kUser == 98 && pn::kModes == 3, "User mode constant moved");
    require(pn::mode_after(95, 0, pn::kModeKeys) == pn::kModeKeys,
            "Session release changed the mode");
    require(pn::mode_after(97, 0, pn::kModePatterns) == pn::kModePatterns,
            "Keys release changed the mode");
    require(pn::mode_after(98, 0, pn::kModePatterns) == pn::kModePatterns,
            "User release changed the mode");
    // User settings layout: white keys on row_up 6, black keys in one group of
    // five on row_up 7, Brain top-right, chromatic and the seven modes on
    // row_up 5, quantization on row_up 2, enable bottom-left.
    {
        static const u32 white[7] = {0, 2, 4, 5, 7, 9, 11};
        for (u32 c = 0; c < 7; ++c) {
            u32 pitch = 99;
            require(pn::settings_root_cell(c, 6, pitch) && pitch == white[c],
                    "a white key named the wrong pitch");
        }
        u32 pitch = 99;
        require(!pn::settings_root_cell(7, 6, pitch), "a cell right of the white keys was taken");
        static const u32 black_col[5] = {1, 2, 3, 4, 5};
        static const u32 black_pitch[5] = {1, 3, 6, 8, 10};
        for (u32 i = 0; i < 5; ++i) {
            require(pn::settings_root_cell(black_col[i], 7, pitch) && pitch == black_pitch[i],
                    "a black key named the wrong pitch");
        }
        require(!pn::settings_root_cell(0, 7, pitch) && !pn::settings_root_cell(6, 7, pitch) &&
                !pn::settings_root_cell(7, 7, pitch), "a gap in the black keys was taken");
        require(pn::settings_brain_cell(7, 7), "Brain is not top-right");
        require(!pn::settings_brain_cell(6, 7), "Brain was taken twice");
        static const u32 modes[8] = {0, 1, 4, 5, 6, 7, 2, 8};
        u32 scale = 99;
        for (u32 c = 0; c < 8; ++c)
            require(pn::settings_scale_cell(c, 5, scale) && scale == modes[c],
                    "a scale pad named the wrong scale");
        require(!pn::settings_scale_cell(0, 4, scale), "row 4 has a scale pad");
        u32 quant = 99;
        for (u32 c = 0; c < opxy::platform::pattern_cc::kQuantizationChoices; ++c)
            require(pn::settings_quant_cell(c, 2, quant) && quant == c,
                    "a quantization pad named the wrong choice");
        require(!pn::settings_quant_cell(8, 2, quant) && !pn::settings_quant_cell(0, 3, quant),
                "a cell outside quantization row was taken");
        require(pn::settings_enable_cell(0, 0) && !pn::settings_enable_cell(1, 0) &&
                !pn::settings_enable_cell(0, 1), "the enable pad moved");
    }
    require(pn::mode_after(91, 127, pn::kModePatterns) == pn::kModePatterns,
            "an arrow changed the mode");
    // Keys mode chromatic layout: root bottom-left, +1 semitone right, +5 up.
    require(pn::key_note_mask(0, 0, 0, pc::scale_mask(pc::kScaleChromatic)) == 48, "bottom-left is not root C");
    require(pn::key_note_mask(1, 0, 0, pc::scale_mask(pc::kScaleChromatic)) == 49, "right of root is not C#");
    require(pn::key_note_mask(0, 1, 0, pc::scale_mask(pc::kScaleChromatic)) == 53, "the row above is not a fourth");
    require(pn::key_note_mask(7, 0, 0, pc::scale_mask(pc::kScaleChromatic)) == 55, "the row end is not G");
    require(pn::key_note_mask(0, 0, 11, pc::scale_mask(pc::kScaleChromatic)) == 59, "root B is not 59");
    require(pn::key_note_mask(7, 7, 11, pc::scale_mask(pc::kScaleChromatic)) == 101, "top-right chromatic note moved");
    // Major and minor layouts move by scale degrees: +1 degree right, +3 degrees
    // up, so each row starts on the 4th scale degree above the root (C -> F).
    require(pn::key_note_mask(0, 0, 0, pc::scale_mask(pc::kScaleMajor)) == 48, "major root is not C");
    require(pn::key_note_mask(1, 0, 0, pc::scale_mask(pc::kScaleMajor)) == 50, "major next degree is not D");
    require(pn::key_note_mask(7, 0, 0, pc::scale_mask(pc::kScaleMajor)) == 60, "major octave is not C");
    require(pn::key_note_mask(0, 1, 0, pc::scale_mask(pc::kScaleMajor)) == 53, "major row above is not the fourth F");
    require(pn::key_note_mask(1, 0, 0, pc::scale_mask(pc::kScaleMinor)) == 50, "minor second is not D");
    require(pn::key_note_mask(2, 0, 0, pc::scale_mask(pc::kScaleMinor)) == 51, "minor third is not Eb");
    require(pn::key_note_mask(0, 1, 0, pc::scale_mask(pc::kScaleMinor)) == 53, "minor row above is not the fourth F");
    require(pn::key_note_mask(7, 7, 11, pc::scale_mask(pc::kScaleMinor)) == 107, "top-right minor note moved");
    // Brain's stored triple: parent root C, key D, major parent -> D dorian.
    {
        u32 root = 99, mask = 0, mode = 99;
        require(pn::brain_mode(0, 2, 0, root, mask, mode), "D dorian was rejected");
        require(root == 2 && mode == 1 && mask == 0x6adu, "D dorian has the wrong notes");
        require(pn::key_note_mask(0, 0, root, mask) == 50, "Brain D dorian root is not D");
        require(pn::key_note_mask(1, 0, root, mask) == 52, "Brain D dorian second is not E");
        require(pn::key_note_mask(2, 0, root, mask) == 53, "Brain D dorian third is not F");
        require(pn::key_note_mask(0, 1, root, mask) == 55, "Brain D dorian row above is not G");
        require(pn::brain_mode(0, 7, 0, root, mask, mode), "G mixolydian was rejected");
        require(root == 7 && mode == 4 && mask == 0x6b5u, "G mixolydian has the wrong notes");
        require(pn::brain_mode(0, 9, 0, root, mask, mode), "A aeolian was rejected");
        require(root == 9 && mode == 5 && mask == 0x5adu, "A aeolian has the wrong notes");
        require(pn::brain_mode(9, 11, 1, root, mask, mode), "minor-family mode was rejected");
        require(root == 11 && mode == 1, "minor-family mode index is wrong");
        require(!pn::brain_mode(0, 1, 0, root, mask, mode), "a key outside its parent was accepted");
    }
    // Octave shift: +/-12 semitones, clamped to MIDI range and mode range.
    require(pn::key_note_mask(0, 0, 0, pc::scale_mask(pc::kScaleMajor), 1) == 60, "octave up is not +12");
    require(pn::key_note_mask(0, 0, 0, pc::scale_mask(pc::kScaleMajor), -1) == 36, "octave down is not -12");
    require(pn::key_note_mask(7, 7, 11, pc::scale_mask(pc::kScaleMinor), 2) > 127u, "out-of-range note was accepted");
    require(pn::octave_after(pn::kArrowUp, 127, 0) == 1, "up arrow did not raise an octave");
    require(pn::octave_after(pn::kArrowDown, 127, 0) == -1, "down arrow did not lower an octave");
    require(pn::octave_after(pn::kArrowUp, 0, 0) == 0, "up arrow release changed the octave");
    require(pn::octave_after(pn::kArrowUp, 127, pn::kOctaveMax) == pn::kOctaveMax,
            "octave up passed its limit");
    require(pn::octave_after(pn::kArrowDown, 127, pn::kOctaveMin) == pn::kOctaveMin,
            "octave down passed its limit");
    // Each Keys track has its own octave; track 3 starts one octave down.
    require(pn::default_key_octave(pn::kDefaultOctaveTrack) == -1,
            "track 3 does not start an octave down");
    require(pn::default_key_octave(0) == 0 && pn::default_key_octave(1) == 0 &&
            pn::default_key_octave(3) == 0 && pn::default_key_octave(7) == 0,
            "a track other than track 3 changed its default octave");
    require(pn::pitch_in_mask(48, 0, pc::scale_mask(pc::kScaleMajor)),
            "C is not in C major");
    require(!pn::pitch_in_mask(49, 0, pc::scale_mask(pc::kScaleMajor)),
            "C# was accepted in C major");
    require(pn::pitch_in_mask(50, 2, 0x6adu), "D is not in D dorian");
    require(!pn::pitch_in_mask(51, 2, 0x6adu), "D# was accepted in D dorian");
    require(!pn::pitch_in_mask(48, 12, 0x0ab5u), "an invalid root was accepted");
    // Right column selects tracks 1 to 8, top (89) is track 1.
    for (u32 track = 0; track < pn::kTracksSelectable; ++track) {
        u32 got = 99;
        require(pn::track_for_cc(89 - 10 * track, 127, got) && got == track,
                "a right-column CC selected the wrong track");
        require(!pn::track_for_cc(89 - 10 * track, 0, got) && got == track,
                "a right-column release changed the track");
    }
    {
        u32 got = 99;
        require(!pn::track_for_cc(19 - 10, 127, got) && got == 99, "CC 9 selected a track");
        require(!pn::track_for_cc(88, 127, got) && got == 99, "CC 88 selected a track");
    }
    // Drum samples are MIDI 53 to 76 in a 6-column by 4-row box.
    for (u32 row = 0; row < pn::kDrumRows; ++row)
        for (u32 column = 0; column < pn::kDrumColumns; ++column) {
            u32 note = 0;
            require(pn::drum_cell(column, row, note) && note == 53 + row * 6 + column,
                    "a drum cell named the wrong note");
        }
    {
        u32 note = 0;
        require(!pn::drum_cell(6, 0, note) && !pn::drum_cell(0, 4, note),
                "a cell outside the drum box was taken");
    }
    // Punch-in FX pads are MIDI 53 to 64 in a 6-column by 2-row group at the
    // top left, row by row from the top.
    require(pn::kPunchColumns == 6 && pn::kPunchRows == 2, "punch-in group is not 6x2");
    for (u32 row = 0; row < pn::kPunchRows; ++row)
        for (u32 column = 0; column < pn::kPunchColumns; ++column) {
            u32 note = 0;
            require(pn::punch_cell(column, 7 - row, note) && note == 53 + row * 6 + column,
                    "a punch-in cell named the wrong note");
        }
    {
        u32 note = 0;
        require(!pn::punch_cell(6, 7, note) && !pn::punch_cell(0, 5, note) &&
                !pn::punch_cell(0, 8, note),
                "a cell outside the punch-in group was taken");
    }
    // Pattern view right column: top four buttons are bars 1 to 4, the sixth
    // is the mute modifier, the bottom is the delete modifier.
    {
        static const u32 cc_bar[4] = {89, 79, 69, 59};
        for (u32 i = 0; i < 4; ++i) {
            u32 bars = 0;
            require(pn::pattern_length_bar(cc_bar[i], bars) && bars == i + 1,
                    "a length button named the wrong bar count");
        }
        u32 bars = 0;
        require(!pn::pattern_length_bar(49, bars) && !pn::pattern_length_bar(39, bars) &&
                !pn::pattern_length_bar(19, bars) && !pn::pattern_length_bar(88, bars),
                "a button outside the length buttons was taken");
        require(pn::kPatternDeleteCc == 19 && pn::kPatternMuteCc == 39,
                "pattern delete or mute button moved");
    }
    // Volume slider: rightmost column, row 0 (top) +6 dB, row 3 0 dB, row 7
    // off/muted; the bottom toggles a muted pad back to 0 dB.
    {
        u32 row = 99;
        require(pn::volume_cell(pn::kVolumeColumn, 7, row) && row == 0, "top slider pad is not row 0");
        require(pn::volume_cell(pn::kVolumeColumn, 4, row) && row == 3, "fourth pad down is not row 3");
        require(pn::volume_cell(pn::kVolumeColumn, 0, row) && row == 7, "bottom slider pad is not row 7");
        require(!pn::volume_cell(6, 0, row) && !pn::volume_cell(7, 8, row),
                "a cell outside the slider was taken");
    }
    require(pn::kVolumeDefaultRow == 3, "the default volume row moved");
    require(pn::volume_db(0) == 6 && pn::volume_db(3) == 0, "slider top or default dB is wrong");
    require(pn::volume_muted(pn::volume_db(7)) && !pn::volume_muted(0), "slider muted state is wrong");
    require(pn::volume_after(0, 0) == 6, "top slider did not add +6 dB");
    require(pn::volume_after(3, 6) == 0, "default slider did not return 0 dB");
    require(pn::volume_after(7, 0) == pn::kVolumeMutedDb, "bottom slider did not mute");
    require(pn::volume_after(7, pn::kVolumeMutedDb) == 0, "bottom slider did not unmute");
    require(pn::volume_row(0) == 3 && pn::volume_row(6) == 0 && pn::volume_row(-4) == 4,
            "slider marker row is wrong");
    require(pn::volume_row(pn::kVolumeMutedDb) == 7, "muted marker is not the bottom pad");
    require(pn::key_note_mask(8, 0, 0, pc::scale_mask(pc::kScaleChromatic)) == 0xffffffffu, "a column outside was taken");
    require(pn::key_note_mask(0, 0, 12, pc::scale_mask(pc::kScaleChromatic)) == 0xffffffffu, "root brain is not a pitch class");
    require(!pc::valid_scale(pc::kScaleChoices), "a scale outside was accepted");
    require(pn::key_note_mask(0, 0, 0, 0x6adu, 0) == 48, "Brain mask root is not C");
    require(pn::key_note_mask(0, 0, 0, 0x0) == 48, "chromatic mask root is not C");
    // Mute: bit 0x02 marks a muted track; toggling writes 2 or 0 as stock does.
    require(pn::is_muted(2) && pn::is_muted(3), "the mute bit was not read");
    require(!pn::is_muted(0) && !pn::is_muted(1), "a clear mute bit was read as muted");
    require(pn::mute_after(0) == 2 && pn::mute_after(1) == 2, "unmuted did not mute with 2");
    require(pn::mute_after(2) == 0 && pn::mute_after(3) == 0, "muted did not clear to 0");
    std::printf("ok\n");
    return 0;
}
