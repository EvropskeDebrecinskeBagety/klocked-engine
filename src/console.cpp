#include "console.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <iostream>
#include <sstream>
#include <string>
#include "engine.h"

namespace {

// Vendor GPU memory / usage helpers
#ifndef GL_GPU_MEMORY_INFO_TOTAL_AVAILABLE_MEMORY_NVX
#define GL_GPU_MEMORY_INFO_TOTAL_AVAILABLE_MEMORY_NVX 0x9048
#endif
#ifndef GL_GPU_MEMORY_INFO_CURRENT_AVAILABLE_VIDMEM_NVX
#define GL_GPU_MEMORY_INFO_CURRENT_AVAILABLE_VIDMEM_NVX 0x9049
#endif
#ifndef GL_VBO_FREE_MEMORY_ATI
#define GL_VBO_FREE_MEMORY_ATI 0x87FB
#endif

std::string query_vram_string() {
    const char* ext_str = reinterpret_cast<const char*>(glGetString(GL_EXTENSIONS));
    std::string exts = ext_str ? ext_str : "";

    // Nvidia
    if (exts.find("GL_NVX_gpu_memory_info") != std::string::npos) {
        GLint total_kb = 0;
        GLint avail_kb = 0;
        glGetIntegerv(GL_GPU_MEMORY_INFO_TOTAL_AVAILABLE_MEMORY_NVX, &total_kb);
        glGetIntegerv(GL_GPU_MEMORY_INFO_CURRENT_AVAILABLE_VIDMEM_NVX, &avail_kb);
        if (total_kb > 0 && avail_kb >= 0) {
            const float used_mb = static_cast<float>(total_kb - avail_kb) / 1024.0f;
            const float total_mb = static_cast<float>(total_kb) / 1024.0f;
            char buf[96];
            std::snprintf(buf, sizeof(buf), "VRAM: %.0f / %.0f MB", used_mb, total_mb);
            return buf;
        }
    }

    // ATI/AMD
    if (exts.find("GL_ATI_meminfo") != std::string::npos) {
        GLint params[4] = {0, 0, 0, 0};
        glGetIntegerv(GL_VBO_FREE_MEMORY_ATI, params);
        if (params[0] > 0) {
            const float free_mb = static_cast<float>(params[0]) / 1024.0f;
            char buf[96];
            std::snprintf(buf, sizeof(buf), "VRAM Free: %.0f MB", free_mb);
            return buf;
        }
    }

    return "VRAM: N/A";
}

std::string query_gpu_usage_string() {
#ifdef __linux__
    const char* paths[] = {
        "/sys/class/drm/card0/device/gpu_busy_percent",
        "/sys/class/drm/card1/device/gpu_busy_percent",
        "/sys/class/drm/card2/device/gpu_busy_percent",
    };
    for (const char* p : paths) {
        FILE* f = std::fopen(p, "r");
        if (f) {
            int pct = -1;
            if (std::fscanf(f, "%d", &pct) == 1 && pct >= 0 && pct <= 100) {
                std::fclose(f);
                char buf[64];
                std::snprintf(buf, sizeof(buf), "GPU: %d%%", pct);
                return buf;
            }
            std::fclose(f);
        }
    }
#endif
    return "GPU: N/A";
}


const char* kRectVS = R"GLSL(
#version 330 core
layout (location = 0) in vec2 aLocalPos;
layout (location = 1) in vec2 aTexCoord;

uniform vec4 uRect;

void main() {
    vec2 pos = uRect.xy + aLocalPos * uRect.zw;
    gl_Position = vec4(pos, 0.0, 1.0);
}
)GLSL";

const char* kRectFS = R"GLSL(
#version 330 core
out vec4 FragColor;

uniform vec4 uColor;

void main() {
    FragColor = uColor;
}
)GLSL";

const char* kTextVS = R"GLSL(
#version 330 core
layout (location = 0) in vec2 aLocalPos;
layout (location = 1) in vec2 aTexCoord;

out vec2 vUv;

uniform vec4 uRect;
uniform vec4 uUvRect;

void main() {
    vec2 pos = uRect.xy + aLocalPos * uRect.zw;
    gl_Position = vec4(pos, 0.0, 1.0);
    vUv = mix(uUvRect.xy, uUvRect.zw, aTexCoord);
}
)GLSL";

const char* kTextFS = R"GLSL(
#version 330 core
in vec2 vUv;
out vec4 FragColor;

uniform sampler2D uFontTex;
uniform vec4 uColor;

void main() {
    float alpha = texture(uFontTex, vUv).a;
    if (alpha < 0.25) {
        discard;
    }
    FragColor = vec4(uColor.rgb, uColor.a * alpha);
}
)GLSL";

