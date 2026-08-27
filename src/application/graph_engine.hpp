#pragma once

#include <atomic>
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

// Owns every node in the audio graph for the engine's entire lifetime — a
// node is never destroyed once added, only disconnected. This sidesteps
// the reclamation problem docs/ARCHITECTURE.md (Fase 3, decision 2)
// originally deferred (destroying a node while an older published
// GraphSnapshot might still reference it is a real hazard-pointer/RCU-style
// problem): instead of ever freeing a node, "removing" it from the graph
// (deleting a track/clip, or replacing one — see disconnect()) just drops
// its edges, so build()'s reachability pass (see build()'s own comment)
// stops including it in the published plan. The node object itself stays
// allocated, inert, in `nodes_` for the rest of the session — a small,
// bounded amount of retained memory per edit, traded deliberately for never
// needing an audio-thread-safe free. Computes a topologically-sorted
// processing plan off the audio thread and walks it on the audio thread
// once per block.
class GraphEngine {
public:
    explicit GraphEngine(std::uint32_t maxFramesPerBlock);

    // --- Setup-thread-only (non-RT), meaning: callable only from the one
    // designated writer thread (the GUI/setup thread) — never concurrently
    // with each other, and never from a second non-audio thread. Unlike the
    // original Phase 3 restriction, these ARE now safe to call while the
    // audio thread concurrently runs processBlock()/routeParameterCommand():
    // addNode()/connect()/disconnect() only ever mutate `nodes_`/`edges_`,
    // which the audio thread never reads directly (only routeParameterCommand
    // indexes into `nodes_`, guarded by publishedNodeCount_ — see addNode()),
    // and build() only ever publishes through the existing wait-free
    // TripleBufferPublisher, which was already designed for a writer that
    // republishes repeatedly while the reader runs (see
    // graph_snapshot_publisher.hpp's own comment) — this was simply never
    // exercised by a second build() call until now. ---

    // Takes ownership of `node`, returns a stable NodeId for it. Safe to
    // call after build() has already run and processBlock() is live (see
    // class comment above) — the new node has no edges yet, so it won't be
    // included in any snapshot until connect() + build() wire it in.
    // Rejects growth past the fixed kMaxNodesEverAllocated cap (returns a
    // NodeId that will always be treated as stale/out-of-range by every
    // consumer, and sets lastErrorMessage()) rather than reallocating
    // `nodes_` — reallocating while routeParameterCommand() concurrently
    // reads it would be a data race.
    [[nodiscard]] daw::core::graph::NodeId addNode(std::unique_ptr<daw::core::graph::IAudioGraphNode> node);

    // Connects `from`'s output to `to`'s input. Calling this more than once
    // with the same `to` gives it multiple producers, summed by the engine
    // before `to`'s process() is called (see ARCHITECTURE.md decision 3 —
    // summing is the engine's job, not the node's).
    void connect(daw::core::graph::NodeId from, daw::core::graph::NodeId to);

    // Removes one (from, to) edge added by a prior connect() call (erases
    // only the first matching pair, same "one call undoes one call"
    // contract as the edge list being a plain multiset). This is how a live
    // edit "removes" a node from the graph without ever destroying it — see
    // class comment: after the next build(), a node with no remaining path
    // to the master is simply left out of the published plan.
    void disconnect(daw::core::graph::NodeId from, daw::core::graph::NodeId to);

    // Marks which node's output processBlock() copies to the device.
    void setMaster(daw::core::graph::NodeId master);

    // Sets the sample rate every node sees in AudioBlockContext.
    void prepare(double sampleRate) noexcept;

    // Computes a topological processing plan and publishes a new
    // GraphSnapshot — safe to call repeatedly over the life of the engine,
    // including while processBlock() runs concurrently (see class comment).
    // Only nodes with a path to the master node (Kahn's algorithm restricted
    // to that reachable subgraph) are included: a node an edit has fully
    // disconnected is simply left out, however long ago it was added, and
    // does not count against kMaxSteps — this is what lets `nodes_` grow
    // for the whole session without every past edit's now-orphaned nodes
    // eating into the live step budget. Returns false — leaving any
    // previously published snapshot in effect — if the reachable subgraph
    // has a cycle, no master is set, a connected producer/consumer pair
    // disagrees on channel count, or the reachable subgraph exceeds the
    // fixed step limit; call lastErrorMessage() for details.
    [[nodiscard]] bool build();
    [[nodiscard]] std::string lastErrorMessage() const { return lastError_; }

    // --- Audio-thread-only (RT-safe): no allocation, no lock. ---

    // No-op if `nodeId` is out of range: dropping a stale/invalid command
    // is preferable to a crash for something this non-critical. Range is
    // checked against publishedNodeCount_ (an acquire load), not
    // nodes_.size() — the writer thread may be concurrently push_back-ing
    // into `nodes_` (see addNode()), and reading its size directly here
    // would be a data race. `nodes_` itself never reallocates once
    // constructed (reserved to kMaxNodesEverAllocated up front), so an
    // index below the acquired count is always safe to dereference.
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
    // Total nodes ever allocated over the whole session, not the number
    // live in any one processed block (that's kMaxSteps, above) — a live-
    // editing session keeps every retired node around (see class comment),
    // so this needs to be generous. `nodes_` is reserved to this capacity
    // at construction so it never reallocates afterwards (see addNode()).
    static constexpr std::uint32_t kMaxNodesEverAllocated = 65536;

    void writeSilence(std::span<float* const> outputs, std::uint32_t numFrames) noexcept;

    std::vector<std::unique_ptr<daw::core::graph::IAudioGraphNode>> nodes_;
    // Mirrors nodes_.size(), published with release ordering after each
    // addNode() so routeParameterCommand() (audio thread) can acquire-load
    // a safe upper bound without racing the writer thread's push_back —
    // see routeParameterCommand()'s own comment.
    std::atomic<std::uint32_t> publishedNodeCount_{0};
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
