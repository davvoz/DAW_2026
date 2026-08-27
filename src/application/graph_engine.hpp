#pragma once

#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "core/graph/graph_snapshot.hpp"
#include "core/graph/graph_snapshot_publisher.hpp"
#include "core/graph/i_audio_graph_node.hpp"
#include "core/graph/node_id.hpp"
#include "infrastructure/memory/audio_buffer_pool.hpp"

namespace daw::application {

// Owns every node in the audio graph for the engine's entire lifetime (see
// docs/ARCHITECTURE.md, Fase 3, decision 2: node removal is explicitly out
// of scope until a later phase needs it — the reclamation problem of
// destroying a node while an older published snapshot might still
// reference it is real and deserves its own design, not a rushed one
// here). Computes a topologically-sorted processing plan off the audio
// thread and walks it on the audio thread once per block.
class GraphEngine {
public:
    explicit GraphEngine(std::uint32_t maxFramesPerBlock);

    // --- Setup-thread-only (non-RT). In this phase, graph construction
    // happens once, entirely before the audio stream is opened — like
    // AudioEngine::prepare() in Phase 2, none of these are safe to call
    // concurrently with processBlock()/routeParameterCommand(). Runtime
    // graph mutation (adding a track while playing) is a later-phase
    // capability. ---

    // Takes ownership of `node`, returns a stable NodeId for it.
    [[nodiscard]] daw::core::graph::NodeId addNode(std::unique_ptr<daw::core::graph::IAudioGraphNode> node);

    // Connects `from`'s output to `to`'s input. Calling this more than once
    // with the same `to` gives it multiple producers, summed by the engine
    // before `to`'s process() is called (see ARCHITECTURE.md decision 3 —
    // summing is the engine's job, not the node's).
    void connect(daw::core::graph::NodeId from, daw::core::graph::NodeId to);

    // Marks which node's output processBlock() copies to the device.
    void setMaster(daw::core::graph::NodeId master);

    // Sets the sample rate every node sees in AudioBlockContext.
    void prepare(double sampleRate) noexcept;

    // Computes topological order (Kahn's algorithm) and publishes a new
    // GraphSnapshot. Returns false — leaving any previously published
    // snapshot in effect — if the graph has a cycle, no master is set, a
    // connected producer/consumer pair disagrees on channel count, or the
    // graph exceeds the fixed step limit; call lastErrorMessage() for
    // details.
    [[nodiscard]] bool build();
    [[nodiscard]] std::string lastErrorMessage() const { return lastError_; }

    // --- Audio-thread-only (RT-safe): no allocation, no lock. ---

    // No-op if `nodeId` is out of range: dropping a stale/invalid command
    // is preferable to a crash for something this non-critical.
    void routeParameterCommand(daw::core::graph::NodeId nodeId, daw::core::graph::NodeParameterId parameterId,
                                float value) noexcept;

    // Walks the current snapshot in topological order and copies the
    // master step's output into `outputs`. Writes silence instead if no
    // snapshot has been published yet, or if the block would need more
    // scratch buffers/steps than were reserved at construction (see
    // ARCHITECTURE.md decision 5) — never allocates as a fallback.
    // `transport` is forwarded verbatim into every step's AudioBlockContext
    // (Fase 9, decisione 3; widened from a bare seconds double to
    // TransportSnapshot in Fase 10, decisione 1) — GraphEngine does not own
    // or compute this itself, the caller (today AudioEngine, in the future a
    // real Transport-driven callback) does.
    void processBlock(std::span<float* const> outputs, std::uint32_t numFrames,
                       const daw::core::graph::TransportSnapshot& transport) noexcept;

private:
    static constexpr std::uint32_t kMaxSteps = 64;
    static constexpr std::uint32_t kMaxTotalOutputBuffers = 128;
    static constexpr std::uint32_t kMaxChannelsPerStep = 8;

    void writeSilence(std::span<float* const> outputs, std::uint32_t numFrames) noexcept;

    std::vector<std::unique_ptr<daw::core::graph::IAudioGraphNode>> nodes_;
    std::vector<std::pair<daw::core::graph::NodeId, daw::core::graph::NodeId>> edges_;
    daw::core::graph::NodeId master_{};
    bool masterSet_{false};
    double sampleRate_{48000.0};
    std::string lastError_;

    daw::core::graph::TripleBufferPublisher<daw::core::graph::GraphSnapshot> publisher_;
    daw::infrastructure::memory::AudioBufferPool bufferPool_;

    // Audio-thread-only scratch state, reserved once here (never
    // reallocated afterwards): stepOutputBuffers_/stepBufferRange_ persist
    // for the whole block (later steps read earlier steps' output), the
    // rest are reused per-step.
    std::vector<daw::infrastructure::memory::PooledBuffer> stepOutputBuffers_;
    std::vector<std::pair<std::uint32_t, std::uint32_t>> stepBufferRange_;
    std::vector<daw::infrastructure::memory::PooledBuffer> mixBufferScratch_;
    std::vector<float*> inputPointerScratch_;
    std::vector<float*> outputPointerScratch_;
};

}  // namespace daw::application
