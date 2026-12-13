#pragma once

// cymbalis_bench --stack DIR (Stack.cpp): 20" 13" 9" PRIMAL STACK, a preset made of parts, from its five
// part bakes in DIR (primal_stack_<part>.bake.json), each played by an engine of its own as the plugin plays
// them, on a dense pattern at 100 BPM. Reports the CPU per part and for the whole preset (the parts' render
// times added up), the real-time factor (marked under 3x; the 3x rule in CLAUDE.md is judged on CI's runner),
// the peak and the most noise voices that sounded together on each part; fails if a sample is not finite.
// --no-noise plays each part's bake with its noise layer off; --velocity V plays every strike at V (headroom).
int runStack(int argc, char** argv);
