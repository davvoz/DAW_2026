#pragma once

namespace daw::application {

// Phase 1 has no audio graph yet (that is Phase 3): this proves the
// device-open -> realtime-callback -> device-close plumbing actually
// compiles, links, and runs end to end before anything is built on top of
// it. Returns a process exit code: 0 on success or on an expected "no audio
// hardware" condition (headless CI, offline render host), non-zero on a
// genuine failure.
int runAudioSmokeTest();

}  // namespace daw::application
