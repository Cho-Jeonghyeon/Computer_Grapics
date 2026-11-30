#define NOMINMAX
#include <Windows.h>
#include <gl/glew.h>
#include <gl/glfw3.h>
#include <gl/glm/glm/glm.hpp>
#include <gl/glm/glm/gtc/matrix_transform.hpp>
#include <iostream>
#include <fstream>
#include <sstream>
#include <filesystem>
#include <algorithm>
#include <cmath>
#include <cstdio>

#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"

#define WIDTH 1920
#define HEIGHT 1080

using namespace std;

GLuint shaderProgramID = 0;
GLuint vao = 0, vbo[4] = {};
GLuint backgroundVao = 0, backgroundVbo = 0;
int screenWidth = WIDTH, screenHeight = HEIGHT;

void InputProcess(GLFWwindow* window);
void DrawScene();
void KeyCallback(GLFWwindow* window, int key, int scancode, int action, int mods);
void UpdateAnimation(float deltaTime);

//--- work_29처럼 입력, 프레임 갱신, 그리기가 상태를 공유한다.
constexpr int CUBE_COUNT = 36, PYRAMID_COUNT = 18;
constexpr int PYRAMID_FIRST = CUBE_COUNT;
constexpr int BACKGROUND_TEXTURE = 6;
constexpr int TEXTURE_COUNT = 7;
constexpr const char* textureFiles[TEXTURE_COUNT] = {
    "textures/A.png", "textures/B.png", "textures/C.png",
    "textures/D.png", "textures/E.png", "textures/F.png",
    "textures/background.png"
};
GLuint textures[TEXTURE_COUNT] = {};

//--- 각 배열의 순서는 정점 배열에 정의된 면 순서와 같다.
constexpr int cubeTextures[] = {0, 1, 2, 5, 4, 3};    // A, B, C, F, E, D
constexpr int pyramidTextures[] = {0, 3, 2, 1, 4};    // A, D, C, B, E

const glm::vec3 cameraPos(3.0f, 2.0f, 5.0f);
const glm::vec3 lightPos(3.0f, 4.5f, 5.0f);
const glm::vec3 lightColor(1.0f);
bool drawCube = true;
bool transparent = false;
constexpr float TRANSPARENT_ALPHA = 0.5f;
float angleX = 0.0f, angleY = 0.0f;
int rotateX = 0, rotateY = 0;

//--- 실행 파일 옆에서 셰이더와 텍스처를 먼저 찾는다.
filesystem::path AssetPath(const char* name)
{
    wchar_t exePath[32768];
    DWORD length = GetModuleFileNameW(nullptr, exePath, _countof(exePath));
    if (length > 0 && length < _countof(exePath)) {
        filesystem::path path = filesystem::path(exePath).parent_path() / name;
        if (filesystem::exists(path)) return path;
    }
    return name;
}

//--- 셰이더 파일 읽기, 컴파일, 프로그램 연결
string filetobuf(const char* name)
{
    ifstream file(AssetPath(name));
    if (!file) {
        cerr << "Cannot open shader: " << name << endl;
        return "";
    }
    ostringstream buffer;
    buffer << file.rdbuf();
    return buffer.str();
}

GLuint MakeShader(const char* name, GLenum type)
{
    string sourceText = filetobuf(name);
    if (sourceText.empty()) return 0;
    const char* source = sourceText.c_str();
    GLuint shader = glCreateShader(type);

    glShaderSource(shader, 1, &source, nullptr);
    glCompileShader(shader);

    GLint result;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &result);
    if (!result) {
        char log[2048];
        glGetShaderInfoLog(shader, sizeof(log), nullptr, log);
        cerr << name << ": " << log << endl;
        glDeleteShader(shader);
        return 0;
    }
    return shader;
}

bool InitShader()
{
    GLuint vertexShader = MakeShader("vertex.glsl", GL_VERTEX_SHADER);
    GLuint fragmentShader = MakeShader("fragment.glsl", GL_FRAGMENT_SHADER);
    if (!vertexShader || !fragmentShader) {
        if (vertexShader) glDeleteShader(vertexShader);
        if (fragmentShader) glDeleteShader(fragmentShader);
        return false;
    }
    shaderProgramID = glCreateProgram();
    glAttachShader(shaderProgramID, vertexShader);
    glAttachShader(shaderProgramID, fragmentShader);

    glLinkProgram(shaderProgramID);

    glDeleteShader(vertexShader);
    glDeleteShader(fragmentShader);
    GLint result;
    glGetProgramiv(shaderProgramID, GL_LINK_STATUS, &result);
    if (!result) {
        char log[2048];
        glGetProgramInfoLog(shaderProgramID, sizeof(log), nullptr, log);
        cerr << "Shader link failed: " << log << endl;
    }
    return result == GL_TRUE;
}

