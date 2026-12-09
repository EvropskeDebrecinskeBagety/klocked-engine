#pragma once

#include <string>
#include <vector>

#include <glad/glad.h>
#include <GLFW/glfw3.h>
#include <glm/glm.hpp>

class Engine {
public:
    int build[2] = {1, 6}; // Major, Minor
    const char* build_type = "unstable"; // build type (unstable, release, alpha, beta)
    const char* eg_branch = "default"; // engine branch
    int build_date[3] = {9, 12, 2026}; // Day, Month, Year

    // crash codes, please do not modify them so that they can be used for troubleshooting by the official documentation.
    int c_memoryfault = 14;
    int c_glfw = 15;
    int c_unknown = -1;
    int c_aboutToExplode = 500; // never used. it's just a joke. if you see this code, it means the program is about to explode. please run away.
    int c_requirements = 5;
    
    // your custom codes
    int c_hauntedByDemon = 666;

    // error msg - please keep them as they are
    std::string error_msg1 = "Game crashed with EC: ";
    std::string error_msg2 = ". The error code may be listed with its description here: https://github.com/EvropskeDebrecinskeBagety/klocked-engine/wiki/Troubleshooting";

    // requirements
    bool check_req = true; // explains itself

    bool req_avx2 = false; // doesnt do anything yet. also good luck using avx in this engine. dont add avx if not needed (pls i beg you its better for pentium users (including me)).
    // msgs
    int req_ram_msg_num = req_ram;
    std::string req_ram_msg_unit = "MB";
    // use
    int req_ram = 512; // use in mb (example: 1gb = 1024, 8gb = 8096)

    // msg
    std::string ram_error_msg = "You need at least " + std::to_string(req_ram_msg_num) + req_ram_msg_unit + " of Memory to run this app. EC: " + std::to_string(c_requirements);

private: // not used, dont know if used_future = true
    void update();
    void render();
    GLFWwindow* window;
};