#pragma once

#include <string>
#include <vector>

#include <glad/glad.h>
#include <GLFW/glfw3.h>
#include <glm/glm.hpp>

class Engine {
public:
    int build[2] = {1, 5}; // Major, Minor
    const char* build_type = "unstable"; // build type (unstable, release, alpha, beta)
    const char* eg_branch = "default"; // engine branch
    int build_date[3] = {06, 12, 2026}; // Day, Month, Year
    // crash codes, please do not modify them so that they can be used for troubleshooting by the official documentation.
    int c_memoryfault = 14;
    int c_glfw = 15;
    int c_unknown = -1;
    int c_aboutToExplode = 500; // never used. it's just a joke. if you see this code, it means the program is about to explode. please run away.
    
    // your custom codes
    int c_hauntedByDemon = 666;

    // error msg - please keep them as they are
    std::string error_msg1 = "Game crashed with error code: ";
    std::string error_msg2 = ". The error code may be listed with its description here: https://github.com/EvropskeDebrecinskeBagety/klocked-engine/wiki/Troubleshooting";
private:
    void update();
    void render();
    GLFWwindow* window;
};