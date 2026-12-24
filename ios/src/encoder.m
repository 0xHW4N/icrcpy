#import "encoder.h"

#import <VideoToolbox/VideoToolbox.h>

#include "annexb.h"
#include "log.h"

enum { FPS = 60, KEY_FRAME_SECONDS = 60 };

// Start codes and parameter sets, which the PC needs before a key frame.
static BOOL append_parameter_sets(NSMutableData *out, CMFormatDescriptionRef format) {
  static const uint8_t start_code[4] = {0, 0, 0, 1};
  size_t count = 0;
  int length_size = 0;
  if (CMVideoFormatDescriptionGetH264ParameterSetAtIndex(format, 0, NULL, NULL, &count, &length_size) || length_size != 4)
    return NO;
  for (size_t i = 0; i < count; i++) {
    const uint8_t *set;
    size_t size;
    if (CMVideoFormatDescriptionGetH264ParameterSetAtIndex(format, i, &set, &size, NULL, NULL)) return NO;
    [out appendBytes:start_code length:4];
    [out appendBytes:set length:size];
  }
  return YES;
}

static NSMutableData *make_packet(CMSampleBufferRef sample, BOOL key, size_t headroom) {
  CMBlockBufferRef block = CMSampleBufferGetDataBuffer(sample);
  if (!block) return nil;
  const size_t size = CMBlockBufferGetDataLength(block);
  NSMutableData *packet = [NSMutableData dataWithCapacity:headroom + size + 256];
  packet.length = headroom;
  if (key && !append_parameter_sets(packet, CMSampleBufferGetFormatDescription(sample))) return nil;

  char *bytes = NULL;
  size_t contiguous = 0;
  NSMutableData *copy = nil;
  if (CMBlockBufferGetDataPointer(block, 0, &contiguous, NULL, &bytes) || contiguous < size) {
    copy = [NSMutableData dataWithLength:size];
    if (CMBlockBufferCopyDataBytes(block, 0, size, copy.mutableBytes)) return nil;
    bytes = copy.mutableBytes;
  }
  const size_t at = packet.length;
  packet.length = at + size;
  return annexb_write((const uint8_t *)bytes, size, (uint8_t *)packet.mutableBytes + at) ? packet : nil;
}

@implementation Encoder {
  VTCompressionSessionRef _session;
  size_t _headroom;
  int64_t _number;
}

- (void)set:(CFStringRef)key to:(id)value {
  const OSStatus error = VTSessionSetProperty(_session, key, (__bridge CFTypeRef)value);
  if (error) LOG("encoder: %s refused (%d)", [(__bridge NSString *)key UTF8String], (int)error);
}

- (instancetype)initWithWidth:(int)width height:(int)height megabits:(double)megabits headroom:(size_t)headroom {
  if (!(self = [super init])) return nil;
  _headroom = headroom;
  NSDictionary *low_latency = @{(id)kVTVideoEncoderSpecification_EnableLowLatencyRateControl : @YES};
  OSStatus error = VTCompressionSessionCreate(NULL, width, height, kCMVideoCodecType_H264, (__bridge CFDictionaryRef)low_latency,
                                              NULL, NULL, NULL, NULL, &_session);
  if (error) {
    LOG("encoder: no low-latency mode (%d)", (int)error);
    error = VTCompressionSessionCreate(NULL, width, height, kCMVideoCodecType_H264, NULL, NULL, NULL, NULL, NULL, &_session);
  }
  if (error) {
    LOG("encoder: none for %dx%d (%d)", width, height, (int)error);
    return nil;
  }
  [self set:kVTCompressionPropertyKey_RealTime to:@YES];
  [self set:kVTCompressionPropertyKey_AllowFrameReordering to:@NO];
  [self set:kVTCompressionPropertyKey_ProfileLevel to:(id)kVTProfileLevel_H264_High_AutoLevel];
  [self set:kVTCompressionPropertyKey_ExpectedFrameRate to:@(FPS)];
  [self set:kVTCompressionPropertyKey_AverageBitRate to:@((int)(megabits * 1000000))];
  [self set:kVTCompressionPropertyKey_MaxKeyFrameInterval to:@(FPS * KEY_FRAME_SECONDS)];
  [self set:kVTCompressionPropertyKey_ColorPrimaries to:(id)kCVImageBufferColorPrimaries_ITU_R_709_2];
  [self set:kVTCompressionPropertyKey_TransferFunction to:(id)kCVImageBufferTransferFunction_ITU_R_709_2];
  [self set:kVTCompressionPropertyKey_YCbCrMatrix to:(id)kCVImageBufferYCbCrMatrix_ITU_R_709_2];
  VTCompressionSessionPrepareToEncodeFrames(_session);
  return self;
}

- (void)encode:(CVPixelBufferRef)picture key:(BOOL)key done:(EncodedPicture)done {
  const size_t headroom = _headroom;
  NSDictionary *options = key ? @{(id)kVTEncodeFrameOptionKey_ForceKeyFrame : @YES} : nil;
  const OSStatus error = VTCompressionSessionEncodeFrameWithOutputHandler(
      _session, picture, CMTimeMake(_number++, FPS), kCMTimeInvalid, (__bridge CFDictionaryRef)options, NULL,
      ^(OSStatus status, VTEncodeInfoFlags flags, CMSampleBufferRef sample) {
        if (status || !sample || (flags & kVTEncodeInfo_FrameDropped)) {
          if (status) LOG("encoder: picture failed (%d)", (int)status);
          done(nil, key);
          return;
        }
        CFArrayRef notes = CMSampleBufferGetSampleAttachmentsArray(sample, false);
        const BOOL is_key = !notes || !CFArrayGetCount(notes) ||
                            !CFDictionaryContainsKey(CFArrayGetValueAtIndex(notes, 0), kCMSampleAttachmentKey_NotSync);
        NSMutableData *packet = make_packet(sample, is_key, headroom);
        done(packet, packet ? is_key : YES);  // later pictures depend on a lost one: start over
      });
  if (error) {
    LOG("encoder: call failed (%d)", (int)error);
    done(nil, key);
  }
}

- (void)finish {
  if (!_session) return;
  VTCompressionSessionCompleteFrames(_session, kCMTimeInvalid);
  VTCompressionSessionInvalidate(_session);
  CFRelease(_session);
  _session = NULL;
}

- (void)dealloc {
  [self finish];
}
@end