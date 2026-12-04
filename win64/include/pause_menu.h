#pragma once

#include <glad/glad.h>
#include <GLFW/glfw3.h>

class PauseMenu {
public:
    bool init(const char* game_logo_path,
              const char* resume_tex_path,
              const char* quit_tex_path,
              GLuint fallback_tex,
              int fb_width,
              int fb_height);
    void resize(int fb_width, int fb_height);

    void toggle();
    bool is_open() const { return open_; }

    void update(GLFWwindow* window, int fb_width, int fb_height, bool& out_quit_requested);
    void render(int fb_width, int fb_height);

    void begin_scene_capture(int fb_width, int fb_height);
    void end_scene_capture(int fb_width, int fb_height);

    void shutdown();

private:
    bool open_ = false;
    int selected_ = 0; // 0 = Resume, 1 = Quit
    bool esc_was_down_ = false;
    bool enter_was_down_ = false;
    bool mouse_was_down_ = false;

    int fbo_w_ = 0;
    int fbo_h_ = 0;

    GLuint scene_fbo_ = 0;
    GLuint scene_tex_ = 0;
    GLuint scene_rbo_ = 0;

    GLuint ping_fbo_ = 0;
    GLuint ping_tex_ = 0;

    GLuint quad_vao_ = 0;
    GLuint quad_vbo_ = 0;

    GLuint blur_shader_ = 0;
    GLuint rect_shader_ = 0;

    GLuint logo_tex_ = 0;
    bool owns_logo_tex_ = false;

    GLuint resume_tex_ = 0;
    bool owns_resume_tex_ = false;

    GLuint quit_tex_ = 0;
    bool owns_quit_tex_ = false;

    void create_fbos(int w, int h);
    void destroy_fbos();
    void apply_blur(int w, int h);
    void draw_quad_ndc(float cx, float cy, float w, float h, GLuint tex,
                       float r, float g, float b, float a, bool use_tex, bool flip_v);
};