const unsigned char kGlyph8x8[96][8] = {
    {0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00}, // 32 ' '
    {0x18,0x18,0x18,0x18,0x18,0x00,0x18,0x00}, // 33 '!'
    {0x66,0x66,0x24,0x00,0x00,0x00,0x00,0x00}, // 34 '"'
    {0x66,0x66,0xFF,0x66,0xFF,0x66,0x66,0x00}, // 35 '#'
    {0x18,0x3E,0x60,0x3C,0x06,0x7C,0x18,0x00}, // 36 '$'
    {0x62,0x66,0x0C,0x18,0x30,0x66,0x46,0x00}, // 37 '%'
    {0x3C,0x66,0x3C,0x2A,0x66,0x62,0x3E,0x00}, // 38 '&'
    {0x18,0x18,0x30,0x00,0x00,0x00,0x00,0x00}, // 39 '\''
    {0x0C,0x18,0x30,0x30,0x30,0x18,0x0C,0x00}, // 40 '('
    {0x30,0x18,0x0C,0x0C,0x0C,0x18,0x30,0x00}, // 41 ')'
    {0x00,0x66,0x3C,0xFF,0x3C,0x66,0x00,0x00}, // 42 '*'
    {0x00,0x18,0x18,0x7E,0x18,0x18,0x00,0x00}, // 43 '+'
    {0x00,0x00,0x00,0x00,0x00,0x18,0x18,0x30}, // 44 ','
    {0x00,0x00,0x00,0x7E,0x00,0x00,0x00,0x00}, // 45 '-'
    {0x00,0x00,0x00,0x00,0x00,0x18,0x18,0x00}, // 46 '.'
    {0x02,0x06,0x0C,0x18,0x30,0x60,0x40,0x00}, // 47 '/'
    {0x3C,0x66,0x6E,0x76,0x66,0x66,0x3C,0x00}, // 48 '0'
    {0x18,0x38,0x18,0x18,0x18,0x18,0x7E,0x00}, // 49 '1'
    {0x3C,0x66,0x06,0x1C,0x30,0x60,0x7E,0x00}, // 50 '2'
    {0x3C,0x66,0x06,0x1C,0x06,0x66,0x3C,0x00}, // 51 '3'
    {0x0C,0x1C,0x3C,0x6C,0x7E,0x0C,0x0C,0x00}, // 52 '4'
    {0x7E,0x60,0x7C,0x06,0x06,0x66,0x3C,0x00}, // 53 '5'
    {0x1C,0x30,0x60,0x7C,0x66,0x66,0x3C,0x00}, // 54 '6'
    {0x7E,0x06,0x0C,0x18,0x30,0x30,0x30,0x00}, // 55 '7'
    {0x3C,0x66,0x66,0x3C,0x66,0x66,0x3C,0x00}, // 56 '8'
    {0x3C,0x66,0x66,0x3E,0x06,0x0C,0x38,0x00}, // 57 '9'
    {0x00,0x18,0x18,0x00,0x18,0x18,0x00,0x00}, // 58 ':'
    {0x00,0x18,0x18,0x00,0x18,0x18,0x30,0x00}, // 59 ';'
    {0x0C,0x18,0x30,0x60,0x30,0x18,0x0C,0x00}, // 60 '<'
    {0x00,0x00,0x7E,0x00,0x7E,0x00,0x00,0x00}, // 61 '='
    {0x30,0x18,0x0C,0x06,0x0C,0x18,0x30,0x00}, // 62 '>'
    {0x3C,0x66,0x06,0x1C,0x18,0x00,0x18,0x00}, // 63 '?'
    {0x3C,0x66,0x6E,0x6E,0x60,0x62,0x3C,0x00}, // 64 '@'
    {0x18,0x3C,0x66,0x66,0x7E,0x66,0x66,0x00}, // 65 'A'
    {0x7C,0x66,0x66,0x7C,0x66,0x66,0x7C,0x00}, // 66 'B'
    {0x3C,0x66,0x60,0x60,0x60,0x66,0x3C,0x00}, // 67 'C'
    {0x78,0x6C,0x66,0x66,0x66,0x6C,0x78,0x00}, // 68 'D'
    {0x7E,0x60,0x60,0x7C,0x60,0x60,0x7E,0x00}, // 69 'E'
    {0x7E,0x60,0x60,0x7C,0x60,0x60,0x60,0x00}, // 70 'F'
    {0x3C,0x66,0x60,0x6E,0x66,0x66,0x3E,0x00}, // 71 'G'
    {0x66,0x66,0x66,0x7E,0x66,0x66,0x66,0x00}, // 72 'H'
    {0x3C,0x18,0x18,0x18,0x18,0x18,0x3C,0x00}, // 73 'I'
    {0x1E,0x0C,0x0C,0x0C,0x6C,0x6C,0x38,0x00}, // 74 'J'
    {0x66,0x6C,0x78,0x70,0x78,0x6C,0x66,0x00}, // 75 'K'
    {0x60,0x60,0x60,0x60,0x60,0x60,0x7E,0x00}, // 76 'L'
    {0x63,0x77,0x7F,0x6B,0x63,0x63,0x63,0x00}, // 77 'M'
    {0x66,0x76,0x7E,0x7E,0x6E,0x66,0x66,0x00}, // 78 'N'
    {0x3C,0x66,0x66,0x66,0x66,0x66,0x3C,0x00}, // 79 'O'
    {0x7C,0x66,0x66,0x7C,0x60,0x60,0x60,0x00}, // 80 'P'
    {0x3C,0x66,0x66,0x66,0x6A,0x6C,0x36,0x00}, // 81 'Q'
    {0x7C,0x66,0x66,0x7C,0x6C,0x66,0x66,0x00}, // 82 'R'
    {0x3C,0x66,0x60,0x3C,0x06,0x66,0x3C,0x00}, // 83 'S'
    {0x7E,0x18,0x18,0x18,0x18,0x18,0x18,0x00}, // 84 'T'
    {0x66,0x66,0x66,0x66,0x66,0x66,0x3C,0x00}, // 85 'U'
    {0x66,0x66,0x66,0x66,0x66,0x3C,0x18,0x00}, // 86 'V'
    {0x63,0x63,0x63,0x6B,0x7F,0x77,0x63,0x00}, // 87 'W'
    {0x66,0x66,0x3C,0x18,0x3C,0x66,0x66,0x00}, // 88 'X'
    {0x66,0x66,0x66,0x3C,0x18,0x18,0x18,0x00}, // 89 'Y'
    {0x7E,0x06,0x0C,0x18,0x30,0x60,0x7E,0x00}, // 90 'Z'
    {0x3C,0x30,0x30,0x30,0x30,0x30,0x3C,0x00}, // 91 '['
    {0x40,0x60,0x30,0x18,0x0C,0x06,0x02,0x00}, // 92 '\\'
    {0x3C,0x0C,0x0C,0x0C,0x0C,0x0C,0x3C,0x00}, // 93 ']'
    {0x10,0x38,0x6C,0x00,0x00,0x00,0x00,0x00}, // 94 '^'
    {0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x7E}, // 95 '_'
    {0x18,0x18,0x0C,0x00,0x00,0x00,0x00,0x00}, // 96 '`'
    {0x00,0x00,0x3C,0x06,0x3E,0x66,0x3E,0x00}, // 97 'a'
    {0x60,0x60,0x7C,0x66,0x66,0x66,0x7C,0x00}, // 98 'b'
    {0x00,0x00,0x3C,0x66,0x60,0x66,0x3C,0x00}, // 99 'c'
    {0x06,0x06,0x3E,0x66,0x66,0x66,0x3E,0x00}, // 100 'd'
    {0x00,0x00,0x3C,0x66,0x7E,0x60,0x3C,0x00}, // 101 'e'
    {0x1C,0x36,0x30,0x7C,0x30,0x30,0x30,0x00}, // 102 'f'
    {0x00,0x00,0x3E,0x66,0x66,0x3E,0x06,0x3C}, // 103 'g'
    {0x60,0x60,0x7C,0x66,0x66,0x66,0x66,0x00}, // 104 'h'
    {0x18,0x00,0x38,0x18,0x18,0x18,0x3C,0x00}, // 105 'i'
    {0x0C,0x00,0x1C,0x0C,0x0C,0x0C,0x6C,0x38}, // 106 'j'
    {0x60,0x60,0x66,0x6C,0x78,0x6C,0x66,0x00}, // 107 'k'
    {0x38,0x18,0x18,0x18,0x18,0x18,0x3C,0x00}, // 108 'l'
    {0x00,0x00,0x66,0x7F,0x7F,0x6B,0x63,0x00}, // 109 'm'
    {0x00,0x00,0x7C,0x66,0x66,0x66,0x66,0x00}, // 110 'n'
    {0x00,0x00,0x3C,0x66,0x66,0x66,0x3C,0x00}, // 111 'o'
    {0x00,0x00,0x7C,0x66,0x66,0x7C,0x60,0x60}, // 112 'p'
    {0x00,0x00,0x3E,0x66,0x66,0x3E,0x06,0x06}, // 113 'q'
    {0x00,0x00,0x7C,0x66,0x60,0x60,0x60,0x00}, // 114 'r'
    {0x00,0x00,0x3E,0x60,0x3C,0x06,0x7C,0x00}, // 115 's'
    {0x30,0x30,0x7C,0x30,0x30,0x36,0x1C,0x00}, // 116 't'
    {0x00,0x00,0x66,0x66,0x66,0x66,0x3E,0x00}, // 117 'u'
    {0x00,0x00,0x66,0x66,0x66,0x3C,0x18,0x00}, // 118 'v'
    {0x00,0x00,0x63,0x6B,0x7F,0x7F,0x63,0x00}, // 119 'w'
    {0x00,0x00,0x66,0x3C,0x18,0x3C,0x66,0x00}, // 120 'x'
    {0x00,0x00,0x66,0x66,0x66,0x3E,0x06,0x3C}, // 121 'y'
    {0x00,0x00,0x7E,0x0C,0x18,0x30,0x7E,0x00}, // 122 'z'
    {0x0E,0x18,0x18,0x70,0x18,0x18,0x0E,0x00}, // 123 '{'
    {0x18,0x18,0x18,0x18,0x18,0x18,0x18,0x00}, // 124 '|'
    {0x70,0x18,0x18,0x0E,0x18,0x18,0x70,0x00}, // 125 '}'
    {0x76,0xDC,0x00,0x00,0x00,0x00,0x00,0x00}, // 126 '~'
    {0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00}, // 127 DEL
};