bool InitTexture()
{
    glActiveTexture(GL_TEXTURE0);
    glGenTextures(TEXTURE_COUNT, textures);
    //--- PNG의 첫 행은 위쪽, OpenGL UV의 t=0은 아래쪽이다.
    stbi_set_flip_vertically_on_load(true);

    for (int i = 0; i < TEXTURE_COUNT; ++i) {
        filesystem::path path = AssetPath(textureFiles[i]);
        FILE* file = nullptr;
        if (_wfopen_s(&file, path.c_str(), L"rb") != 0) {
            cerr << "Cannot open texture: " << textureFiles[i] << endl;
            return false;
        }
        int width, height;
        unsigned char* pixels = stbi_load_from_file(file, &width, &height, nullptr, STBI_rgb_alpha);
        fclose(file);
        if (!pixels) {
            cerr << "Cannot decode texture: " << textureFiles[i] << endl;
            return false;
        }

        glBindTexture(GL_TEXTURE_2D, textures[i]);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
        stbi_image_free(pixels);
        glGenerateMipmap(GL_TEXTURE_2D);
    }
    glBindTexture(GL_TEXTURE_2D, 0);
    glUseProgram(shaderProgramID);
    glUniform1i(glGetUniformLocation(shaderProgramID, "faceTexture"), 0);
    return true;
}

