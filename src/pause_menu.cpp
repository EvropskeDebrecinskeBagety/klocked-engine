#include "pause_menu.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iostream>

#include <stb_image.h>

namespace {

const char* kQuadVertexShader = R"(
#version 330 core
layout (location = 0) in vec2 aLocalPos;
layout (location = 1) in vec2 aTexCoord;

out vec2 vTexCoord;

uniform vec4 uRect;
uniform float uFlipV;

void main() {
    vTexCoord = vec2(aTexCoord.x, uFlipV > 0.5 ? (1.0 - aTexCoord.y) : aTexCoord.y);
    vec2 pos = uRect.xy + aLocalPos * uRect.zw;
    gl_Position = vec4(pos, 0.0, 1.0);
}
)";

const char* kBlurFragmentShader = R"(
#version 330 core
in vec2 vTexCoord;
out vec4 FragColor;

uniform sampler2D uTex;
uniform vec2 uDir;

void main() {
    const float weights[5] = float[](0.227027, 0.1945946, 0.1216216, 0.054054, 0.016216);
    vec3 result = texture(uTex, vTexCoord).rgb * weights[0];
    for (int i = 1; i < 5; ++i) {
        vec2 offset = uDir * float(i) * 1.6;
        result += texture(uTex, vTexCoord + offset).rgb * weights[i];
        result += texture(uTex, vTexCoord - offset).rgb * weights[i];
    }
    FragColor = vec4(result, 1.0);
}
)";

const char* kRectFragmentShader = R"(
#version 330 core
in vec2 vTexCoord;
out vec4 FragColor;

uniform sampler2D uTex;
uniform vec4 uColor;
uniform int uUseTex;

void main() {
    if (uUseTex != 0) {
        vec4 t = texture(uTex, vTexCoord);
        FragColor = vec4(t.rgb * uColor.rgb, t.a * uColor.a);
    } else {
        FragColor = uColor;
    }
}
)";

GLuint compile_shader(GLenum type, const char* src) {
    GLuint s = glCreateShader(type);
    glShaderSource(s, 1, &src, nullptr);
    glCompileShader(s);
    int ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[512];
        glGetShaderInfoLog(s, sizeof(log), nullptr, log);
        std::cerr << "PauseMenu shader error:\n" << log << "\n";
    }
    return s;
}

GLuint link_program(const char* vs_src, const char* fs_src) {
    GLuint vs = compile_shader(GL_VERTEX_SHADER, vs_src);
    GLuint fs = compile_shader(GL_FRAGMENT_SHADER, fs_src);
    GLuint prog = glCreateProgram();
    glAttachShader(prog, vs);
    glAttachShader(prog, fs);
    glLinkProgram(prog);
    int ok = 0;
    glGetProgramiv(prog, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[512];
        glGetProgramInfoLog(prog, sizeof(log), nullptr, log);
        std::cerr << "PauseMenu link error:\n" << log << "\n";
    }
    glDeleteShader(vs);
    glDeleteShader(fs);
    return prog;
}

GLuint load_tex_or_fallback(const char* path, GLuint fallback_tex, bool& owns_tex) {
    owns_tex = false;
    stbi_set_flip_vertically_on_load(true);

    int w = 0, h = 0, channels = 0;
    unsigned char* data = stbi_load(path, &w, &h, &channels, 4);
    if (!data) {
        std::cerr << "PauseMenu texture missing: " << path << " -> using fallback\n";
        return fallback_tex;
    }

    GLuint tex = 0;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, data);
    glGenerateMipmap(GL_TEXTURE_2D);

    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

    stbi_image_free(data);
    glBindTexture(GL_TEXTURE_2D, 0);
    owns_tex = true;
    return tex;
}

} // namespace

void PauseMenu::create_fbos(int w, int h) {
    destroy_fbos();
    fbo_w_ = std::max(1, w);
    fbo_h_ = std::max(1, h);

    glGenFramebuffers(1, &scene_fbo_);
    glBindFramebuffer(GL_FRAMEBUFFER, scene_fbo_);

    glGenTextures(1, &scene_tex_);
    glBindTexture(GL_TEXTURE_2D, scene_tex_);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, fbo_w_, fbo_h_, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, scene_tex_, 0);

    glGenRenderbuffers(1, &scene_rbo_);
    glBindRenderbuffer(GL_RENDERBUFFER, scene_rbo_);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, fbo_w_, fbo_h_);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, scene_rbo_);

    glGenFramebuffers(1, &ping_fbo_);
    glBindFramebuffer(GL_FRAMEBUFFER, ping_fbo_);

    glGenTextures(1, &ping_tex_);
    glBindTexture(GL_TEXTURE_2D, ping_tex_);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, fbo_w_, fbo_h_, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, ping_tex_, 0);

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glBindTexture(GL_TEXTURE_2D, 0);
    glBindRenderbuffer(GL_RENDERBUFFER, 0);
}

