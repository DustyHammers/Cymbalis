#pragma once

// cymbalis_bench --stack DIR [--preset ID] (Stack.cpp): a preset made of parts (shared/cymbal/SlotTable.h; 20" 13" 9"
// PRIMAL STACK unless --preset names another: 9" 6" CHIME STACK, chime_stack_9_6, or 10" 7" CHIME STACK,
// chime_stack_10_7), from its part bakes in DIR (the files SlotTable.h names), each played by an engine copy of its own
// as the plugin plays them, on a dense pattern at 100 BPM: PRIMAL STACK's own, or for another preset its rows in
// slot order in turn on eighth notes. Reports the CPU per part and for the whole preset (the parts' render times
// added up), the real-time factor (marked under 3x; the 3x rule in CLAUDE.md is judged on CI's runner), the peak
// and the most noise voices that sounded together on each part; fails if a sample is not finite. --no-noise plays
// each part's bake with its noise layer off; --velocity V plays every strike at V (headroom).
int runStack(int argc, char** argv);
