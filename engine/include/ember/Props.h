#pragma once
// Procedural props (vehicles, gear, buildings, street furniture). Available by name in the asset
// browser: "Car 1".."Car 6", "Glider", "Sword", "Shield", "Bow", "Staff", "Barrel", "Explosive Barrel",
// "Lamp Post", "Flag Pole", "Building 1".."Building 12", "Fence", "Crate", "Tent", "Campfire".
#include "ember/Procedural.h"
#include "ember/Renderer.h"
#include <vector>

namespace ember::proc {

struct PropPart { MeshData mesh; Material material; };

std::vector<PropPart> Car(int variant);
std::vector<PropPart> Glider();
std::vector<PropPart> Sword();
std::vector<PropPart> Shield();
std::vector<PropPart> Bow();
std::vector<PropPart> Staff();
std::vector<PropPart> Barrel(bool explosive);
std::vector<PropPart> LampPost();
std::vector<PropPart> FlagPole();
std::vector<PropPart> Building(int variant);
std::vector<PropPart> Fence();
std::vector<PropPart> Crate();
std::vector<PropPart> Tent();
std::vector<PropPart> Campfire();
std::vector<PropPart> Fish();
std::vector<PropPart> PortalRing();
std::vector<PropPart> Crop(int kind, int stage);
std::vector<PropPart> Furniture(const std::string& kind);       // "Fish": ~0.35 m, faces -Z (the Fish school behaviour moves them)
std::vector<PropPart> Seaweed();    // "Seaweed": swaying ribbons for lakes and the sea floor
std::vector<PropPart> LilyPads();   // "Lily Pads": floating pads with a flower

} // namespace ember::proc