void PauseMenu::destroy_fbos() {
    if (scene_rbo_) { glDeleteRenderbuffers(1, &scene_rbo_); scene_rbo_ = 0; }
    if (scene_tex_) { glDeleteTextures(1, &scene_tex_); scene_tex_ = 0; }
    if (scene_fbo_) { glDeleteFramebuffers(1, &scene_fbo_); scene_fbo_ = 0; }
    if (ping_tex_)  { glDeleteTextures(1, &ping_tex_); ping_tex_ = 0; }
    if (ping_fbo_)  { glDeleteFramebuffers(1, &ping_fbo_); ping_fbo_ = 0; }
}

bool PauseMenu::init(const char* game_logo_path,
                     const char* resume_tex_path,
                     const char* quit_tex_path,
                     GLuint fallback_tex,
                     int fb_width,
                     int fb_height) {
    blur_shader_ = link_program(kQuadVertexShader, kBlurFragmentShader);
    rect_shader_ = link_program(kQuadVertexShader, kRectFragmentShader);

    const float quad_verts[] = {
        -0.5f, -0.5f,   0.0f, 0.0f,
         0.5f, -0.5f,   1.0f, 0.0f,
         0.5f,  0.5f,   1.0f, 1.0f,

         0.5f,  0.5f,   1.0f, 1.0f,
        -0.5f,  0.5f,   0.0f, 1.0f,
        -0.5f, -0.5f,   0.0f, 0.0f,
    };

    glGenVertexArrays(1, &quad_vao_);
    glGenBuffers(1, &quad_vbo_);
    glBindVertexArray(quad_vao_);
    glBindBuffer(GL_ARRAY_BUFFER, quad_vbo_);
    glBufferData(GL_ARRAY_BUFFER, sizeof(quad_verts), quad_verts, GL_STATIC_DRAW);

    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), nullptr);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), reinterpret_cast<const void*>(2 * sizeof(float)));
    glEnableVertexAttribArray(1);

    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glBindVertexArray(0);

    logo_tex_   = load_tex_or_fallback(game_logo_path, fallback_tex, owns_logo_tex_);
    resume_tex_ = load_tex_or_fallback(resume_tex_path, fallback_tex, owns_resume_tex_);
    quit_tex_   = load_tex_or_fallback(quit_tex_path, fallback_tex, owns_quit_tex_);

    create_fbos(fb_width, fb_height);
    open_ = false;
    selected_ = 0;
    return true;
}

void PauseMenu::resize(int fb_width, int fb_height) {
    if (fb_width > 0 && fb_height > 0 && (fb_width != fbo_w_ || fb_height != fbo_h_)) {
        create_fbos(fb_width, fb_height);
    }
}

void PauseMenu::toggle() {
    open_ = !open_;
    if (open_) {
        selected_ = 0;
    }
}

void PauseMenu::begin_scene_capture(int fb_width, int fb_height) {
    if (!open_) return;
    resize(fb_width, fb_height);
    glBindFramebuffer(GL_FRAMEBUFFER, scene_fbo_);
    glViewport(0, 0, fbo_w_, fbo_h_);
}

void PauseMenu::end_scene_capture(int fb_width, int fb_height) {
    if (!open_) return;
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, fb_width, fb_height);
}

void PauseMenu::apply_blur(int w, int h) {
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    glViewport(0, 0, w, h);

    glUseProgram(blur_shader_);
    glBindVertexArray(quad_vao_);
    glUniform4f(glGetUniformLocation(blur_shader_, "uRect"), 0.0f, 0.0f, 2.0f, 2.0f);
    glUniform1f(glGetUniformLocation(blur_shader_, "uFlipV"), 0.0f);
    glUniform1i(glGetUniformLocation(blur_shader_, "uTex"), 0);
    glActiveTexture(GL_TEXTURE0);

    for (int pass = 0; pass < 2; ++pass) {
        glBindFramebuffer(GL_FRAMEBUFFER, ping_fbo_);
        glBindTexture(GL_TEXTURE_2D, scene_tex_);
        glUniform2f(glGetUniformLocation(blur_shader_, "uDir"), 1.0f / static_cast<float>(w), 0.0f);
        glDrawArrays(GL_TRIANGLES, 0, 6);

        glBindFramebuffer(GL_FRAMEBUFFER, scene_fbo_);
        glBindTexture(GL_TEXTURE_2D, ping_tex_);
        glUniform2f(glGetUniformLocation(blur_shader_, "uDir"), 0.0f, 1.0f / static_cast<float>(h));
        glDrawArrays(GL_TRIANGLES, 0, 6);
    }

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glBindTexture(GL_TEXTURE_2D, 0);
    glBindVertexArray(0);
    glUseProgram(0);
}