GLuint compile_shader(GLenum type, const char* src) {
    GLuint s = glCreateShader(type);
    glShaderSource(s, 1, &src, nullptr);
    glCompileShader(s);
    int ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[512];
        glGetShaderInfoLog(s, sizeof(log), nullptr, log);
        std::cerr << "Console shader error:\n" << log << "\n";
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
        std::cerr << "Console link error:\n" << log << "\n";
    }
    glDeleteShader(vs);
    glDeleteShader(fs);
    return prog;
}

std::string trim_copy(const std::string& s) {
    size_t start = 0;
    while (start < s.size() && std::isspace(static_cast<unsigned char>(s[start]))) {
        ++start;
    }
    size_t end = s.size();
    while (end > start && std::isspace(static_cast<unsigned char>(s[end - 1]))) {
        --end;
    }
    return s.substr(start, end - start);
}

} // namespace

void Console::create_font_texture() {
    const int tex_w = 96 * 8;
    const int tex_h = 8;
    std::vector<unsigned char> rgba(static_cast<size_t>(tex_w * tex_h * 4), 0);

    for (int ch = 0; ch < 96; ++ch) {
        for (int row = 0; row < 8; ++row) {
            const unsigned char bits = kGlyph8x8[ch][row];
            const int dst_y = 7 - row;
            for (int col = 0; col < 8; ++col) {
                const bool on = ((bits >> (7 - col)) & 1) != 0;
                const int dst_x = ch * 8 + col;
                const size_t idx = (static_cast<size_t>(dst_y * tex_w + dst_x)) * 4;
                rgba[idx + 0] = 255;
                rgba[idx + 1] = 255;
                rgba[idx + 2] = 255;
                rgba[idx + 3] = on ? 255 : 0;
            }
        }
    }

    glGenTextures(1, &font_tex_);
    glBindTexture(GL_TEXTURE_2D, font_tex_);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, tex_w, tex_h, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glBindTexture(GL_TEXTURE_2D, 0);
}