//--- work_30의 육면체, 사각뿔과 텍스처 좌표를 그대로 사용한다.
void InitBuffer()
{
    const GLfloat positions[][3] = {
        //--- 앞면
        {-0.5f,-0.5f, 0.5f}, { 0.5f,-0.5f, 0.5f}, { 0.5f, 0.5f, 0.5f},
        {-0.5f,-0.5f, 0.5f}, { 0.5f, 0.5f, 0.5f}, {-0.5f, 0.5f, 0.5f},
        //--- 뒷면
        { 0.5f,-0.5f,-0.5f}, {-0.5f,-0.5f,-0.5f}, {-0.5f, 0.5f,-0.5f},
        { 0.5f,-0.5f,-0.5f}, {-0.5f, 0.5f,-0.5f}, { 0.5f, 0.5f,-0.5f},
        //--- 왼쪽 면
        {-0.5f,-0.5f,-0.5f}, {-0.5f,-0.5f, 0.5f}, {-0.5f, 0.5f, 0.5f},
        {-0.5f,-0.5f,-0.5f}, {-0.5f, 0.5f, 0.5f}, {-0.5f, 0.5f,-0.5f},
        //--- 오른쪽 면
        { 0.5f,-0.5f, 0.5f}, { 0.5f,-0.5f,-0.5f}, { 0.5f, 0.5f,-0.5f},
        { 0.5f,-0.5f, 0.5f}, { 0.5f, 0.5f,-0.5f}, { 0.5f, 0.5f, 0.5f},
        //--- 윗면
        {-0.5f, 0.5f, 0.5f}, { 0.5f, 0.5f, 0.5f}, { 0.5f, 0.5f,-0.5f},
        {-0.5f, 0.5f, 0.5f}, { 0.5f, 0.5f,-0.5f}, {-0.5f, 0.5f,-0.5f},
        //--- 아랫면
        {-0.5f,-0.5f,-0.5f}, { 0.5f,-0.5f,-0.5f}, { 0.5f,-0.5f, 0.5f},
        {-0.5f,-0.5f,-0.5f}, { 0.5f,-0.5f, 0.5f}, {-0.5f,-0.5f, 0.5f},
        //--- 사각뿔은 바닥 모서리 두 점과 꼭대기를 연결해서 옆면을 만든다.
        {-0.5f,-0.5f, 0.5f}, { 0.5f,-0.5f, 0.5f}, {0.0f,0.5f,0.0f},
        { 0.5f,-0.5f,-0.5f}, {-0.5f,-0.5f,-0.5f}, {0.0f,0.5f,0.0f},
        {-0.5f,-0.5f,-0.5f}, {-0.5f,-0.5f, 0.5f}, {0.0f,0.5f,0.0f},
        { 0.5f,-0.5f, 0.5f}, { 0.5f,-0.5f,-0.5f}, {0.0f,0.5f,0.0f},
        //--- 사각뿔 바닥은 사각형이므로 삼각형 두 개가 필요하다.
        {-0.5f,-0.5f,-0.5f}, { 0.5f,-0.5f,-0.5f}, { 0.5f,-0.5f, 0.5f},
        {-0.5f,-0.5f,-0.5f}, { 0.5f,-0.5f, 0.5f}, {-0.5f,-0.5f, 0.5f},
    };
    constexpr int vertexCount = CUBE_COUNT + PYRAMID_COUNT;
    GLfloat colors[vertexCount][3] = {};
    GLfloat normals[vertexCount][3] = {};
    GLfloat texCoords[vertexCount][2] = {};
    const GLfloat squareUV[6][2] = {
        {0.0f, 0.0f}, {1.0f, 0.0f}, {1.0f, 1.0f},
        {0.0f, 0.0f}, {1.0f, 1.0f}, {0.0f, 1.0f}
    };
    const GLfloat triangleUV[3][2] = {
        {0.0f, 0.0f}, {1.0f, 0.0f}, {0.5f, 1.0f}
    };
    constexpr int pyramidBaseFirst = vertexCount - 6;

    //--- 삼각형마다 외적으로 법선을 구한다. UV는 면마다 0~1 범위에서 다시 시작한다.
    for (int i = 0; i < vertexCount; i += 3) {
        glm::vec3 a(positions[i][0], positions[i][1], positions[i][2]);
        glm::vec3 b(positions[i+1][0], positions[i+1][1], positions[i+1][2]);
        glm::vec3 c(positions[i+2][0], positions[i+2][1], positions[i+2][2]);
        glm::vec3 normal = glm::normalize(glm::cross(b - a, c - a));
        bool pyramidSide = i >= PYRAMID_FIRST && i < pyramidBaseFirst;
        for (int vertex = i; vertex < i + 3; ++vertex) {
            const GLfloat* uv = pyramidSide ? triangleUV[(vertex - PYRAMID_FIRST) % 3] : squareUV[vertex % 6];
            texCoords[vertex][0] = uv[0];
            texCoords[vertex][1] = uv[1];
            for (int j = 0; j < 3; ++j) {
                normals[vertex][j] = normal[j];
                colors[vertex][j] = 1.0f;
            }
        }
    }
    glGenVertexArrays(1, &vao);
    glBindVertexArray(vao);
    glGenBuffers(4, vbo);

    //--- 위치(0), 색상(1), 법선(2)의 연결은 그대로 두고 UV(3)를 연결한다.
    glBindBuffer(GL_ARRAY_BUFFER, vbo[0]);
    glBufferData(GL_ARRAY_BUFFER, sizeof(positions), positions, GL_STATIC_DRAW);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 0, nullptr);
    glEnableVertexAttribArray(0);

    glBindBuffer(GL_ARRAY_BUFFER, vbo[1]);
    glBufferData(GL_ARRAY_BUFFER, sizeof(colors), colors, GL_STATIC_DRAW);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 0, nullptr);
    glEnableVertexAttribArray(1);

    glBindBuffer(GL_ARRAY_BUFFER, vbo[2]);
    glBufferData(GL_ARRAY_BUFFER, sizeof(normals), normals, GL_STATIC_DRAW);
    glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, 0, nullptr);
    glEnableVertexAttribArray(2);

    glBindBuffer(GL_ARRAY_BUFFER, vbo[3]);
    glBufferData(GL_ARRAY_BUFFER, sizeof(texCoords), texCoords, GL_STATIC_DRAW);
    glVertexAttribPointer(3, 2, GL_FLOAT, GL_FALSE, 0, nullptr);
    glEnableVertexAttribArray(3);
}

void InitBackground()
{
    //--- 화면 뒤쪽을 채우는 사각형: 위치 xyz, 텍스처 좌표 uv.
    const GLfloat vertices[] = {
        -1.0f, -1.0f, 0.99f, 0.0f, 0.0f,
         1.0f, -1.0f, 0.99f, 1.0f, 0.0f,
         1.0f,  1.0f, 0.99f, 1.0f, 1.0f,
        -1.0f, -1.0f, 0.99f, 0.0f, 0.0f,
         1.0f,  1.0f, 0.99f, 1.0f, 1.0f,
        -1.0f,  1.0f, 0.99f, 0.0f, 1.0f
    };
    glGenVertexArrays(1, &backgroundVao);
    glBindVertexArray(backgroundVao);
    glGenBuffers(1, &backgroundVbo);
    glBindBuffer(GL_ARRAY_BUFFER, backgroundVbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof(vertices), vertices, GL_STATIC_DRAW);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 5 * sizeof(GLfloat), nullptr);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(3, 2, GL_FLOAT, GL_FALSE, 5 * sizeof(GLfloat),
                          reinterpret_cast<void*>(3 * sizeof(GLfloat)));
    glEnableVertexAttribArray(3);
}

