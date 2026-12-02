#pragma once

#include <glad/glad.h>
#include <GLFW/glfw3.h>

struct Intro {
    bool active = true;
    float elapsed = 0.0f;

    float company_fade_start = 0.2f;
    float company_fade_end = 1.6f;

    float bottom_fade_start = 1.3f;
    float bottom_fade_end = 2.6f;

    float total_duration = 3.6f;

    GLuint shader_program = 0;
    GLuint quad_vao = 0;
    GLuint quad_vbo = 0;

    GLuint company_tex = 0;
    GLuint bottom_tex = 0;
    bool owns_company_tex = false;
    bool owns_bottom_tex = false;

    GLint loc_pos_size = -1;
    GLint loc_alpha = -1;
    GLint loc_tex = -1;

    bool init(const char* company_logo_path, const char* bottom_logo_path, GLuint fallback_tex);
    void update(GLFWwindow* window, float dt);
    void render(int fb_width, int fb_height, const float bg_color[3]) const;
    void skip();
    void shutdown();

    bool is_done() const { return !active; }
};