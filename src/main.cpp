//links: (somewhere around those lines, may not be accurate)
// 410: Main

#include <algorithm>
#include <chrono>
#include <cmath>
#include <iostream>

#include <glad/glad.h>
#include <GLFW/glfw3.h>

#include "console.h"
#include "intro.h"
#include "pause_menu.h"

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>
#include "engine.h"

#include <fstream>
#include <stdexcept>
#include <string>
#include <unistd.h>

static Console* g_console = nullptr;

static const char* kVertexShaderSrc = R"(
#version 330 core
layout (location = 0) in vec3 aPos;
layout (location = 1) in vec2 aTexCoord;

out vec2 vTexCoord;

uniform mat4 uModel;
uniform mat4 uView;
uniform mat4 uProjection;
uniform vec2 uTexScale;

void main() {
    vTexCoord = aTexCoord * uTexScale;
    gl_Position = uProjection * uView * uModel * vec4(aPos, 1.0);
}
)";

static const char* kFragmentShaderSrc = R"(
#version 330 core
in vec2 vTexCoord;
out vec4 FragColor;

uniform sampler2D uTexture;

void main() {
    FragColor = texture(uTexture, vTexCoord);
}
)";

struct CameraState {
    glm::vec3 pos{0.0f, 1.5f, 0.0f};
    glm::vec3 vel{0.0f, 0.0f, 0.0f};
    float yaw = -90.0f;
    float pitch = 0.0f;
    bool grounded = false;

    double last_mouse_x = 0.0;
    double last_mouse_y = 0.0;
    bool first_mouse = true;

    glm::vec3 front() const {
        const float r_yaw = glm::radians(yaw);
        const float r_pitch = glm::radians(pitch);
        glm::vec3 dir;
        dir.x = std::cos(r_yaw) * std::cos(r_pitch);
        dir.y = std::sin(r_pitch);
        dir.z = std::sin(r_yaw) * std::cos(r_pitch);
        return glm::normalize(dir);
    }

    glm::vec3 flat_front() const {
        const float r_yaw = glm::radians(yaw);
        return glm::normalize(glm::vec3(std::cos(r_yaw), 0.0f, std::sin(r_yaw)));
    }
};

static void framebuffer_size_callback(GLFWwindow* /*window*/, int width, int height) {
    if (width <= 0 || height <= 0) {
        return;
    }
    glViewport(0, 0, width, height);
}

static void mouse_callback(GLFWwindow* window, double xpos, double ypos) {
    if (glfwGetInputMode(window, GLFW_CURSOR) != GLFW_CURSOR_DISABLED) {
        return;
    }

    auto* cam = static_cast<CameraState*>(glfwGetWindowUserPointer(window));
    if (!cam) {
        return;
    }

    if (cam->first_mouse) {
        cam->last_mouse_x = xpos;
        cam->last_mouse_y = ypos;
        cam->first_mouse = false;
        return;
    }

    const float sensitivity = 0.12f;
    const float dx = static_cast<float>(xpos - cam->last_mouse_x) * sensitivity;
    const float dy = static_cast<float>(cam->last_mouse_y - ypos) * sensitivity;
    cam->last_mouse_x = xpos;
    cam->last_mouse_y = ypos;

    cam->yaw += dx;
    cam->pitch = std::clamp(cam->pitch + dy, -89.0f, 89.0f);
}
// dont fix compiler warning
static void key_callback(GLFWwindow* window, int key, int scancode, int action, int /*mods*/) {
    if (action != GLFW_PRESS) {
        return;
    }

    if (key == GLFW_KEY_GRAVE_ACCENT || key == GLFW_KEY_F1 || key == GLFW_KEY_F2) {
        if (g_console) {
            g_console->toggle();
        }
        return;
    }

    if (key == GLFW_KEY_ESCAPE) {
        if (g_console && g_console->is_open()) {
            g_console->toggle();
        } else {
            glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
        }
    }
    if (key == GLFW_KEY_P) { // egg
        std::cout << "haista vittu c++";
    }
}
static void char_callback(GLFWwindow* /*window*/, unsigned int codepoint) {
    if (g_console) {
        g_console->on_char_input(codepoint);
    }
}