bool Console::init(int /*fb_width*/, int /*fb_height*/) {
    rect_shader_ = link_program(kRectVS, kRectFS);
    text_shader_ = link_program(kTextVS, kTextFS);

    const float verts[] = {
        -0.5f, -0.5f,   0.0f, 0.0f,
         0.5f, -0.5f,   1.0f, 0.0f,
         0.5f,  0.5f,   1.0f, 1.0f,

         0.5f,  0.5f,   1.0f, 1.0f,
        -0.5f,  0.5f,   0.0f, 1.0f,
        -0.5f, -0.5f,   0.0f, 0.0f,
    };

    glGenVertexArrays(1, &vao_);
    glGenBuffers(1, &vbo_);
    glBindVertexArray(vao_);
    glBindBuffer(GL_ARRAY_BUFFER, vbo_);
    glBufferData(GL_ARRAY_BUFFER, sizeof(verts), verts, GL_STATIC_DRAW);

    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), nullptr);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float),
                          reinterpret_cast<const void*>(2 * sizeof(float)));
    glEnableVertexAttribArray(1);

    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glBindVertexArray(0);

    create_font_texture();

    history_.clear();
    input_.clear();
    open_ = false;

    log("KDC initialized. Type 'help' for commands.");
    return true;
}

void Console::shutdown() {
    if (font_tex_) { glDeleteTextures(1, &font_tex_); font_tex_ = 0; }
    if (text_shader_) { glDeleteProgram(text_shader_); text_shader_ = 0; }
    if (rect_shader_) { glDeleteProgram(rect_shader_); rect_shader_ = 0; }
    if (vbo_) { glDeleteBuffers(1, &vbo_); vbo_ = 0; }
    if (vao_) { glDeleteVertexArrays(1, &vao_); vao_ = 0; }
}

