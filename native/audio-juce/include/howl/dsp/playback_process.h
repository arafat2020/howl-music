#pragma once

#include "howl/dsp/process_graph.h"

namespace howl {

/**
 * The playback callback's only EQ entry. The channel count is required, and
 * the call is bound to the 3-argument process overload.
 */
inline void processPlaybackBuffer(
    ProcessGraph& graph, float* interleaved, int32_t frames, int32_t channelCount) {
    using Process3 = void (ProcessGraph::*)(float*, int32_t, int32_t);
    (graph.*static_cast<Process3>(&ProcessGraph::process))(interleaved, frames, channelCount);
}

}  // namespace howl