static void mouse_button_callback(GLFWwindow* window, int button, int action, int /*mods*/) {
    if (button == GLFW_MOUSE_BUTTON_LEFT && action == GLFW_PRESS) {
        if (g_console && g_console->is_open()) {
            return;
        }
        if (glfwGetInputMode(window, GLFW_CURSOR) != GLFW_CURSOR_DISABLED) {
            auto* cam = static_cast<CameraState*>(glfwGetWindowUserPointer(window));
            if (cam) {
                cam->first_mouse = true;
            }
            glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);
        }
    }
}

static GLuint compile_shader(GLenum type, const char* src) {
    GLuint shader = glCreateShader(type);
    glShaderSource(shader, 1, &src, nullptr);
    glCompileShader(shader);

    int success = 0;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &success);
    if (!success) {
        char info_log[512];
        glGetShaderInfoLog(shader, sizeof(info_log), nullptr, info_log);
        std::cerr << "Shader compilation error:\n" << info_log << "\n";
    }
    return shader;
}

static GLuint create_shader_program(const char* vs_src, const char* fs_src) {
    GLuint vs = compile_shader(GL_VERTEX_SHADER, vs_src);
    GLuint fs = compile_shader(GL_FRAGMENT_SHADER, fs_src);

    GLuint program = glCreateProgram();
    glAttachShader(program, vs);
    glAttachShader(program, fs);
    glLinkProgram(program);

    int success = 0;
    glGetProgramiv(program, GL_LINK_STATUS, &success);
    if (!success) {
        char info_log[512];
        glGetProgramInfoLog(program, sizeof(info_log), nullptr, info_log);
        std::cerr << "Shader program link error:\n" << info_log << "\n";
    }

    glDeleteShader(vs);
    glDeleteShader(fs);
    return program;
}

static GLuint load_texture_2d(const char* path) {
    stbi_set_flip_vertically_on_load(true);

    int width = 0;
    int height = 0;
    int channels = 0;
    unsigned char* data = stbi_load(path, &width, &height, &channels, 0);
    if (!data) {
        std::cerr << "Failed to load texture: " << path << "\n";
        return 0;
    }

    GLenum format = GL_RGB;
    if (channels == 1) {
        format = GL_RED;
    } else if (channels == 3) {
        format = GL_RGB;
    } else if (channels == 4) {
        format = GL_RGBA;
    }

    GLuint texture = 0;
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_2D, texture);

    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(
        GL_TEXTURE_2D,
        0,
        static_cast<GLint>(format),
        width,
        height,
        0,
        format,
        GL_UNSIGNED_BYTE,
        data
    );
    glGenerateMipmap(GL_TEXTURE_2D);

    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

    stbi_image_free(data);
    glBindTexture(GL_TEXTURE_2D, 0);
    return texture;
}

static void reset_player(CameraState& cam, const glm::vec3& spawn_pos) {
    cam.pos = spawn_pos;
    cam.vel = glm::vec3(0.0f);
    cam.yaw = -90.0f;
    cam.pitch = 0.0f;
    cam.grounded = false;
    cam.first_mouse = true;
}

static GLuint create_fallback_checker_texture() {
    const unsigned char pixels[] = {
        255, 0, 255, 255,   0, 0, 0, 255,
        0, 0, 0, 255,       255, 0, 255, 255,
    };

    GLuint texture = 0;
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_2D, texture);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 2, 2, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glBindTexture(GL_TEXTURE_2D, 0);
    return texture;
}

static GLuint load_texture_2d(const char* path, GLuint fallback_tex) {
    stbi_set_flip_vertically_on_load(true);

    int width = 0;
    int height = 0;
    int channels = 0;
    unsigned char* data = stbi_load(path, &width, &height, &channels, 0);
    if (!data) {
        std::cerr << "Failed to load texture: " << path << " -> using MISSINGTEXTURE\n";
        return fallback_tex;
    }

    GLenum format = GL_RGB;
    if (channels == 1) {
        format = GL_RED;
    } else if (channels == 3) {
        format = GL_RGB;
    } else if (channels == 4) {
        format = GL_RGBA;
    }

    GLuint texture = 0;
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_2D, texture);

    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(
        GL_TEXTURE_2D,
        0,
        static_cast<GLint>(format),
        width,
        height,
        0,
        format,
        GL_UNSIGNED_BYTE,
        data
    );
    glGenerateMipmap(GL_TEXTURE_2D);

    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

    stbi_image_free(data);
    glBindTexture(GL_TEXTURE_2D, 0);
    return texture;
}

