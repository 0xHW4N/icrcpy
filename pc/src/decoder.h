#pragma once
#include <cstddef>
#include <cstdint>
#include <memory>

struct AVFrame;
struct AVCodecContext;
struct AVPacket;
struct AVFrameDeleter {
  void operator()(AVFrame* f) const;
};
using AVFramePtr = std::unique_ptr<AVFrame, AVFrameDeleter>;

// H.264 (Annex B, one whole frame per call) to 8 bit 4:2:0 pictures.
class Decoder {
 public:
  Decoder();
  ~Decoder();
  Decoder(const Decoder&) = delete;
  Decoder& operator=(const Decoder&) = delete;
  // false: the data was damaged or of an unsupported kind. out stays empty if no picture is due yet.
  bool decode(const uint8_t* data, size_t n, AVFramePtr& out);

 private:
  AVCodecContext* context_ = nullptr;
  AVPacket* packet_ = nullptr;
};