void Console::toggle() {
    open_ = !open_;
    if (open_) {
        input_.clear();
    }
}

void Console::log(const std::string& line) {
    std::cout << "[Console] " << line << "\n";
    history_.push_back(line);
    if (history_.size() > 120) {
        history_.erase(history_.begin());
    }
}

void Console::clear() {
    history_.clear();
}

void Console::on_char_input(unsigned int codepoint) {
    if (!open_) return;
    if (codepoint >= 32 && codepoint < 127) {
        input_.push_back(static_cast<char>(codepoint));
    }
}

void Console::execute_command(const std::string& cmd_line,
                              glm::vec3& player_pos, glm::vec3& player_vel,
                              float& move_speed, float& gravity) {
    const std::string clean = trim_copy(cmd_line);
    if (clean.empty()) return;

    log("] " + clean);



    std::istringstream iss(clean);
    std::string cmd;
    iss >> cmd;
    for (char& ch : cmd) {
        ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    }
    // help cmd
    if (cmd == "help") {
        log("Commands: LISTED BELOW");
        log("help,");
        log("clear,");
        log("pos,");
        log("history,");
        log("quit,");
        log("tp <x> <y> <z>,");
        log("speed <val>,");
        log("gravity <val>");
        log("---------------------------");
    } else if (cmd == "clear") {
        clear();
        log("Clean as Mr. Clean's bald head.");
    } else if (cmd == "pos") {
        char buf[128];
        std::snprintf(buf, sizeof(buf), "pos: (%.2f, %.2f, %.2f)",
                      player_pos.x, player_pos.y, player_pos.z);
        log(buf);
    } else if (cmd == "history") {
        log("Command history:");
        for (const std::string& h : history_) {
            log("  " + h);
        }
    } else if (cmd == "crash") {
        clear();
        int* p = nullptr;
        *p = 42; // Intentional crash
    } else if (cmd == "quit") {
        glfwTerminate();
        return;
    } else if (cmd == "tp") {
        float x = 0.0f, y = 0.0f, z = 0.0f;
        if (iss >> x >> y >> z) {
            player_pos = glm::vec3(x, y, z);
            player_vel = glm::vec3(0.0f);
            char buf[128];
            std::snprintf(buf, sizeof(buf), "Teleported to (%.2f, %.2f, %.2f)", x, y, z);
            log(buf);
        } else {
            log("Usage: tp <x> <y> <z>");
        }
    } else if (cmd == "speed") {
        float val = 0.0f;
        if (iss >> val && val > 0.0f) {
            move_speed = val;
            char buf[96];
            std::snprintf(buf, sizeof(buf), "move_speed set to %.2f", move_speed);
            log(buf);
        } else {
            log("Usage: speed <positive_number>");
        }
    } else if (cmd == "gravity") {
        float val = 0.0f;
        if (iss >> val && val >= 0.0f) {
            gravity = val;
            char buf[96];
            std::snprintf(buf, sizeof(buf), "gravity set to %.2f", gravity);
            log(buf);
        } else {
            log("Usage: gravity <non_negative_number>");
        }
    } else if (cmd == "memrandom") { // prints a few characters
        const char* dahdjk2 = "ulijkgdfrcvhtjhujknljkbghdfrthujklzftrdegzhujknjklbghftvcrdxesthbhujkhjvfcdtrzužuijklrewštčřzýioplkůjhgfzrtřýžíijklhbughfztruýřžáiukjhnbnvgfchtzruouijklnhghfjztržuikjhugftzřrýžuikjbgfvdrtezřžtýuhujikm,njbzghtftzřruřižulijkgdfrcvhtjhujknljkbghdfrthujklzftrdegzhujknjklbghftvcrdxesthbhujkhjvfcdtrzužuijklrewštčřzýioplkůjhgfzrtřýžíijklhbughfztruýřžáiukjhnbnvgfchtzruouijklnhghfjztržuikjhugftzřrýžuikjbgfvdrtezřžtýuhujikm,njbzghtftzřruřižulijkgdfrcvhtjhujknljkbghdfrthujklzftrdegzhujknjklbghftvcrdxesthbhujkhjvfcdtrzužuijklrewštčřzýioplkůjhgfzrtřýžíijklhbughfztruýřžáiukjhnbnvgfchtzruouijklnhghfjztržuikjhugftzřrýžuikjbgfvdrtezřžtýuhujikm,njbzghtftzřruřižulijkgdfrcvhtjhujknljkbghdfrthujklzftrdegzhujknjklbghftvcrdxesthbhujkhjvfcdtrzužuijklrewštčřzýioplkůjhgfzrtřýžíijklhbughfztruýřžáiukjhnbnvgfchtzruouijklnhghfjztržuikjhugftzřrýžuikjbgfvdrtezřžtýuhujikm,njbzghtftzřruřižulijkgdfrcvhtjhujknljkbghdfrthujklzftrdegzhujknjklbghftvcrdxesthbhujkhjvfcdtrzužuijklrewštčřzýioplkůjhgfzrtřýžíijklhbughfztruýřžáiukjhnbnvgfchtzruouijklnhghfjztržuikjhugftzřrýžuikjbgfvdrtezřžtýuhujikm,njbzghtftzřruřižulijkgdfrcvhtjhujknljkbghdfrthujklzftrdegzhujknjklbghftvcrdxesthbhujkhjvfcdtrzužuijklrewštčřzýioplkůjhgfzrtřýžíijklhbughfztruýřžáiukjhnbnvgfchtzruouijklnhghfjztržuikjhugftzřrýžuikjbgfvdrtezřžtýuhujikm,njbzghtftzřruřižulijkgdfrcvhtjhujknljkbghdfrthujklzftrdegzhujknjklbghftvcrdxesthbhujkhjvfcdtrzužuijklrewštčřzýioplkůjhgfzrtřýžíijklhbughfztruýřžáiukjhnbnvgfchtzruouijklnhghfjztržuikjhugftzřrýžuikjbgfvdrtezřžtýuhujikm,njbzghtftzřruřižulijkgdfrcvhtjhujknljkbghdfrthujklzftrdegzhujknjklbghftvcrdxesthbhujkhjvfcdtrzužuijklrewštčřzýioplkůjhgfzrtřýžíijklhbughfztruýřžáiukjhnbnvgfchtzruouijklnhghfjztržuikjhugftzřrýžuikjbgfvdrtezřžtýuhujikm,njbzghtftzřruřižulijkgdfrcvhtjhujknljkbghdfrthujklzftrdegzhujknjklbghftvcrdxesthbhujkhjvfcdtrzužuijklrewštčřzýioplkůjhgfzrtřýžíijklhbughfztruýřžáiukjhnbnvgfchtzruouijklnhghfjztržuikjhugftzřrýžuikjbgfvdrtezřžtýuhujikm,njbzghtftzřruřižulijkgdfrcvhtjhujknljkbghdfrthujklzftrdegzhujknjklbghftvcrdxesthbhujkhjvfcdtrzužuijklrewštčřzýioplkůjhgfzrtřýžíijklhbughfztruýřžáiukjhnbnvgfchtzruouijklnhghfjztržuikjhugftzřrýžuikjbgfvdrtezřžtýuhujikm,njbzghtftzřruřižýuijkhgfztrřýžůiukjhbvfgtrzřýžůijukjhbgfvdrt";
        log(dahdjk2);
    } else if (cmd == "memover") {
        // allocates a lot of memory. just for fun, recommend disabling it.
        std::vector<int> v;
        while (true) {
            v.push_back(15);
            if (v.size() * sizeof(int) > 1024 * 1024 * 1024) { // 1GB
                Engine engine;
                log("Hello me is ratatuille and this program is eating 81 Gig of ram. i will now eat the program. goodbye :)");
                std::cout << (engine.error_msg1 + std::to_string(engine.c_memoryfault) + engine.error_msg2) << std::endl;
                throw engine.c_memoryfault;
            }
        }
    } else if (cmd == "errmem") {
        Engine engine;
        std::cout << (engine.error_msg1 + std::to_string(engine.c_memoryfault) + engine.error_msg2) << std::endl;
    } else {
        log("Unknown command: '" + cmd + "'. Type 'help'.");
    }
}

