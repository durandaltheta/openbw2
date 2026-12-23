// bwgame.cpp
//
// Dedicated translation unit for the core game simulation.
// The majority of the implementation currently still lives in the header
// (engine/inc/engine/bwgame.h). This file ensures the large header is
// compiled into the openbw-engine library, and provides a landing place
// for future extraction of non-template member function bodies.
//
// Moving large function definitions here (and leaving only declarations
// in the header) will significantly improve incremental compile times
// when making surgical changes to the simulation.

#include "engine/bwgame.h"

// The current code is header-only. No additional definitions yet.
