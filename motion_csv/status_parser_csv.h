//status_parser_csv.h

#pragma once
#include <string>
#include <unordered_map>

struct StatusCsv {
    int state = 0;
    std::string mode = "STOP";
    int err = 0;
    double x = 0.0, y = 0.0;
    int pallet = 0, work = 0;
};

inline bool parseStatusLine(const std::string& line, StatusCsv& out) {
    if (line.rfind("STATUS,", 0) != 0) return false;
    std::unordered_map<std::string, std::string> kv;
    size_t pos = 7; // after "STATUS,"
    while (pos < line.size()) {
        size_t eq = line.find('=', pos);
        if (eq == std::string::npos) break;
        std::string key = line.substr(pos, eq - pos);
        size_t sep = line.find(',', eq + 1);
        std::string val = (sep == std::string::npos) ? line.substr(eq + 1) : line.substr(eq + 1, sep - (eq + 1));
        kv[key] = val;
        pos = (sep == std::string::npos) ? line.size() : sep + 1;
    }
    auto geti = [&](const char* k, int& v) { auto it = kv.find(k); if (it == kv.end()) return false; try { v = std::stoi(it->second); } catch (...) { return false; } return true; };
    auto getd = [&](const char* k, double& v) { auto it = kv.find(k); if (it == kv.end()) return false; try { v = std::stod(it->second); } catch (...) { return false; } return true; };
    auto gets = [&](const char* k, std::string& v) { auto it = kv.find(k); if (it == kv.end()) return false; v = it->second; return true; };
    geti("STATE", out.state);
    gets("MODE", out.mode);
    geti("ERR", out.err);
    getd("X", out.x);
    getd("Y", out.y);
    geti("PALLET", out.pallet);
    geti("WORK", out.work);
    return true;
}
