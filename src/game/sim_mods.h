// Motorcycle mods: finds what the player put into the mods folder and turns a foreign 3D model into the six moving parts of a bike.
#pragma once
#include <string>
#include <vector>
#include "render/mesh.h"

namespace tl {
struct ModEntry {
    std::string name, note, ini; // ini: generated or shipped bike file, empty if the mod cannot be used
    bool ok = false;
};

// Unpacks new archives and writes a bike file for every pack that has none. Safe to call again and again.
std::vector<ModEntry> scanMods(const std::string& modsDir);
bool addMod(const std::string& modsDir, const std::string& file, std::string& note); // copies one file into the folder
const std::vector<std::pair<const char*, const char*>>& modBases();                  // id, label: "drives like"

// Replaces the meshes of `m` (built for the same machine) with the model file. On failure `m` stays as it was.
bool applyModel(const Bike& b, BikeModel& m, std::string& err);
} // namespace tl
