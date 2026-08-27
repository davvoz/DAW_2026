#pragma once

#include "application/graph_engine.hpp"
#include "application/mixer.hpp"
#include "core/project/project.hpp"
#include "core/routing/mixer_types.hpp"
#include "core/tempo/tempo_map.hpp"
#include "dsp/timestretch/i_time_stretch_algorithm.hpp"

namespace daw::application {

// Wires every track of `project` into its own Mixer channel via
// application::buildTrack(), all routed to `destination` (normally the
// project's master bus) — the composition that makes a Project actually
// playable. No node type of its own, same reasoning as buildTrack: N tracks
// summed on one master is exactly what N Mixer channels routed to the same
// bus already do.
//
// A project with zero tracks builds a valid, silent master bus (there is
// nothing that requires input at all in that case) — an ordinary reachable
// state, not an error, same treatment as an empty Track in buildTrack().
//
// Setup-thread-only, same contract as buildTrack()/GraphEngine::addNode/
// Mixer's own setup methods: call before GraphEngine::build().
void buildProject(const daw::core::project::Project& project, daw::core::routing::MixerBusId destination,
                   GraphEngine& graph, Mixer& mixer, daw::dsp::timestretch::ITimeStretchAlgorithm& stretchAlgorithm,
                   const daw::core::tempo::TempoMap* tempoMap);

}  // namespace daw::application
