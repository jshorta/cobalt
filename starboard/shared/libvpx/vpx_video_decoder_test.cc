// Copyright 2026 The Cobalt Authors. All Rights Reserved.
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//     http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

#include "starboard/shared/libvpx/vpx_video_decoder.h"

#include <unistd.h>

#include <cstring>
#include <memory>
#include <string>

#include "starboard/common/time.h"
#include "starboard/shared/starboard/player/filter/cpu_video_frame.h"
#include "starboard/shared/starboard/player/filter/testing/test_util.h"
#include "starboard/shared/starboard/player/input_buffer_internal.h"
#include "starboard/shared/starboard/player/job_queue.h"
#include "testing/gtest/include/gtest/gtest.h"

namespace starboard {
namespace {

// A complete 16x16 VP9 keyframe (a solid gray image), encoded with libvpx.
const uint8_t kVp9Keyframe16x16[] = {
    0x82, 0x49, 0x83, 0x42, 0x00, 0x00, 0xf0, 0x00, 0xf6, 0x00, 0x38, 0x24,
    0x1c, 0x19, 0x70, 0x00, 0x00, 0x30, 0x60, 0x00, 0x00, 0x06, 0xa0, 0x00};

// Runs VpxVideoDecoder on a JobQueue owned by the test thread.
class VpxVideoDecoderTest : public ::testing::Test {
 protected:
  // Decodes |data| as one VP9 frame whose stream info claims a size of
  // |container_width| x |container_height|. Returns the decoded frame, or
  // nullptr if decoding failed or timed out.
  scoped_refptr<CpuVideoFrame> DecodeOneFrame(const uint8_t* data,
                                              int size,
                                              int container_width,
                                              int container_height) {
    VpxVideoDecoder decoder(&job_queue_, kSbMediaVideoCodecVp9,
                            kSbPlayerOutputModePunchOut, nullptr);
    scoped_refptr<VideoFrame> frame;
    bool error = false;
    decoder.Initialize(
        [&](VideoDecoder::Status, const scoped_refptr<VideoFrame>& output) {
          if (output) {
            frame = output;
          }
        },
        [&](SbPlayerError, const std::string&) { error = true; });

    SbPlayerSampleInfo sample_info = {};
    sample_info.type = kSbMediaTypeVideo;
    sample_info.buffer = data;
    sample_info.buffer_size = size;
    SbMediaVideoStreamInfo& stream_info =
        sample_info.video_sample_info.stream_info;
    stream_info.codec = kSbMediaVideoCodecVp9;
    stream_info.mime = "video/webm; codecs=\"vp9\"";
    stream_info.max_video_capabilities = "";
    stream_info.frame_width = container_width;
    stream_info.frame_height = container_height;
    sample_info.video_sample_info.is_key_frame = true;
    decoder.WriteInputBuffers({new InputBuffer(StubDeallocateSampleFunc,
                                               nullptr, nullptr, sample_info)});

    // Decoding happens on the decoder's own thread, which reports the frame
    // back through |job_queue_|.
    const int64_t kTimeoutUsec = 5'000'000;
    const int64_t start = CurrentMonotonicTime();
    while (!frame && !error && CurrentMonotonicTime() - start < kTimeoutUsec) {
      job_queue_.RunUntilIdle();
      usleep(1000);
    }
    return static_cast<CpuVideoFrame*>(frame.get());
  }

  JobQueue job_queue_;
};

// The frame is sized from the decoded VP9 image, not from the container. A
// stream that shrinks below the container size must not be copied using the
// container size, which would read past the end of the decoded image.
TEST_F(VpxVideoDecoderTest, UsesDecodedFrameSize) {
  scoped_refptr<CpuVideoFrame> frame =
      DecodeOneFrame(kVp9Keyframe16x16, sizeof(kVp9Keyframe16x16), 640, 480);

  ASSERT_TRUE(frame);
  EXPECT_EQ(16, frame->size().width);
  EXPECT_EQ(16, frame->size().height);
}

}  // namespace
}  // namespace starboard