void Console::update(GLFWwindow* window, int /*fb_width*/, int /*fb_height*/,
                     glm::vec3& player_pos, glm::vec3& player_vel,
                     float& move_speed, float& gravity) {
    const bool toggle_down =
        (glfwGetKey(window, GLFW_KEY_F1) == GLFW_PRESS) ||
        (glfwGetKey(window, GLFW_KEY_GRAVE_ACCENT) == GLFW_PRESS);
    if (toggle_down && !toggle_was_down_) {
        toggle();
    }
    toggle_was_down_ = toggle_down;

    if (!open_) return;

    const bool back_down = glfwGetKey(window, GLFW_KEY_BACKSPACE) == GLFW_PRESS;
    if (back_down && !backspace_was_down_ && !input_.empty()) {
        input_.pop_back();
    }
    backspace_was_down_ = back_down;

    const bool enter_down =
        (glfwGetKey(window, GLFW_KEY_ENTER) == GLFW_PRESS) ||
        (glfwGetKey(window, GLFW_KEY_KP_ENTER) == GLFW_PRESS);
    if (enter_down && !enter_was_down_) {
        execute_command(input_, player_pos, player_vel, move_speed, gravity);
        input_.clear();
    }
    enter_was_down_ = enter_down;
}

void Console::draw_rect_ndc(float cx, float cy, float w, float h,
                            float r, float g, float b, float a) {
    glUseProgram(rect_shader_);
    glBindVertexArray(vao_);
    glUniform4f(glGetUniformLocation(rect_shader_, "uRect"), cx, cy, w, h);
    glUniform4f(glGetUniformLocation(rect_shader_, "uColor"), r, g, b, a);
    glDrawArrays(GL_TRIANGLES, 0, 6);
    glBindVertexArray(0);
    glUseProgram(0);
}

