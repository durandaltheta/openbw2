// korean.cpp
//
// Translation unit for the Korean locale conversion tables and helpers.
// The bulk of the data currently still lives in the header (inside an
// anonymous namespace). This file exists so that the tables are compiled
// into the openbw-engine library once, and so that future extraction of
// the tables out of the header has a place to land.
//
// TODO: move the large static tables and cp949_to_unicode out of the header
// into this file (declare the public function in the header).

#include "engine/korean.h"

// Force the compiler to emit the code for the inline function in this TU
// (otherwise it may only appear in the TUs that call it).
namespace bwgame {
namespace korean {
// The function is currently inline in the header. No extra definition needed
// here yet.
}
}
