#include "intro.h"

#include <algorithm>
#include <iostream>

#include <stb_image.h>
#include <cmath>

namespace {

const char* kIntroVertexShader = R"(
#version 330 core
layout (location = 0) in vec2 aLocalPos;
layout (location = 1) in vec2 aTexCoord;

out vec2 vTexCoord;

uniform vec4 uRect; // x, y (stred v NDC), w, h (sirka, vyska v NDC)

void main() {
    vTexCoord = aTexCoord;
    vec2 pos = uRect.xy + aLocalPos * uRect.zw;
    gl_Position = vec4(pos, 0.0, 1.0);
}
)";

const char* kIntroFragmentShader = R"(
#version 330 core
in vec2 vTexCoord;
out vec4 FragColor;

uniform sampler2D uTexture;
uniform float uAlpha;

void main() {
    vec4 tex_color = texture(uTexture, vTexCoord);
    FragColor = vec4(tex_color.rgb, tex_color.a * uAlpha);
}
)";

float smooth_step01(float edge0, float edge1, float x) {
    if (edge1 <= edge0) {
        return x >= edge1 ? 1.0f : 0.0f;
    }
    const float t = std::clamp((x - edge0) / (edge1 - edge0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

GLuint compile_intro_shader(GLenum type, const char* src) {
    GLuint shader = glCreateShader(type);
    glShaderSource(shader, 1, &src, nullptr);
    glCompileShader(shader);

    int success = 0;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &success);
    if (!success) {
        char log[512];
        glGetShaderInfoLog(shader, sizeof(log), nullptr, log);
        std::cerr << "Intro shader error:\n" << log << "\n";
    }
    return shader;
}

GLuint load_intro_texture(const char* path, GLuint fallback_tex, bool& out_owns_texture) {
    out_owns_texture = false;
    stbi_set_flip_vertically_on_load(true);

    int w = 0, h = 0, channels = 0;
    unsigned char* data = stbi_load(path, &w, &h, &channels, 0);
    if (!data) {
        std::cerr << "Intro texture missing: " << path << " -> using fallback\n";
        return fallback_tex;
    }

    GLenum fmt = GL_RGBA;
    if (channels == 1) fmt = GL_RED;
    else if (channels == 3) fmt = GL_RGB;
    else if (channels == 4) fmt = GL_RGBA;

    GLuint tex = 0;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, static_cast<GLint>(fmt), w, h, 0, fmt, GL_UNSIGNED_BYTE, data);
    glGenerateMipmap(GL_TEXTURE_2D);

    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

    stbi_image_free(data);
    glBindTexture(GL_TEXTURE_2D, 0);

    out_owns_texture = true;
    return tex;
}

} // namespace

bool Intro::init(const char* company_logo_path, const char* bottom_logo_path, GLuint fallback_tex) {
    GLuint vs = compile_intro_shader(GL_VERTEX_SHADER, kIntroVertexShader);
    GLuint fs = compile_intro_shader(GL_FRAGMENT_SHADER, kIntroFragmentShader);

    shader_program = glCreateProgram();
    glAttachShader(shader_program, vs);
    glAttachShader(shader_program, fs);
    glLinkProgram(shader_program);

    int linked = 0;
    glGetProgramiv(shader_program, GL_LINK_STATUS, &linked);
    if (!linked) {
        char log[512];
        glGetProgramInfoLog(shader_program, sizeof(log), nullptr, log);
        std::cerr << "Intro program link error:\n" << log << "\n";
    }

    glDeleteShader(vs);
    glDeleteShader(fs);

    loc_pos_size = glGetUniformLocation(shader_program, "uRect");
    loc_alpha = glGetUniformLocation(shader_program, "uAlpha");
    loc_tex = glGetUniformLocation(shader_program, "uTexture");


    const float quad_verts[] = {
        -0.5f, -0.5f,   0.0f, 0.0f,
         0.5f, -0.5f,   1.0f, 0.0f,
         0.5f,  0.5f,   1.0f, 1.0f,

         0.5f,  0.5f,   1.0f, 1.0f,
        -0.5f,  0.5f,   0.0f, 1.0f,
        -0.5f, -0.5f,   0.0f, 0.0f,
    };

    glGenVertexArrays(1, &quad_vao);
    glGenBuffers(1, &quad_vbo);

    glBindVertexArray(quad_vao);
    glBindBuffer(GL_ARRAY_BUFFER, quad_vbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof(quad_verts), quad_verts, GL_STATIC_DRAW);

    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), nullptr);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(
        1, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float),
        reinterpret_cast<const void*>(2 * sizeof(float))
    );
    glEnableVertexAttribArray(1);

    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glBindVertexArray(0);

    company_tex = load_intro_texture(company_logo_path, fallback_tex, owns_company_tex);
    bottom_tex = load_intro_texture(bottom_logo_path, fallback_tex, owns_bottom_tex);

    elapsed = 0.0f;
    active = true;
    return true;
}

