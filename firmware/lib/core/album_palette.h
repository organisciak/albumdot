#pragma once
#include "album_image.h"

// Palette-vote derez — the on-chip port of the session's winning strategy
// ("s6-hue" in docs/derez-notes.md).
//
// Why averaging is not enough: a box average of a cover is usually grey
// mush, because contrast averages toward the middle and the panel renders
// mid-tones worst. What an LED matrix renders WELL is flat, crisp blocks of
// a few committed colours. So: build a small palette that is the album's
// *identity* rather than its background, then snap every cell to it by vote.
//
// Two hard-won rules from the notes, both encoded here:
//
//  * Reserve palette slots by HUE, not by saturation. Blonde's identifying
//    green hair is dark olive — chroma 0.11, half a percent of pixels; the
//    most saturated pixels are bright orange skin. Reserving saturated
//    colours never finds the green. It is distinctive in hue.
//
//  * The "too grey for hue to mean anything" gate must be an ABSOLUTE
//    chroma floor, never a percentile. A relative cut is image-dependent:
//    on a cover that is 49% pale yellow and 48% pale blue, percentile(60)
//    landed between the two tones and silently deleted the blue.

namespace album {

/** DerezFn-shaped entry point, registered as "palette" in album_derez.cpp. */
void derezPaletteVote(const SourceImage& src, const CropRect& crop,
                      uint8_t* out, int outN);

}  // namespace album
