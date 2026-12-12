// The client's clock above 60 frames a second (issue 247; game_clock.cpp says how).
#pragma once

#ifdef __cplusplus
extern "C" {
#endif

// Once a frame, from AppIdle (X/Common/Game.cpp, patched in cmake/DecompSources.cmake):
// <now> is the game clock (3000 ticks a second), <smoothed> the game's own smoothing of it.
// Returns the time the client is given.
unsigned long long d3_game_clock(unsigned long long now, unsigned long long smoothed);
// From sClientCheckClock (X/Client/CGame.cpp): the predicted server time is <error> ticks off
// after <ticks> client ticks. Returns nonzero when the gap should be closed at once (issue 304).
int d3_game_clock_check(float error, unsigned ticks);
// The frame log's "clock:" line for the frames since the last call, without a newline; 0 when
// there were none. Any thread.
int d3_game_clock_line(char * out, unsigned long size);

#ifdef __cplusplus
}
#endif
