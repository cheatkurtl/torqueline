// Logging, INI files, timing, filesystem locations.
#pragma once
#include <map>
#include <string>
#include <vector>

namespace tl {
void logInit(const std::string& path);
void logf(const char* fmt, ...);
double nowSec();
bool readFile(const std::string& path, std::string& out);
bool writeFile(const std::string& path, const void* data, size_t size); // atomic: temp file + rename
bool fileExists(const std::string& path);
void makeDirs(const std::string& path);
std::vector<std::string> listDir(const std::string& path, bool dirs, const char* ext = "");
std::string exeDir();
std::string userDir(); // saves, config, caches ($TORQUELINE_HOME overrides)
std::string dataDir(); // folder that contains "shaders" and "bikes"

struct Ini { // "section.key" -> value
    std::map<std::string, std::string> kv;
    bool load(const std::string& path);
    void parse(const std::string& text);
    std::string dump() const;
    bool save(const std::string& path) const;

    bool has(const std::string& k) const { return kv.count(k) > 0; }

    std::string str(const std::string& k, const std::string& def = "") const;
    float num(const std::string& k, float def) const;
    int integer(const std::string& k, int def) const;
    bool flag(const std::string& k, bool def) const;
    std::vector<float> nums(const std::string& k, std::vector<float> def = {}) const;

    void set(const std::string& k, const std::string& v) { kv[k] = v; }

    void set(const std::string& k, float v);
    void set(const std::string& k, int v);

    void set(const std::string& k, bool v) { kv[k] = v ? "1" : "0"; }

    void merge(const Ini& o) {
        for (auto& e : o.kv)
            kv[e.first] = e.second;
    }
};
} // namespace tl