static void resolve_box_collision(
    CameraState& cam,
    float eye_height,
    const glm::vec3& box_pos,
    const glm::vec3& box_scale
) {
    const float player_radius = 0.35f;
    const float player_height = 1.8f;

    const glm::vec3 half = box_scale * 0.5f;
    const float min_x = box_pos.x - half.x;
    const float max_x = box_pos.x + half.x;
    const float min_y = box_pos.y - half.y;
    const float max_y = box_pos.y + half.y;
    const float min_z = box_pos.z - half.z;
    const float max_z = box_pos.z + half.z;

    float feet_y = cam.pos.y - eye_height;
    float head_y = feet_y + player_height;

    const bool overlap_xz =
        (cam.pos.x + player_radius > min_x && cam.pos.x - player_radius < max_x) &&
        (cam.pos.z + player_radius > min_z && cam.pos.z - player_radius < max_z);

    if (!overlap_xz) {
        return;
    }

    if (cam.vel.y <= 0.0f && feet_y <= max_y && feet_y >= max_y - 0.5f && head_y > max_y) {
        cam.pos.y = max_y + eye_height;
        cam.vel.y = 0.0f;
        cam.grounded = true;
        return;
    }

    if (head_y <= min_y || feet_y >= max_y) {
        return;
    }

    const float closest_x = std::clamp(cam.pos.x, min_x, max_x);
    const float closest_z = std::clamp(cam.pos.z, min_z, max_z);
    const float dx = cam.pos.x - closest_x;
    const float dz = cam.pos.z - closest_z;
    const float dist_sq = dx * dx + dz * dz;

    if (dist_sq < player_radius * player_radius) {
        const float dist = std::sqrt(dist_sq);
        if (dist > 0.0001f) {
            const float overlap = player_radius - dist;
            cam.pos.x += (dx / dist) * overlap;
            cam.pos.z += (dz / dist) * overlap;
        } else {
            const float pen_left   = std::abs((cam.pos.x + player_radius) - min_x);
            const float pen_right  = std::abs(max_x - (cam.pos.x - player_radius));
            const float pen_back   = std::abs((cam.pos.z + player_radius) - min_z);
            const float pen_front  = std::abs(max_z - (cam.pos.z - player_radius));

            float min_pen = pen_left;
            int axis = 0; // 0: -X, 1: +X, 2: -Z, 3: +Z
            if (pen_right < min_pen) { min_pen = pen_right; axis = 1; }
            if (pen_back  < min_pen) { min_pen = pen_back;  axis = 2; }
            if (pen_front < min_pen) { min_pen = pen_front; axis = 3; }

            if (axis == 0) cam.pos.x = min_x - player_radius;
            else if (axis == 1) cam.pos.x = max_x + player_radius;
            else if (axis == 2) cam.pos.z = min_z - player_radius;
            else cam.pos.z = max_z + player_radius;
        }
    }
}

