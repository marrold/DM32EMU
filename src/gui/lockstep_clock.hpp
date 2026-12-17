// SPDX-License-Identifier: MIT
#pragma once

#include <atomic>
#include <cstdint>

// Keeps the two radios of the dual window within a small window of each other in
// emulated time. Each radio publishes its emulated CPU time (cycles plus an offset
// that lines it up with its peer when it starts or resumes); a radio that gets
// ahead of an active peer waits for it. A paused, stopped or not yet loaded radio
// is not active and never holds the other one back.
struct LockstepClock {
	static constexpr int64_t WINDOW_CYCLES = 50000;	// about 0.3 ms at 168 MHz
	std::atomic<bool> enabled{true};
	std::atomic<bool> active[2] = {false, false};
	std::atomic<int64_t> total[2] = {0, 0};
};
