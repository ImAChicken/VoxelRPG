#pragma once
// ─────────────────────────────────────────────────────────────
// Threads.h — small things about threads the standard library
// leaves out. The platform code lives in Threads.cpp (never
// windows.h in a header).
// ─────────────────────────────────────────────────────────────

namespace threads {

// The calling thread a step below normal priority: background work (the world
// streamer's workers, the far view's) that the CPU should give way on to the
// main thread, which has a frame to finish. Eddie, 2026-12-07, with the slice
// streaming on all 8 workers: "I am now getting some frame drops"
void belowNormal();

} // namespace threads