void Console::draw_text_ndc(const std::string& text, float left_x, float center_y,
                            float scale_h, float r, float g, float b, float a) {
    if (text.empty() || font_tex_ == 0 || text_shader_ == 0) return;

    GLint vp[4] = {0, 0, 1280, 768};
    glGetIntegerv(GL_VIEWPORT, vp);
    const float aspect = (vp[3] > 0) ? (static_cast<float>(vp[2]) / static_cast<float>(vp[3])) : (1280.0f / 768.0f);

    const float char_h = scale_h;
    const float char_w = (char_h / aspect) * 0.78f;
    const float advance = char_w * 1.05f;

    glUseProgram(text_shader_);
    glBindVertexArray(vao_);
    glUniform4f(glGetUniformLocation(text_shader_, "uColor"), r, g, b, a);
    glActiveTexture(GL_TEXTURE0);
    glUniform1i(glGetUniformLocation(text_shader_, "uFontTex"), 0);
    glBindTexture(GL_TEXTURE_2D, font_tex_);

    const GLint loc_rect = glGetUniformLocation(text_shader_, "uRect");
    const GLint loc_uv   = glGetUniformLocation(text_shader_, "uUvRect");

    for (size_t i = 0; i < text.size(); ++i) {
        int idx = static_cast<unsigned char>(text[i]) - 32;
        if (idx < 0 || idx >= 96) idx = 0;

        const float u0 = static_cast<float>(idx) / 96.0f;
        const float u1 = static_cast<float>(idx + 1) / 96.0f;
        const float cx = left_x + static_cast<float>(i) * advance + char_w * 0.5f;

        if (cx + char_w * 0.5f > 0.76f) {
            break;
        }

        glUniform4f(loc_rect, cx, center_y, char_w, char_h);
        glUniform4f(loc_uv, u0, 0.0f, u1, 1.0f);
        glDrawArrays(GL_TRIANGLES, 0, 6);
    }

    glBindTexture(GL_TEXTURE_2D, 0);
    glBindVertexArray(0);
    glUseProgram(0);
}

