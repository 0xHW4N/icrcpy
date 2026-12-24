#pragma once
#import <CoreVideo/CoreVideo.h>
#import <Foundation/Foundation.h>

// packet: `headroom` free bytes, then the picture as H.264 Annex B. nil if the picture was lost.
// Called on a thread of the encoder.
typedef void (^EncodedPicture)(NSMutableData *packet, BOOL key);

@interface Encoder : NSObject
// The encoder scales pictures of any size to width x height.
- (instancetype)initWithWidth:(int)width height:(int)height megabits:(double)megabits headroom:(size_t)headroom;
- (void)encode:(CVPixelBufferRef)picture key:(BOOL)key done:(EncodedPicture)done;  // done runs exactly once
- (void)finish;  // returns after the last `done`
@end