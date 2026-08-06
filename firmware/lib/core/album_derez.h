#pragma once
#include <cstdint>

#include "album_color.h"
#include "album_image.h"

// The derez registry: the extensibility point docs/DESIGN.md section 5 asks
// for. Adding an algorithm means writing one function and appending one row
// to the table in album_derez.cpp — no pipeline, endpoint, or UI change. The
// web UI enumerates the table, so a new algorithm appears in the picker with
// its own label and hover description automatically.
//
// Every algorithm has the same contract: read the crop window of a source
// image, write outN*outN packed RGB888 pixels. Colour post (saturation,
// black floor) runs afterwards over the result, so algorithms deal only in
// resampling and never have to re-implement it.

namespace album {

/**
 * Resample `src` within `crop` down to an outN x outN RGB888 buffer.
 * `out` is always outN*outN*3 bytes and is fully written.
 */
using DerezFn = void (*)(const SourceImage& src, const CropRect& crop,
                         uint8_t* out, int outN);

struct DerezAlgorithm {
  const char* id;     // stable key used by the API and persisted settings
  const char* label;  // shown in the picker
  const char* desc;   // one-line hover help
  DerezFn run;
};

/** All registered algorithms. The first entry is the default. */
const DerezAlgorithm* derezAlgorithms(int& countOut);

/** Look up by id; nullptr when unknown. */
const DerezAlgorithm* derezFind(const char* id);

/** Id of the default algorithm (the first registered). */
const char* derezDefaultId();

struct DerezOptions {
  CropMode cropMode = CropMode::Fill;
  CropRect manualCrop;
  ColorPost post;
};

/**
 * Full pipeline: crop -> resample with `algoId` -> colour post.
 * Falls back to the default algorithm when `algoId` is unknown, so a stale
 * persisted setting degrades to a good picture rather than a blank one.
 * Returns the algorithm actually used.
 */
const DerezAlgorithm* derezRun(const SourceImage& src, const DerezOptions& opts,
                               const char* algoId, uint8_t* out, int outN);

}  // namespace album