int main(int argc, char** argv) {
    Engine engine;
    if (engine.check_req) {
        long pages = sysconf(_SC_PHYS_PAGES);
        long page_size = sysconf(_SC_PAGESIZE);
        long ram_mb = (pages * page_size) / (1024L * 1024L);

        if (ram_mb < engine.req_ram) {
            std::cout << engine.ram_error_msg << "\n";
            throw 5;
        }
    }
    std::cout << "Powered by Klocked Engine " << engine.eg_branch << "_" << engine.build[0] << "." << engine.build[1] << "_" << engine.build_type << "\n";
    std::cout << "BUILD_DATE-" << engine.build_date[0] << "" << engine.build_date[1] << "" << engine.build_date[2] << "\n";
    if (!glfwInit()) {
        std::cerr << "Failed to initialize GLFW\n";
        return -1;
    }

    bool debug_hud = false;
    bool start_console_open = false;

    // switches
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "-debug") {
            debug_hud = true;
        } else if (arg == "-console") {
            start_console_open = true;
        } else if (arg == "-insecure") {
            std::cout << "Insecure mode has been enabled\n";
        }
    }

    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);

    // window creation                    RESOLUTION     TITLE          fullscreen, if nullptr, windowed
    GLFWwindow* window = glfwCreateWindow(1920, 1080, "default window", glfwGetPrimaryMonitor(), nullptr);
    if (!window) { // if failed
        std::cerr << "Failed to create GLFW window\n";
        glfwTerminate();
        return -1;
    }

    CameraState cam;
    const glm::vec3 spawn_pos(0.0f, 1.5f, 0.0f);
    reset_player(cam, spawn_pos);

    glfwMakeContextCurrent(window);
    glfwSetWindowUserPointer(window, &cam);
    glfwSetFramebufferSizeCallback(window, framebuffer_size_callback);
    glfwSetCursorPosCallback(window, mouse_callback);
    glfwSetKeyCallback(window, key_callback);
    glfwSetCharCallback(window, char_callback);
    glfwSetMouseButtonCallback(window, mouse_button_callback);
    glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);

    if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress)) {
        std::cerr << "Failed to initialize GLAD\n";
        glfwDestroyWindow(window);
        glfwTerminate();
        return -1;
    }

    glEnable(GL_DEPTH_TEST);

    // x, y, z, u, v - no need to modify
    const float vertices[] = {
        // BACK (-Z)
        -0.5f, -0.5f, -0.5f,  0.0f, 0.0f,
         0.5f, -0.5f, -0.5f,  1.0f, 0.0f,
         0.5f,  0.5f, -0.5f,  1.0f, 1.0f,
         0.5f,  0.5f, -0.5f,  1.0f, 1.0f,
        -0.5f,  0.5f, -0.5f,  0.0f, 1.0f,
        -0.5f, -0.5f, -0.5f,  0.0f, 0.0f,

        // FRONT (+Z)
        -0.5f, -0.5f,  0.5f,  0.0f, 0.0f,
         0.5f, -0.5f,  0.5f,  1.0f, 0.0f,
         0.5f,  0.5f,  0.5f,  1.0f, 1.0f,
         0.5f,  0.5f,  0.5f,  1.0f, 1.0f,
        -0.5f,  0.5f,  0.5f,  0.0f, 1.0f,
        -0.5f, -0.5f,  0.5f,  0.0f, 0.0f,

        // LEFT (-X)
        -0.5f,  0.5f,  0.5f,  1.0f, 1.0f,
        -0.5f,  0.5f, -0.5f,  0.0f, 1.0f,
        -0.5f, -0.5f, -0.5f,  0.0f, 0.0f,
        -0.5f, -0.5f, -0.5f,  0.0f, 0.0f,
        -0.5f, -0.5f,  0.5f,  1.0f, 0.0f,
        -0.5f,  0.5f,  0.5f,  1.0f, 1.0f,

        // RIGHT (+X)
         0.5f,  0.5f,  0.5f,  0.0f, 1.0f,
         0.5f,  0.5f, -0.5f,  1.0f, 1.0f,
         0.5f, -0.5f, -0.5f,  1.0f, 0.0f,
         0.5f, -0.5f, -0.5f,  1.0f, 0.0f,
         0.5f, -0.5f,  0.5f,  0.0f, 0.0f,
         0.5f,  0.5f,  0.5f,  0.0f, 1.0f,

        // DOWN (-Y)
        -0.5f, -0.5f, -0.5f,  0.0f, 1.0f,
         0.5f, -0.5f, -0.5f,  1.0f, 1.0f,
         0.5f, -0.5f,  0.5f,  1.0f, 0.0f,
         0.5f, -0.5f,  0.5f,  1.0f, 0.0f,
        -0.5f, -0.5f,  0.5f,  0.0f, 0.0f,
        -0.5f, -0.5f, -0.5f,  0.0f, 1.0f,

        // UP (+Y)
        -0.5f,  0.5f, -0.5f,  0.0f, 1.0f,
         0.5f,  0.5f, -0.5f,  1.0f, 1.0f,
         0.5f,  0.5f,  0.5f,  1.0f, 0.0f,
         0.5f,  0.5f,  0.5f,  1.0f, 0.0f,
        -0.5f,  0.5f,  0.5f,  0.0f, 0.0f,
        -0.5f,  0.5f, -0.5f,  0.0f, 1.0f,
    };

    GLuint vao = 0, vbo = 0;
    glGenVertexArrays(1, &vao);
    glGenBuffers(1, &vbo);

    glBindVertexArray(vao);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof(vertices), vertices, GL_STATIC_DRAW);

    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 5 * sizeof(float), nullptr);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(
        1, 2, GL_FLOAT, GL_FALSE, 5 * sizeof(float),
        reinterpret_cast<const void*>(3 * sizeof(float))
    );
    glEnableVertexAttribArray(1);

    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glBindVertexArray(0);

    const GLuint program = create_shader_program(kVertexShaderSrc, kFragmentShaderSrc);
    const GLint loc_model = glGetUniformLocation(program, "uModel");
    const GLint loc_view = glGetUniformLocation(program, "uView");
    const GLint loc_proj = glGetUniformLocation(program, "uProjection");
    const GLint loc_tex_scale = glGetUniformLocation(program, "uTexScale");
    const GLint loc_tex = glGetUniformLocation(program, "uTexture");

    // loads missing texture, used if a texture fails to load
    GLuint MISSINGTEXTURE = load_texture_2d("resources/textures/missing.png", 0);
    if (MISSINGTEXTURE == 0) {
        MISSINGTEXTURE = create_fallback_checker_texture();
    }
    // test texture load, its just the missing.png texture.
    const GLuint test_tex = load_texture_2d("resources/textures/missing.png");
    if (test_tex == 0) {
        return MISSINGTEXTURE;
    }

    const GLuint concrete_wall_tex = load_texture_2d("resources/textures/wall_c.jpg");
    if (concrete_wall_tex == 0) {
        return MISSINGTEXTURE;
    }

    int init_w = 0, init_h = 0;
    glfwGetFramebufferSize(window, &init_w, &init_h);

    Intro intro;
    intro.init(
        "resources/textures/company/company_logo.png",
        "keg/textures/engine_powered.png",
        MISSINGTEXTURE
    );

    PauseMenu pause_menu;
    pause_menu.init(
        "resources/textures/company/game_logo.png",
        "resources/ui/resume.png",
        "resources/ui/quit.png",
        MISSINGTEXTURE,
        init_w,
        init_h
    );

    Console console;
    console.init(init_w, init_h);
    g_console = &console;
    if (start_console_open) {
        console.toggle();
    }

    const glm::vec3 platform_pos(0.0f, -0.5f, -3.0f);
    const glm::vec3 platform2_pos(7.0f, -0.5f, -3.0f);
    const glm::vec3 platform_scale(7.0f, 1.0f, 25.0f);
    const float platform_top_y = platform_pos.y + platform_scale.y * 0.5f;

    const glm::vec3 goal_pos(0.0f, 1.0f, -10.0f);
    const glm::vec3 goal_scale(1.2f, 1.2f, 1.2f);
    const glm::vec3 testblock_pos(0.0f, 0.5f, 3.0f);

    const float eye_height = 1.5f;
    float move_speed = 5.0f;
    float gravity = 18.0f;
    const float jump_speed = 6.5f;

    float goal_spin = 2.0f;
    int runs = -1;

    using clock = std::chrono::steady_clock;
    auto last_time = clock::now();
    int fb_w = 0;
    int fb_h = 0;

    while (!glfwWindowShouldClose(window)) {
        const auto now = clock::now();
        const float dt = std::min(std::chrono::duration<float>(now - last_time).count(), 0.05f);
        last_time = now;

        glfwGetFramebufferSize(window, &fb_w, &fb_h);

        if (!intro.is_done()) {
            const float intro_bg[3] = {0.06f, 0.06f, 0.08f};
            intro.update(window, dt);
            intro.render(fb_w, fb_h, intro_bg);
            glfwSwapBuffers(window);
            glfwPollEvents();
            continue;
        }

        console.update(window, fb_w, fb_h, cam.pos, cam.vel, move_speed, gravity);

        bool quit_requested = false;
        if (!console.is_open()) {
            pause_menu.update(window, fb_w, fb_h, quit_requested);
            if (quit_requested) {
                glfwSetWindowShouldClose(window, GLFW_TRUE);
            }
        }

        if (pause_menu.is_open() || console.is_open()) {
            glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
        }

        if (!pause_menu.is_open() && !console.is_open()) {
            glm::vec3 wish_dir(0.0f);
            const glm::vec3 forward = cam.flat_front();
            const glm::vec3 right = glm::normalize(glm::cross(forward, glm::vec3(0.0f, 1.0f, 0.0f)));

            if (glfwGetKey(window, GLFW_KEY_W) == GLFW_PRESS) wish_dir += forward;
            if (glfwGetKey(window, GLFW_KEY_S) == GLFW_PRESS) wish_dir -= forward;
            if (glfwGetKey(window, GLFW_KEY_D) == GLFW_PRESS) wish_dir += right;
            if (glfwGetKey(window, GLFW_KEY_A) == GLFW_PRESS) wish_dir -= right;

            if (glm::length(wish_dir) > 0.0001f) {
                wish_dir = glm::normalize(wish_dir);
            }

            cam.pos.x += wish_dir.x * move_speed * dt;
            cam.pos.z += wish_dir.z * move_speed * dt;

            if (glfwGetKey(window, GLFW_KEY_SPACE) == GLFW_PRESS && cam.grounded) {
                cam.vel.y = jump_speed;
                cam.grounded = false;
            }

            cam.vel.y -= gravity * dt;
            cam.pos.y += cam.vel.y * dt;

            const float min_x = platform_pos.x - platform_scale.x * 0.5f;
            const float max_x = platform_pos.x + platform_scale.x * 0.5f;
            const float min_z = platform_pos.z - platform_scale.z * 0.5f;
            const float max_z = platform_pos.z + platform_scale.z * 0.5f;

            const bool over_platform =
                (cam.pos.x >= min_x && cam.pos.x <= max_x) &&
                (cam.pos.z >= min_z && cam.pos.z <= max_z);

            const float feet_y = cam.pos.y - eye_height;
            if (over_platform && cam.vel.y <= 0.0f && feet_y <= platform_top_y && feet_y >= platform_top_y - 0.5f) {
                cam.pos.y = platform_top_y + eye_height;
                cam.vel.y = 0.0f;
                cam.grounded = true;
            } else {
                cam.grounded = false;
            }

            resolve_box_collision(cam, eye_height, testblock_pos, goal_scale);

            if (cam.pos.y < -8.0f) {
                std::cout << "death: fell of platform\n";
                console.log("death: fell off platform");
                reset_player(cam, spawn_pos);
            }

            if (glm::distance(cam.pos, goal_pos) < 1.35f) {
                ++runs;
                std::cout << "run #" << runs << " complete\n";
                console.log("run #" + std::to_string(runs) + " complete");
                reset_player(cam, spawn_pos);
            }

            goal_spin += dt * 2.0f;
        }

        const float aspect = (fb_h > 0) ? (static_cast<float>(fb_w) / static_cast<float>(fb_h)) : 1.0f;

        glm::mat4 view = glm::lookAt(cam.pos, cam.pos + cam.front(), glm::vec3(0.0f, 1.0f, 0.0f));
        glm::mat4 projection = glm::perspective(glm::radians(60.0f), aspect, 0.1f, 100.0f);

        auto render_world = [&]() {
            glEnable(GL_DEPTH_TEST);
            glClearColor(0.10f, 0.13f, 0.20f, 1.0f);
            glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

            glUseProgram(program);
            glUniformMatrix4fv(loc_view, 1, GL_FALSE, glm::value_ptr(view));
            glUniformMatrix4fv(loc_proj, 1, GL_FALSE, glm::value_ptr(projection));

            glActiveTexture(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_2D, test_tex);
            glUniform1i(loc_tex, 0);

            glBindVertexArray(vao);

            // platform
            glBindTexture(GL_TEXTURE_2D, test_tex);
            glUniform2f(loc_tex_scale, 2.0f, 8.0f);
            glm::mat4 platform_model = glm::mat4(1.0f);
            platform_model = glm::translate(platform_model, platform_pos);
            platform_model = glm::scale(platform_model, platform_scale);
            glUniformMatrix4fv(loc_model, 1, GL_FALSE, glm::value_ptr(platform_model));
            glDrawArrays(GL_TRIANGLES, 0, 36);

            // platform 2
            glBindTexture(GL_TEXTURE_2D, test_tex);
            glUniform2f(loc_tex_scale, 2.0f, 8.0f);
            glm::mat4 platform_model2 = glm::mat4(1.0f);
            platform_model2 = glm::translate(platform_model2, platform2_pos);
            platform_model2 = glm::scale(platform_model2, platform_scale);
            glUniformMatrix4fv(loc_model, 1, GL_FALSE, glm::value_ptr(platform_model2));
            glDrawArrays(GL_TRIANGLES, 0, 36);

            // block
            glBindTexture(GL_TEXTURE_2D, MISSINGTEXTURE);
            glUniform2f(loc_tex_scale, 1.0f, 1.0f);
            glm::mat4 goal_model = glm::mat4(1.0f);
            goal_model = glm::translate(goal_model, goal_pos);
            goal_model = glm::rotate(goal_model, goal_spin, glm::vec3(0.4f, 1.0f, 0.2f));
            goal_model = glm::scale(goal_model, goal_scale);
            glUniformMatrix4fv(loc_model, 1, GL_FALSE, glm::value_ptr(goal_model));
            glDrawArrays(GL_TRIANGLES, 0, 36);

            // block 2 with concrete texture
            glActiveTexture(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_2D, concrete_wall_tex);
            glUniform2f(loc_tex_scale, 1.0f, 1.0f);
            glm::mat4 testblock_model2 = glm::mat4(1.0f);
            testblock_model2 = glm::translate(testblock_model2, testblock_pos);
            testblock_model2 = glm::scale(testblock_model2, goal_scale);
            glUniformMatrix4fv(loc_model, 1, GL_FALSE, glm::value_ptr(testblock_model2));
            glDrawArrays(GL_TRIANGLES, 0, 36);
        };

        if (pause_menu.is_open()) {
            pause_menu.begin_scene_capture(fb_w, fb_h);
            render_world();
            pause_menu.end_scene_capture(fb_w, fb_h);
            pause_menu.render(fb_w, fb_h);
        } else {
            render_world();
        }

        console.render(fb_w, fb_h);
        static float fps_smooth = 0.0f;
        const float instant_fps = (dt > 0.0001f) ? (1.0f / dt) : 0.0f;
        fps_smooth = (fps_smooth <= 0.0f) ? instant_fps : (fps_smooth * 0.92f + instant_fps * 0.08f);

        console.render(fb_w, fb_h);

        if (debug_hud) {
            console.render_debug_hud(fb_w, fb_h, fps_smooth, dt * 1000.0f, cam.pos);
        }

        glfwSwapBuffers(window);
        glfwPollEvents();
    }

    console.shutdown();
    g_console = nullptr;
    pause_menu.shutdown();

    glDeleteTextures(1, &test_tex);
    if (concrete_wall_tex != 0 && concrete_wall_tex != test_tex && concrete_wall_tex != MISSINGTEXTURE) {
        glDeleteTextures(1, &concrete_wall_tex);
    }
    if (test_tex != 0 && test_tex != MISSINGTEXTURE) {
        glDeleteTextures(1, &test_tex);
    }
    if (MISSINGTEXTURE != 0) {
        glDeleteTextures(1, &MISSINGTEXTURE);
    }
    glDeleteVertexArrays(1, &vao);
    glDeleteBuffers(1, &vbo);
    glDeleteProgram(program);

    glfwDestroyWindow(window);
    glfwTerminate();
    return 0;
}