void PauseMenu::draw_quad_ndc(float cx, float cy, float w, float h, GLuint tex,
                             float r, float g, float b, float a, bool use_tex, bool flip_v) {
    glUseProgram(rect_shader_);
    glBindVertexArray(quad_vao_);
    glUniform4f(glGetUniformLocation(rect_shader_, "uRect"), cx, cy, w, h);
    glUniform4f(glGetUniformLocation(rect_shader_, "uColor"), r, g, b, a);
    glUniform1i(glGetUniformLocation(rect_shader_, "uUseTex"), use_tex ? 1 : 0);
    glUniform1f(glGetUniformLocation(rect_shader_, "uFlipV"), flip_v ? 1.0f : 0.0f);

    glActiveTexture(GL_TEXTURE0);
    glUniform1i(glGetUniformLocation(rect_shader_, "uTex"), 0);
    glBindTexture(GL_TEXTURE_2D, use_tex ? tex : 0);

    glDrawArrays(GL_TRIANGLES, 0, 6);

    glBindTexture(GL_TEXTURE_2D, 0);
    glBindVertexArray(0);
    glUseProgram(0);
}

void PauseMenu::update(GLFWwindow* window, int fb_width, int fb_height, bool& out_quit_requested) {
    out_quit_requested = false;

    const bool esc_down = glfwGetKey(window, GLFW_KEY_ESCAPE) == GLFW_PRESS;
    if (esc_down && !esc_was_down_) {
        toggle();
    }
    esc_was_down_ = esc_down;

    if (!open_) return;

    static bool up_was = false, down_was = false;
    const bool up_down = (glfwGetKey(window, GLFW_KEY_UP) == GLFW_PRESS) || (glfwGetKey(window, GLFW_KEY_W) == GLFW_PRESS);
    const bool down_down = (glfwGetKey(window, GLFW_KEY_DOWN) == GLFW_PRESS) || (glfwGetKey(window, GLFW_KEY_S) == GLFW_PRESS);
    if (up_down && !up_was) selected_ = (selected_ + 1) % 2;
    if (down_down && !down_was) selected_ = (selected_ + 1) % 2;
    up_was = up_down;
    down_was = down_down;

    const float btn_w = 0.42f;
    const float btn_h = 0.11f;
    const float btn_x = -0.68f;
    const float btn0_y = -0.15f;
    const float btn1_y = -0.32f;

    double mx = 0.0, my = 0.0;
    glfwGetCursorPos(window, &mx, &my);
    const float ndc_x = (fb_width > 0) ? static_cast<float>((mx / fb_width) * 2.0 - 1.0) : 0.0f;
    const float ndc_y = (fb_height > 0) ? static_cast<float>(1.0 - (my / fb_height) * 2.0) : 0.0f;

    auto hit_btn = [&](float bx, float by) {
        return std::abs(ndc_x - bx) <= btn_w * 0.5f && std::abs(ndc_y - by) <= btn_h * 0.5f;
    };

    if (hit_btn(btn_x, btn0_y)) selected_ = 0;
    else if (hit_btn(btn_x, btn1_y)) selected_ = 1;

    const bool enter_down = (glfwGetKey(window, GLFW_KEY_ENTER) == GLFW_PRESS) || (glfwGetKey(window, GLFW_KEY_KP_ENTER) == GLFW_PRESS);
    const bool mouse_down = glfwGetMouseButton(window, GLFW_MOUSE_BUTTON_LEFT) == GLFW_PRESS;

    const bool clicked_btn0 = (mouse_down && !mouse_was_down_ && hit_btn(btn_x, btn0_y));
    const bool clicked_btn1 = (mouse_down && !mouse_was_down_ && hit_btn(btn_x, btn1_y));
    const bool pressed_enter = (enter_down && !enter_was_down_);

    enter_was_down_ = enter_down;
    mouse_was_down_ = mouse_down;

    if (clicked_btn0 || (pressed_enter && selected_ == 0)) {
        open_ = false;
    } else if (clicked_btn1 || (pressed_enter && selected_ == 1)) {
        out_quit_requested = true;
    }
}

