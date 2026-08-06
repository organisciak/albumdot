#pragma once

#include "app.h"

// HTTP API and the single-page UI.
//
// ART DELIVERY HAS TWO DOORS, ON PURPOSE
//
//   POST /api/art      an encoded JPEG or PNG; the device crops, downscales
//                      with the selected algorithm, and colour-corrects it
//   POST /api/art/raw  exactly 24*24*3 bytes of RGB888, straight to the
//                      framebuffer
//
// The second exists because a sender that already has correctly-sized pixel
// data should not have to encode a JPEG for the device to decode and shrink
// again. The first exists because most senders have a cover-art URL and
// nothing else. Both apply colour post, so the same pixels look the same
// whichever door they came through.
//
// Bodies are taken raw rather than as multipart form data: every programmatic
// sender finds `curl --data-binary` easier than assembling a MIME envelope,
// and the browser side can post a File object directly.

namespace album {

class WebUI {
 public:
  void begin(App& app);

 private:
  App* app_ = nullptr;
};

}  // namespace album