void Intro::skip() {
    active = false;
}

void Intro::update(GLFWwindow* window, float dt) {
    if (!active) {
        return;
    }

    elapsed += dt;

    if (glfwGetKey(window, GLFW_KEY_SPACE) == GLFW_PRESS ||
        glfwGetKey(window, GLFW_KEY_ENTER) == GLFW_PRESS ||
        glfwGetMouseButton(window, GLFW_MOUSE_BUTTON_LEFT) == GLFW_PRESS) {
        active = false;
        return;
    }

    if (elapsed >= total_duration) {
        active = false;
    }
}
void Intro::render(int fb_width, int fb_height, const float bg_color[3]) const {
    if (!active) {
        return;
    }

    const float aspect = (fb_height > 0)
        ? (static_cast<float>(fb_width) / static_cast<float>(fb_height))
        : 1.0f;

    glDisable(GL_DEPTH_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    glClearColor(bg_color[0], bg_color[1], bg_color[2], 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);

    glUseProgram(shader_program);
    glUniform1i(loc_tex, 0);
    glActiveTexture(GL_TEXTURE0);
    glBindVertexArray(quad_vao);

    // dev logo
    const float company_alpha = smooth_step01(company_fade_start, company_fade_end, elapsed);
    if (company_alpha > 0.001f && company_tex != 0) {
        const float logo_h = 0.55f;               // height
        const float logo_w = logo_h / aspect;     // width
        glUniform4f(loc_pos_size, 0.0f, 0.08f, logo_w, logo_h);
        glUniform1f(loc_alpha, company_alpha);
        glBindTexture(GL_TEXTURE_2D, company_tex);
        glDrawArrays(GL_TRIANGLES, 0, 6);
    }

    // engine logo
    const float bottom_alpha = smooth_step01(bottom_fade_start, bottom_fade_end, elapsed);
    if (bottom_alpha > 0.001f && bottom_tex != 0) {
        const float sub_h = 0.38f;
        const float logo_ratio = 640.0f / 480.0f;
        const float aspect_scale = std::sqrt(aspect);
        const float sub_w = (sub_h * logo_ratio) / aspect_scale;
        glUniform4f(loc_pos_size, 0.0f, -0.68f, sub_w, sub_h);
        glUniform1f(loc_alpha, bottom_alpha);
        glBindTexture(GL_TEXTURE_2D, bottom_tex);
        glDrawArrays(GL_TRIANGLES, 0, 6);
    }

    glBindVertexArray(0);
    glUseProgram(0);
    glDisable(GL_BLEND);
    glEnable(GL_DEPTH_TEST);
}

void Intro::shutdown() {
    if (owns_company_tex && company_tex != 0) {
        glDeleteTextures(1, &company_tex);
        company_tex = 0;
        owns_company_tex = false;
    }
    if (owns_bottom_tex && bottom_tex != 0) {
        glDeleteTextures(1, &bottom_tex);
        bottom_tex = 0;
        owns_bottom_tex = false;
    }
    if (quad_vbo != 0) {
        glDeleteBuffers(1, &quad_vbo);
        quad_vbo = 0;
    }
    if (quad_vao != 0) {
        glDeleteVertexArrays(1, &quad_vao);
        quad_vao = 0;
    }
    if (shader_program != 0) {
        glDeleteProgram(shader_program);
        shader_program = 0;
    }
}