void DrawScene()
{
    if (screenWidth <= 0 || screenHeight <= 0) return;
    glClearColor(0.97f, 0.97f, 0.97f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glUseProgram(shaderProgramID);

    //--- 배경은 화면 전체에 먼저 그리고 깊이 버퍼에는 기록하지 않는다.
    glViewport(0, 0, screenWidth, screenHeight);
    glDisable(GL_BLEND);
    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glUniform1i(glGetUniformLocation(shaderProgramID, "backgroundPass"), true);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, textures[BACKGROUND_TEXTURE]);
    glBindVertexArray(backgroundVao);
    glDrawArrays(GL_TRIANGLES, 0, 6);
    glDepthMask(GL_TRUE);
    glUniform1i(glGetUniformLocation(shaderProgramID, "backgroundPass"), false);

    int side = min(screenWidth, screenHeight);
    glViewport((screenWidth - side) / 2, (screenHeight - side) / 2, side, side);
    glm::mat4 view = glm::lookAt(cameraPos, glm::vec3(0.0f), glm::vec3(0, 1, 0));
    glm::mat4 projection = glm::ortho(-1.85f, 1.85f, -1.85f, 1.85f, 0.1f, 20.0f);
    GLint modelLoc = glGetUniformLocation(shaderProgramID, "model");
    GLint viewLoc = glGetUniformLocation(shaderProgramID, "view");
    GLint projLoc = glGetUniformLocation(shaderProgramID, "projection");
    GLint opacityLoc = glGetUniformLocation(shaderProgramID, "opacity");
    glUniformMatrix4fv(viewLoc, 1, GL_FALSE, &view[0][0]);
    glUniformMatrix4fv(projLoc, 1, GL_FALSE, &projection[0][0]);
    glUniform3fv(glGetUniformLocation(shaderProgramID, "lightPos"), 1, &lightPos[0]);
    glUniform3fv(glGetUniformLocation(shaderProgramID, "lightColor"), 1, &lightColor[0]);
    glUniform3fv(glGetUniformLocation(shaderProgramID, "viewPos"), 1, &cameraPos[0]);
    glBindVertexArray(vao);
    glEnable(GL_DEPTH_TEST);

    glm::mat4 model(1.0f);
    //--- 기존과 같은 model 행렬로 원점에서 도형 전체를 회전시킨다.
    model = glm::rotate(model, glm::radians(angleX), glm::vec3(1, 0, 0));
    model = glm::rotate(model, glm::radians(angleY), glm::vec3(0, 1, 0));
    glUniformMatrix4fv(modelLoc, 1, GL_FALSE, &model[0][0]);

    //--- 샘플러는 0번 유닛을 읽는다. 그릴 면에 맞춰 0번 유닛의 이미지가 바뀐다.
    glActiveTexture(GL_TEXTURE0);
    const int* faceTextures = drawCube ? cubeTextures : pyramidTextures;
    int faceCount = drawCube ? _countof(cubeTextures) : _countof(pyramidTextures);
    const glm::vec3 cubeCenters[] = {
        {0, 0, 0.5f}, {0, 0, -0.5f}, {-0.5f, 0, 0},
        {0.5f, 0, 0}, {0, 0.5f, 0}, {0, -0.5f, 0}
    };
    const glm::vec3 pyramidCenters[] = {
        {0, -1.0f/6.0f, 1.0f/3.0f}, {0, -1.0f/6.0f, -1.0f/3.0f},
        {-1.0f/3.0f, -1.0f/6.0f, 0}, {1.0f/3.0f, -1.0f/6.0f, 0},
        {0, -0.5f, 0}
    };
    const glm::vec3* centers = drawCube ? cubeCenters : pyramidCenters;
    int order[] = {0, 1, 2, 3, 4, 5};
    if (transparent) {
        //--- 반투명 면은 카메라에서 먼 순서로 그려야 배경과 자연스럽게 섞인다.
        glm::mat4 modelView = view * model;
        sort(order, order + faceCount, [&](int a, int b) {
            return (modelView * glm::vec4(centers[a], 1.0f)).z <
                   (modelView * glm::vec4(centers[b], 1.0f)).z;
        });
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glDepthMask(GL_FALSE);
    }
    glUniform1f(opacityLoc, transparent ? TRANSPARENT_ALPHA : 1.0f);
    for (int i = 0; i < faceCount; ++i) {
        int face = order[i];
        int first = drawCube ? face * 6 : PYRAMID_FIRST + face * 3;
        int count = (drawCube || face == faceCount - 1) ? 6 : 3;
        glBindTexture(GL_TEXTURE_2D, textures[faceTextures[face]]);
        glDrawArrays(GL_TRIANGLES, first, count);
    }
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
}

