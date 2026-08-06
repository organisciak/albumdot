#pragma once
#include "album_image.h"

// Automatic frame/matte detection — the "auto" crop mode.
//
// Many covers are a small photo inside a large flat border (docs/
// derez-notes.md §4: Blonde is a photo on an off-white card in a white
// margin). Averaging the whole cover spends half the panel on border, so the
// matte has to be found and cut before any derez algorithm runs.
//
// Method: flood-fill matte detection, the third attempt from the notes and
// the only one that survived all five test covers. The two 1D-profile
// methods before it failed structurally, both for the same reason: a 1D
// projection mixes in content from outside the photo. The insight that
// works: a matte is not merely flat or border-coloured — it is
// border-coloured AND connected to the image edge. Light regions inside a
// photo are unreachable from the edge without crossing content, so
// connectivity excludes them for free; on a full-bleed cover nothing floods,
// so the full-image fallback is automatic rather than a tuned gate.
//
// Two passes peel layered mattes (white margin, then off-white card).
// Residual error measured under one cell at 24x24 — do not chase tighter.

namespace album {

/**
 * Detect the artwork rectangle inside `src`. Returns the full image when no
 * matte is found (full-bleed art) or when the detected crop is implausibly
 * small (< 25% per side).
 *
 * The rect is used verbatim by the derez stage, so a non-square photo maps
 * onto the square panel with a slight stretch — measured preferable to
 * letterboxing at this resolution.
 */
CropRect frameCrop(const SourceImage& src, int passes = 2);

}  // namespace album
