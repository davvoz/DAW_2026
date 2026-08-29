#pragma once

#include "application/graph_engine.hpp"
#include "application/mixer.hpp"
#include "core/project/track.hpp"
#include "core/routing/mixer_types.hpp"
#include "core/tempo/tempo_map.hpp"
#include "dsp/timestretch/i_time_stretch_algorithm.hpp"

namespace daw::application {

[[nodiscard]] daw::core::routing::MixerChannelId buildTrack(const daw::core::project::Track& track,
                                                              daw::core::routing::MixerBusId destination,
                                                              GraphEngine& graph, Mixer& mixer,
                                                              daw::dsp::timestretch::ITimeStretchAlgorithm& stretchAlgorithm,
                                                              const daw::core::tempo::TempoMap* tempoMap);

}