void Console::render(int fb_width, int fb_height) {
    if (!open_) return;

    glViewport(0, 0, fb_width, fb_height);
    glDisable(GL_DEPTH_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    const float win_cx = 0.0f;
    const float win_cy = 0.35f;
    const float win_w  = 1.56f;
    const float win_h  = 0.92f;

    const float left_edge = win_cx - win_w * 0.5f;
    const float top_edge  = win_cy + win_h * 0.5f;
    const float bot_edge  = win_cy - win_h * 0.5f;

    // frame and bg
    draw_rect_ndc(win_cx, win_cy, win_w + 0.02f, win_h + 0.02f, 0.35f, 0.38f, 0.44f, 0.92f);
    draw_rect_ndc(win_cx, win_cy, win_w, win_h, 0.08f, 0.09f, 0.11f, 0.92f);

    // title bar
    const float bar_h = 0.08f;
    const float bar_cy = top_edge - bar_h * 0.5f;
    draw_rect_ndc(win_cx, bar_cy, win_w, bar_h, 0.16f, 0.18f, 0.22f, 0.96f);
    draw_text_ndc("CONSOLE", left_edge + 0.03f, bar_cy, 0.042f, 0.92f, 0.95f, 1.0f, 1.0f);

    // line input
    const float input_h = 0.085f;
    const float input_cy = bot_edge + input_h * 0.5f + 0.015f;
    const float input_box_w = win_w - 0.22f;
    const float input_box_cx = left_edge + 0.02f + input_box_w * 0.5f;

    draw_rect_ndc(input_box_cx, input_cy, input_box_w, input_h, 0.04f, 0.05f, 0.06f, 0.96f);
    draw_rect_ndc(win_cx + win_w * 0.5f - 0.095f, input_cy, 0.15f, input_h, 0.24f, 0.45f, 0.72f, 0.96f);
    draw_text_ndc("RUN", input_box_cx + input_box_w * 0.5f - 0.045f, input_cy, 0.036f, 1.0f, 1.0f, 1.0f, 1.0f);

    // history
    const float line_h = 0.044f;
    const float text_scale = 0.034f;
    const float first_line_y = input_cy + input_h * 0.5f + 0.045f;
    const float max_log_y = bar_cy - bar_h * 0.5f - 0.03f;
    const int max_visible_lines = std::max(1, static_cast<int>((max_log_y - first_line_y) / line_h) + 1);

    const int total_lines = static_cast<int>(history_.size());
    const int start_idx = std::max(0, total_lines - max_visible_lines);
    int row = 0;
    for (int i = total_lines - 1; i >= start_idx; --i) {
        const float y = first_line_y + static_cast<float>(row) * line_h;
        if (y > max_log_y) break;
        draw_text_ndc(history_[static_cast<size_t>(i)], left_edge + 0.035f, y,
                      text_scale, 0.85f, 0.88f, 0.92f, 1.0f);
        ++row;
    }

    // typed command and cursor
    const std::string prompt_line = "> " + input_;
    const float text_left_x = input_box_cx - input_box_w * 0.5f + 0.02f;
    draw_text_ndc(prompt_line, text_left_x, input_cy, 0.038f, 0.95f, 0.98f, 1.0f, 1.0f);

    const float char_w = 0.038f * 0.62f;
    const float cursor_x = std::min(
        input_box_cx + input_box_w * 0.5f - 0.02f,
        text_left_x + static_cast<float>(prompt_line.size()) * char_w + 0.008f
    );
    draw_rect_ndc(cursor_x, input_cy, 0.010f, input_h * 0.52f, 0.85f, 0.90f, 1.0f, 0.95f);

    glDisable(GL_BLEND);
    glEnable(GL_DEPTH_TEST);
}

void Console::render_debug_hud(int fb_width, int fb_height,
                               float fps, float frame_ms,
                               const glm::vec3& player_pos) {
    if (fb_width <= 0 || fb_height <= 0) return;

    glViewport(0, 0, fb_width, fb_height);
    glDisable(GL_DEPTH_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    const float box_left = -0.97f;
    const float box_top  = 0.96f;
    const float box_w    = 0.78f;
    const float box_h    = 0.25f;
    const float box_cx   = box_left + box_w * 0.5f;
    const float box_cy   = box_top - box_h * 0.5f;

    draw_rect_ndc(box_cx, box_cy, box_w + 0.01f, box_h + 0.01f, 0.30f, 0.34f, 0.40f, 0.85f);
    draw_rect_ndc(box_cx, box_cy, box_w, box_h, 0.05f, 0.06f, 0.08f, 0.88f);

    char line_fps[96];
    std::snprintf(line_fps, sizeof(line_fps), "FPS: %.1f (%.1f ms)", fps, frame_ms);

    char line_pos[128];
    std::snprintf(line_pos, sizeof(line_pos), "POS: %.2f, %.2f, %.2f",
                  player_pos.x, player_pos.y, player_pos.z);

    const std::string line_vram = query_vram_string();
    const std::string line_gpu  = query_gpu_usage_string();

    const float scale = 0.030f;
    const float step_y = 0.054f;
    const float start_y = box_top - 0.042f;
    const float text_x = box_left + 0.025f;

    draw_text_ndc(line_fps,   text_x, start_y - step_y * 0.0f, scale, 0.35f, 0.95f, 0.55f, 1.0f);
    draw_text_ndc(line_pos,   text_x, start_y - step_y * 1.0f, scale, 0.88f, 0.92f, 0.98f, 1.0f);
    draw_text_ndc(line_vram,  text_x, start_y - step_y * 2.0f, scale, 0.95f, 0.82f, 0.35f, 1.0f);
    draw_text_ndc(line_gpu,   text_x, start_y - step_y * 3.0f, scale, 0.45f, 0.80f, 1.0f, 1.0f);

    glDisable(GL_BLEND);
    glEnable(GL_DEPTH_TEST);
}