void PauseMenu::render(int fb_width, int fb_height) {
    if (!open_) return;

    resize(fb_width, fb_height);
    apply_blur(fbo_w_, fbo_h_);

    const float aspect = (fb_height > 0)
        ? (static_cast<float>(fb_width) / static_cast<float>(fb_height))
        : 1.0f;

    glViewport(0, 0, fb_width, fb_height);
    glDisable(GL_DEPTH_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    draw_quad_ndc(0.0f, 0.0f, 2.0f, 2.0f, scene_tex_, 1.0f, 1.0f, 1.0f, 1.0f, true, false);
    draw_quad_ndc(0.0f, 0.0f, 2.0f, 2.0f, 0, 0.0f, 0.0f, 0.0f, 0.35f, false, false);

    if (logo_tex_ != 0) {
        const float logo_h = 0.30f;
        const float logo_w = std::min(0.62f, (logo_h * 1.6f) / std::sqrt(aspect));
        draw_quad_ndc(-0.68f, 0.25f, logo_w, logo_h, logo_tex_, 1.0f, 1.0f, 1.0f, 1.0f, true, false);
    }

    const float btn_w = 0.42f;
    const float btn_h = 0.11f;
    const float btn_x = -0.68f;
    const float btn0_y = -0.15f;
    const float btn1_y = -0.32f;

    if (selected_ == 0) {
        draw_quad_ndc(btn_x, btn0_y, btn_w + 0.02f, btn_h + 0.02f, 0, 1.0f, 1.0f, 1.0f, 0.9f, false, false);
        draw_quad_ndc(btn_x, btn0_y, btn_w, btn_h, 0, 0.22f, 0.65f, 0.32f, 0.95f, false, false);
    } else {
        draw_quad_ndc(btn_x, btn0_y, btn_w, btn_h, 0, 0.15f, 0.15f, 0.18f, 0.85f, false, false);
    }

    if (selected_ == 1) {
        draw_quad_ndc(btn_x, btn1_y, btn_w + 0.02f, btn_h + 0.02f, 0, 1.0f, 1.0f, 1.0f, 0.9f, false, false);
        draw_quad_ndc(btn_x, btn1_y, btn_w, btn_h, 0, 0.72f, 0.22f, 0.22f, 0.95f, false, false);
    } else {
        draw_quad_ndc(btn_x, btn1_y, btn_w, btn_h, 0, 0.15f, 0.15f, 0.18f, 0.85f, false, false);
    }

    if (resume_tex_ != 0) {
        draw_quad_ndc(btn_x, btn0_y, btn_w * 0.85f, btn_h * 0.75f, resume_tex_, 1.0f, 1.0f, 1.0f, 1.0f, true, false);
    }
    if (quit_tex_ != 0) {
        draw_quad_ndc(btn_x, btn1_y, btn_w * 0.85f, btn_h * 0.75f, quit_tex_, 1.0f, 1.0f, 1.0f, 1.0f, true, false);
    }

    glDisable(GL_BLEND);
    glEnable(GL_DEPTH_TEST);
}

void PauseMenu::shutdown() {
    destroy_fbos();
    if (owns_logo_tex_ && logo_tex_ != 0) {
        glDeleteTextures(1, &logo_tex_);
        logo_tex_ = 0;
        owns_logo_tex_ = false;
    }
    if (owns_resume_tex_ && resume_tex_ != 0) {
        glDeleteTextures(1, &resume_tex_);
        resume_tex_ = 0;
        owns_resume_tex_ = false;
    }
    if (owns_quit_tex_ && quit_tex_ != 0) {
        glDeleteTextures(1, &quit_tex_);
        quit_tex_ = 0;
        owns_quit_tex_ = false;
    }
    if (quad_vbo_) { glDeleteBuffers(1, &quad_vbo_); quad_vbo_ = 0; }
    if (quad_vao_) { glDeleteVertexArrays(1, &quad_vao_); quad_vao_ = 0; }
    if (blur_shader_) { glDeleteProgram(blur_shader_); blur_shader_ = 0; }
    if (rect_shader_) { glDeleteProgram(rect_shader_); rect_shader_ = 0; }
}