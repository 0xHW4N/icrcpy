#include "decoder.h"

#include <cstring>
#include <stdexcept>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavutil/log.h>
}

void AVFrameDeleter::operator()(AVFrame* f) const { av_frame_free(&f); }

Decoder::Decoder() {
  av_log_set_level(AV_LOG_QUIET);
  const AVCodec* codec = avcodec_find_decoder(AV_CODEC_ID_H264);
  context_ = avcodec_alloc_context3(codec);
  packet_ = av_packet_alloc();
  if (!context_ || !packet_) throw std::runtime_error("no H.264 decoder");
  context_->thread_count = 1;  // more threads would add a frame of delay each
  context_->flags |= AV_CODEC_FLAG_LOW_DELAY;
  context_->err_recognition = AV_EF_EXPLODE;
  if (avcodec_open2(context_, codec, nullptr) < 0) throw std::runtime_error("H.264 decoder did not open");
}

Decoder::~Decoder() {
  av_packet_free(&packet_);
  avcodec_free_context(&context_);
}

bool Decoder::decode(const uint8_t* data, size_t n, AVFramePtr& out) {
  out.reset();
  if (av_new_packet(packet_, static_cast<int>(n)) < 0) return false;
  std::memcpy(packet_->data, data, n);
  const int sent = avcodec_send_packet(context_, packet_);
  av_packet_unref(packet_);
  if (sent < 0) return false;
  for (;;) {
    AVFramePtr f(av_frame_alloc());
    const int r = avcodec_receive_frame(context_, f.get());
    if (r == AVERROR(EAGAIN)) return true;
    if (r < 0 || f->decode_error_flags || (f->flags & AV_FRAME_FLAG_CORRUPT)) return false;
    if (f->format != AV_PIX_FMT_YUV420P && f->format != AV_PIX_FMT_YUVJ420P) return false;
    out = std::move(f);
  }
}
