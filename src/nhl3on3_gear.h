// nhl3on3_gear.h - gear models for the secret players: a mop for a stick and a tutu over the
// pants and a bag of bats on the back, made at startup from the game's own stick, pant and jersey models (see nhl3on3_roster.cpp).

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

// Where each part of the bag takes its colour on the jersey texture: flat swatches the
// painter puts in a corner of the layout no jersey triangle uses.
struct BagColour {
  float u, v;
};
struct BagColours {
  BagColour bag, trim, inside, strap, wood, willow, grip, metal, shaft;
};

// A jersey (rendering/jersey/jersey_*) with a bag slung across the back on a strap over the
// right shoulder, a baseball bat, a cricket bat and two golf clubs poking out of its top. The
// bag rides on the upper back; the strap follows the shirt it lies on.
rw4::Mesh BagOnJersey(const rw4::Mesh& jersey, const BagColours& colours);

// A player head's "head" mesh with a 3D mask added (from tools/fit_secret_mask.py: already
// in the head's space, its UVs on the face map). The mask, and the face under it, move with
// the head bone alone.
rw4::Mesh MaskOnHead(const rw4::Mesh& head, const rw4::Mesh& mask);

}  // namespace nhl3on3
