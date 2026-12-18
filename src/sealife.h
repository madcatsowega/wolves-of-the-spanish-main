#ifndef CORSAIR_SEALIFE_H
#define CORSAIR_SEALIFE_H

#include "math3d.h"
#include "raster3d.h"
#include "ship_voxel.h"

/* Living Caribbean Ocean: Dolphins, Breaching Whales, Reef Sharks, Manta Rays,
 * Flying Fish, Reef Shipwrecks, Open-Sea Salvage Flotsam & Seabird Fishing Shoals! */

void sealife_init(void);
void sealife_reset_for_showcase(Vec3 player_pos, float player_yaw);

/* Updates wildlife, reef wrecks, flotsam salvage & fishing shoals; returns non-NULL toast msg on event */
const char *sealife_update(float dt, VoxelShip *player, const VoxelShip *all_ships, int ship_count,
                           bool in_combat, char *toast_buf, int toast_cap);

/* Renders active marine wildlife, wrecks, flotsam & shoal seabirds (auto-thins in heavy combat!) */
void sealife_render(R3DTarget *t, const Camera3D *cam, bool in_combat);

/* Allows Y 3D Brass Spyglass to identify distant whales, reef wrecks, flotsam & fish shoals! */
bool sealife_scan_spyglass(const Camera3D *cam, char *title_out, int title_cap,
                           char *sub_out, int sub_cap);

#endif /* CORSAIR_SEALIFE_H */