void KeyCallback(GLFWwindow* window, int key, int, int action, int)
{
    if (action != GLFW_PRESS) return;
    switch (key) {
    case GLFW_KEY_C: drawCube = true; break;
    case GLFW_KEY_P: drawCube = false; break;
    case GLFW_KEY_X: rotateX = rotateX == 0 ? 1 : 0; break;
    case GLFW_KEY_Y: rotateY = rotateY == 0 ? 1 : 0; break;
    case GLFW_KEY_B: transparent = !transparent; break;
    case GLFW_KEY_S:
        drawCube = true;
        transparent = false;
        angleX = angleY = 0.0f;
        rotateX = rotateY = 0;
        break;
    case GLFW_KEY_Q: glfwSetWindowShouldClose(window, true); break;
    }
}

void InputProcess(GLFWwindow* window)
{
    if (glfwGetKey(window, GLFW_KEY_ESCAPE) == GLFW_PRESS)
        glfwSetWindowShouldClose(window, true);
}

void UpdateAnimation(float dt)
{
    angleX = fmod(angleX + rotateX * 60.0f * dt, 360.0f);
    angleY = fmod(angleY + rotateY * 60.0f * dt, 360.0f);
}

int main()
{
    //--- GLFW, OpenGL 컨텍스트, GLEW 초기화
    if (!glfwInit()) return -1;
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    GLFWwindow* window = glfwCreateWindow(WIDTH, HEIGHT, "work_31 - Background and Blending", nullptr, nullptr);
    if (!window) { glfwTerminate(); return -1; }
    glfwMakeContextCurrent(window);
    glewExperimental = GL_TRUE;
    if (glewInit() != GLEW_OK) {
        glfwDestroyWindow(window); glfwTerminate(); return -1;
    }
    if (!InitShader() || !InitTexture()) {
        glDeleteTextures(TEXTURE_COUNT, textures);
        if (shaderProgramID) glDeleteProgram(shaderProgramID);
        glfwDestroyWindow(window); glfwTerminate(); return -1;
    }
    InitBuffer();
    InitBackground();
    glEnable(GL_DEPTH_TEST);
    glfwSwapInterval(1);
    glfwSetKeyCallback(window, KeyCallback);
    cout << "C / P: cube/pyramid | x / X: toggle X-axis rotation\n"
            "y / Y: toggle Y-axis rotation | B: transparency on/off (alpha 0.5)\n"
            "S: reset | Q / Esc: exit\n";

    //--- 창 크기가 바뀌면 뷰포트와 투영에 사용할 크기를 갱신한다.
    glfwSetFramebufferSizeCallback(window, [](GLFWwindow*, int width, int height) {
        screenWidth = width;
        screenHeight = height;
        glViewport(0, 0, width, height);
    });
    glfwGetFramebufferSize(window, &screenWidth, &screenHeight);
    glViewport(0, 0, screenWidth, screenHeight);

    //--- 메인 루프
    double previousTime = glfwGetTime();
    while (!glfwWindowShouldClose(window)) {
        double currentTime = glfwGetTime();
        //--- 창을 끌거나 중단했다 돌아왔을 때 한 번에 멀리 움직이지 않도록 제한한다.
        float deltaTime = min(float(currentTime - previousTime), 0.05f);
        previousTime = currentTime;
        glfwPollEvents();
        InputProcess(window);
        UpdateAnimation(deltaTime);
        DrawScene();
        glfwSwapBuffers(window);
    }
    glDeleteTextures(TEXTURE_COUNT, textures);
    glDeleteBuffers(4, vbo);
    glDeleteVertexArrays(1, &vao);
    glDeleteBuffers(1, &backgroundVbo);
    glDeleteVertexArrays(1, &backgroundVao);
    glDeleteProgram(shaderProgramID);
    glfwDestroyWindow(window);
    glfwTerminate();
    return 0;
}
