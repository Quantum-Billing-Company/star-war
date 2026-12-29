// Ships, enemies and props built from simple shapes in code. Vertex color alpha
// holds the material id (see kMeshFS):
//   0 hull paint with panel lines, 1 accent paint (player color), 2 dark metal,
//   3 canopy glass, 4 engine glow, 5 small light, 6 dark crystal, 7 enemy core
//   glow, 8 rock, 9 carrier hull, 10 carrier light, 11 hangar floor
// Ships and small enemies point their nose along -Z; the carrier along +Z.
#pragma once
#include "../gfx/gfx.h"
#include "../game/space.h"

namespace ns {

enum Mat : int { MHull = 0, MAccent, MDark, MGlass, MEngine, MLight, MCrystal, MCore, MRock, MCarrier, MCarrierLight, MFloor };

MeshData buildShip(ShipKind k);
MeshData buildShard();
MeshData buildDiver();
MeshData buildMine();
MeshData buildRock(uint32_t seed);
MeshData buildCarrier();
MeshData buildMissile();
MeshData buildSphere(int slices, int stacks);
MeshData buildDisc(int segs);

// Where each ship's engines are (local space), for the exhaust glow.
int shipEngines(ShipKind k, vec3* out, float* radius);
// Wingtip gun ports, for muzzle flashes.
vec3 shipGun(ShipKind k, int side);

}  // namespace ns
