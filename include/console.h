#pragma once

#include <string>
#include <vector>

#include <glad/glad.h>
#include <GLFW/glfw3.h>
#include <glm/glm.hpp>

class Console {
public:
    bool init(int fb_width, int fb_height);
    void shutdown();

    void toggle();
    bool is_open() const { return open_; }

    void log(const std::string& line);
    void clear();

    void update(GLFWwindow* window, int fb_width, int fb_height,
                glm::vec3& player_pos, glm::vec3& player_vel,
                float& move_speed, float& gravity);
    void render(int fb_width, int fb_height);
    void render_debug_hud(int fb_width, int fb_height,
                          float fps, float frame_ms,
                          const glm::vec3& player_pos);

    void on_char_input(unsigned int codepoint);

private:
    bool open_ = false;
    bool toggle_was_down_ = false;
    bool enter_was_down_ = false;
    bool backspace_was_down_ = false;

    std::string input_;
    std::vector<std::string> history_;

    GLuint vao_ = 0;
    GLuint vbo_ = 0;
    GLuint rect_shader_ = 0;
    GLuint text_shader_ = 0;
    GLuint font_tex_ = 0;

    void create_font_texture();
    void draw_rect_ndc(float cx, float cy, float w, float h,
                       float r, float g, float b, float a);
    void draw_text_ndc(const std::string& text, float left_x, float center_y,
                       float scale_h, float r, float g, float b, float a);
    void execute_command(const std::string& cmd_line,
                         glm::vec3& player_pos, glm::vec3& player_vel,
                         float& move_speed, float& gravity);
};