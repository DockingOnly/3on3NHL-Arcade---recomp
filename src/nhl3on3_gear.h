// nhl3on3_gear.h - gear models for the secret players: a mop for a stick and a tutu over the
// pants, made at startup from the game's own stick and pant models (see nhl3on3_roster.cpp).

#pragma once

#include "nhl3on3_rw4.h"

namespace nhl3on3 {

// A mop from a skater stick (rendering/stick/stick_0_0_*): the shaft kept, plain dark, and
// the blade swapped for a bundle of white strings. The strings take the stick texture's
// white at (white_u, white_v), the shaft its dark at (dark_u, dark_v).
rw4::Mesh MopFromStick(const rw4::Mesh& stick, float white_u, float white_v, float dark_u, float dark_v);

// Skater pants (rendering/pant/pant_0_0_*) with a tutu around the hips: three ruffled layers
// flaring out, bound to the pelvis. The tutu takes the pants texture at (u, v), a spot of the
// pants' main colour.
rw4::Mesh TutuOnPants(const rw4::Mesh& pants, float u, float v);

}  // namespace nhl3on3
