// Reads 3D models players bring along: glTF 2.0 (.glb / .gltf) and Wavefront .obj, with PNG and JPEG pictures.
// Files come from strangers: every offset is checked, broken input returns false.
#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include "math.h"

namespace tl {
struct Image {
    int w = 0, h = 0;
    std::vector<uint8_t> px; // RGBA
};

bool decodeImage(const std::string& file, Image& out); // PNG or JPEG
Image resized(const Image& s, int w, int h);

struct ModelMat {
    Vec3 color{.6f, .6f, .6f}; // linear
    float alpha = 1, rough = .6f, metal = 0, emis = 0;
    int image = -1;
    bool cut = false; // alpha test
};

struct ModelVtx {
    Vec3 p, n;
    float u = 0, v = 0;
};

struct ModelMesh {
    std::string name; // node names from the root down, lower case
    int mat = -1;
    std::vector<ModelVtx> v;
    std::vector<uint32_t> i;
};

struct ModelFile {
    std::vector<ModelMesh> mesh;
    std::vector<ModelMat> mat;
    std::vector<Image> image;
    size_t tris() const;
};

bool loadModel(const std::string& path, ModelFile& out, std::string& err);
} // namespace tl
