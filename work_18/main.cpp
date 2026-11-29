#define NOMINMAX
#include <Windows.h>
#include <gl/glew.h>
#include <gl/glfw3.h>
#include <gl/glm/glm.hpp>
#include <gl/glm/gtc/matrix_transform.hpp>
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <vector>

#define WIDTH 1920
#define HEIGHT 1080

using namespace std;

GLuint shaderProgramID = 0;
GLuint vao = 0, vbo[2] = {};
int screenWidth = WIDTH, screenHeight = HEIGHT;

//--- 세 가지 도형 메시를 한 VAO/VBO에 차례대로 넣고 시작 위치만 기억한다.
// [18-04: 한 버퍼 안에서 큐브, 구, 원의 자리 정하기] -> 맨 아래 같은 번호 설명 참고.
constexpr int CUBE_FIRST = 0;
constexpr int CUBE_COUNT = 36;
constexpr int SPHERE_STACKS = 20;
constexpr int SPHERE_SLICES = 32;
constexpr int SPHERE_FIRST = CUBE_FIRST + CUBE_COUNT;
constexpr int SPHERE_COUNT = SPHERE_STACKS * SPHERE_SLICES * 6;
constexpr int CIRCLE_SEGMENTS = 128;
constexpr int ORBIT_CIRCLE_FIRST = SPHERE_FIRST + SPHERE_COUNT;
constexpr int SCREEN_CIRCLE_FIRST = ORBIT_CIRCLE_FIRST + CIRCLE_SEGMENTS;

constexpr float PI = 3.1415926535f;
// [18-10: 행성마다 속도, 궤도 기울기와 거리 정하기] -> 맨 아래 같은 번호 설명 참고.
constexpr float PLANET_ORBIT_SPEED[3] = { 0.70f, 0.48f, 0.34f };
constexpr float PLANET_TILT[3] = { 0.0f, 45.0f, -45.0f };
constexpr float PLANET_ORBIT_RADIUS[3] = { 1.35f, 1.95f, 2.55f };
constexpr float MOON_ORBIT_RADIUS = 0.34f;
constexpr glm::vec3 PLANET_COLOR[3] = {
    glm::vec3(0.95f, 0.22f, 0.14f), glm::vec3(0.12f, 0.52f, 0.95f), glm::vec3(0.18f, 0.78f, 0.32f)
};
constexpr glm::vec3 MOON_COLOR[3] = {
    glm::vec3(1.0f, 0.72f, 0.42f), glm::vec3(0.68f, 0.82f, 1.0f), glm::vec3(0.78f, 1.0f, 0.68f)
};

// [18-02: 전체 이동, 공전각, 켜짐 상태를 기억] -> 맨 아래 같은 번호 설명 참고.
glm::vec3 sceneOffset(0.0f);
float planetAngle[3] = { 0.0f, 2.0f, 4.0f };
float moonAngle[3] = { 0.0f, 2.1f, 4.2f };
float moonPathRotation[3] = { 0.0f, 1.3f, 2.6f };
float animationTime = 0.0f;
float previousFrameTime = 0.0f;
float centerPulseTime = 0.0f;
bool orbitSizeAnimation = false;
bool centerPulseAnimation = false;
bool moonOrbitAnimation = false;
bool perspectiveProjection = true;
bool wireframe = false;

void InputProcess(GLFWwindow* window);
void DrawScene();

// [18-02: 기존 셰이더 준비 - 14번과 같은 부분] -> 맨 아래 같은 번호 설명 참고.
string filetobuf(const char* name)
{
    wchar_t exePath[32768];
    DWORD length = GetModuleFileNameW(nullptr, exePath, 32768);
    ifstream file;
    if (length > 0 && length < 32768)
        file.open(filesystem::path(exePath).parent_path() / name);
    if (!file.is_open()) {
        file.clear();
        file.open(name);
    }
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

    GLint result = GL_FALSE;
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

    GLint result = GL_FALSE;
    glGetProgramiv(shaderProgramID, GL_LINK_STATUS, &result);
    if (!result) {
        char log[2048];
        glGetProgramInfoLog(shaderProgramID, sizeof(log), nullptr, log);
        cerr << "Shader link failed: " << log << endl;
    }
    return result == GL_TRUE;
}

// [18-03: 직접 만든 함수 - 점 하나를 배열 뒤에 추가] -> 맨 아래 같은 번호 설명 참고.
void AddVertex(vector<GLfloat>& positions, vector<GLfloat>& colors,
    const glm::vec3& position, const glm::vec3& color)
{
    positions.insert(positions.end(), { position.x, position.y, position.z });
    colors.insert(colors.end(), { color.r, color.g, color.b });
}

// [18-03: 직접 만든 함수 - 점 세 개를 넣어 삼각형 추가] -> 맨 아래 같은 번호 설명 참고.
void AddTriangle(vector<GLfloat>& positions, vector<GLfloat>& colors,
    const glm::vec3& a, const glm::vec3& b, const glm::vec3& c, const glm::vec3& color)
{
    AddVertex(positions, colors, a, color);
    AddVertex(positions, colors, b, color);
    AddVertex(positions, colors, c, color);
}

//--- 메시를 한 번 만들어 GPU에 올리고, 매 프레임은 행렬만 바꿔 여러 번 그린다.
// [18-04: 처음 한번 도형 데이터 만들고 버퍼에 복사] -> 맨 아래 같은 번호 설명 참고.
void InitBuffer()
{
    vector<GLfloat> positions;
    vector<GLfloat> colors;

    //--- cube 기본 코드의 면별 정점은 보관해서 같은 버퍼 구조를 유지한다.
    const glm::vec3 cubeFaces[6][6] = {
        {{-.5f,-.5f,.5f},{.5f,-.5f,.5f},{.5f,.5f,.5f},{-.5f,-.5f,.5f},{.5f,.5f,.5f},{-.5f,.5f,.5f}},
        {{.5f,-.5f,-.5f},{-.5f,-.5f,-.5f},{-.5f,.5f,-.5f},{.5f,-.5f,-.5f},{-.5f,.5f,-.5f},{.5f,.5f,-.5f}},
        {{-.5f,-.5f,-.5f},{-.5f,-.5f,.5f},{-.5f,.5f,.5f},{-.5f,-.5f,-.5f},{-.5f,.5f,.5f},{-.5f,.5f,-.5f}},
        {{.5f,-.5f,.5f},{.5f,-.5f,-.5f},{.5f,.5f,-.5f},{.5f,-.5f,.5f},{.5f,.5f,-.5f},{.5f,.5f,.5f}},
        {{-.5f,.5f,.5f},{.5f,.5f,.5f},{.5f,.5f,-.5f},{-.5f,.5f,.5f},{.5f,.5f,-.5f},{-.5f,.5f,-.5f}},
        {{-.5f,-.5f,-.5f},{.5f,-.5f,-.5f},{.5f,-.5f,.5f},{-.5f,-.5f,-.5f},{.5f,-.5f,.5f},{-.5f,-.5f,.5f}}
    };
    const glm::vec3 faceColors[6] = {
        {1.0f,.2f,.2f},{.2f,1.0f,1.0f},{.2f,.8f,.2f},
        {.2f,.4f,1.0f},{1.0f,.8f,.2f},{.8f,.2f,1.0f}
    };
    for (int face = 0; face < 6; ++face)
        for (int vertex = 0; vertex < 6; ++vertex)
            AddVertex(positions, colors, cubeFaces[face][vertex], faceColors[face]);

    //--- 구는 위도와 경도 칸마다 삼각형 두 개로 쪼개 표면을 근사한다.
    // [18-05: 작은 삼각형들을 이어 공 모양 만들기] -> 맨 아래 같은 번호 설명 참고.
    for (int stack = 0; stack < SPHERE_STACKS; ++stack) {
        float phi0 = -PI * 0.5f + PI * float(stack) / SPHERE_STACKS;
        float phi1 = -PI * 0.5f + PI * float(stack + 1) / SPHERE_STACKS;
        for (int slice = 0; slice < SPHERE_SLICES; ++slice) {
            float theta0 = 2.0f * PI * float(slice) / SPHERE_SLICES;
            float theta1 = 2.0f * PI * float(slice + 1) / SPHERE_SLICES;
            auto point = [](float phi, float theta) {
                return glm::vec3(cosf(phi) * cosf(theta), sinf(phi), cosf(phi) * sinf(theta));
            };
            glm::vec3 p00 = point(phi0, theta0), p01 = point(phi0, theta1);
            glm::vec3 p10 = point(phi1, theta0), p11 = point(phi1, theta1);
            const glm::vec3 white(1.0f);
            AddTriangle(positions, colors, p00, p10, p11, white);
            AddTriangle(positions, colors, p00, p11, p01, white);
        }
    }

    // [18-06: 원 둘레의 점 128개씩 준비] -> 맨 아래 같은 번호 설명 참고.
    //--- 행성 궤도는 로컬 XZ 원, 달 궤도는 로컬 XY 원으로 따로 준비한다.
    for (int i = 0; i < CIRCLE_SEGMENTS; ++i) {
        float angle = 2.0f * PI * float(i) / CIRCLE_SEGMENTS;
        AddVertex(positions, colors, glm::vec3(cosf(angle), 0.0f, sinf(angle)), glm::vec3(1.0f));
    }
    for (int i = 0; i < CIRCLE_SEGMENTS; ++i) {
        float angle = 2.0f * PI * float(i) / CIRCLE_SEGMENTS;
        AddVertex(positions, colors, glm::vec3(cosf(angle), sinf(angle), 0.0f), glm::vec3(1.0f));
    }

    // [18-04: 만들어 둔 위치와 색을 GPU 버퍼로 보내기] -> 맨 아래 같은 번호 설명 참고.
    glGenVertexArrays(1, &vao);
    glBindVertexArray(vao);
    glGenBuffers(2, vbo);
    glBindBuffer(GL_ARRAY_BUFFER, vbo[0]);
    glBufferData(GL_ARRAY_BUFFER, positions.size() * sizeof(GLfloat), positions.data(), GL_STATIC_DRAW);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 0, nullptr);
    glEnableVertexAttribArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, vbo[1]);
    glBufferData(GL_ARRAY_BUFFER, colors.size() * sizeof(GLfloat), colors.data(), GL_STATIC_DRAW);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 0, nullptr);
    glEnableVertexAttribArray(1);
}

// [18-08: 이번 물체의 색을 GLSL에 보내기] -> 맨 아래 같은 번호 설명 참고.
void SetObjectColor(const glm::vec3& color)
{
    GLint colorLoc = glGetUniformLocation(shaderProgramID, "objectColor");
    glUniform3fv(colorLoc, 1, &color[0]);
}

// [18-07: 같은 구를 위치, 크기, 색만 바꿔 그리기] -> 맨 아래 같은 번호 설명 참고.
void DrawSphere(const glm::mat4& model, const glm::vec3& color)
{
    GLint modelLoc = glGetUniformLocation(shaderProgramID, "model");
    glUniformMatrix4fv(modelLoc, 1, GL_FALSE, &model[0][0]);
    SetObjectColor(color);
    glDrawArrays(GL_TRIANGLES, SPHERE_FIRST, SPHERE_COUNT);
}

// [18-09: 키를 한번 눌러 기능 켜고 끄기] -> 맨 아래 같은 번호 설명 참고.
void KeyCallback(GLFWwindow* window, int key, int, int action, int)
{
    if (action != GLFW_PRESS) return;
    //--- 켜고 끄는 기능은 키를 누른 순간 한 번만 콜백에서 바꾼다.
    if (key == GLFW_KEY_Q) glfwSetWindowShouldClose(window, true);
    else if (key == GLFW_KEY_P) perspectiveProjection = !perspectiveProjection;
    else if (key == GLFW_KEY_M) wireframe = !wireframe;
    else if (key == GLFW_KEY_1) orbitSizeAnimation = !orbitSizeAnimation;
    else if (key == GLFW_KEY_2) centerPulseAnimation = !centerPulseAnimation;
    else if (key == GLFW_KEY_3) moonOrbitAnimation = !moonOrbitAnimation;
}

// [18-11: 눌린 키는 1, 안 눌린 키는 0] -> 맨 아래 같은 번호 설명 참고.
float Pressed(GLFWwindow* window, int key)
{
    return glfwGetKey(window, key) == GLFW_PRESS ? 1.0f : 0.0f;
}

// [18-10: 시간과 각도 갱신 - 이동 입력은 18-11] -> 맨 아래 같은 번호 설명 참고.
void InputProcess(GLFWwindow* window)
{
    if (glfwGetKey(window, GLFW_KEY_ESCAPE) == GLFW_PRESS)
        glfwSetWindowShouldClose(window, true);

    float now = float(glfwGetTime());
    float dt = previousFrameTime == 0.0f ? 0.0f : min(now - previousFrameTime, 0.05f);
    previousFrameTime = now;
    animationTime += dt;

    //--- 행성은 각자 다른 속도로 계속 공전하고, 달은 3번 명령으로 공전을 켠다.
    for (int i = 0; i < 3; ++i) {
        planetAngle[i] += PLANET_ORBIT_SPEED[i] * dt;
        if (moonOrbitAnimation) {
            float speed = 1.8f + 0.35f * float(i);
            moonAngle[i] += speed * dt;
            moonPathRotation[i] += 0.45f * dt;
        }
    }
    if (centerPulseAnimation) centerPulseTime += dt;

    //--- WASD와 +/-는 누르는 동안 계속 적용하므로 프레임 시간으로 이동량을 맞춘다.
    // [18-11: 키를 누르는 동안 장면 전체 이동] -> 맨 아래 같은 번호 설명 참고.
    glm::vec2 moveDirection(
        Pressed(window, GLFW_KEY_D) - Pressed(window, GLFW_KEY_A)
            + Pressed(window, GLFW_KEY_RIGHT) - Pressed(window, GLFW_KEY_LEFT),
        Pressed(window, GLFW_KEY_W) - Pressed(window, GLFW_KEY_S)
            + Pressed(window, GLFW_KEY_UP) - Pressed(window, GLFW_KEY_DOWN));
    if (glm::length(moveDirection) > 1.0f) moveDirection = glm::normalize(moveDirection);
    float zForward = Pressed(window, GLFW_KEY_KP_ADD) + Pressed(window, GLFW_KEY_EQUAL) *
        (glfwGetKey(window, GLFW_KEY_LEFT_SHIFT) == GLFW_PRESS || glfwGetKey(window, GLFW_KEY_RIGHT_SHIFT) == GLFW_PRESS ? 1.0f : 0.0f);
    float zBackward = Pressed(window, GLFW_KEY_KP_SUBTRACT) + Pressed(window, GLFW_KEY_MINUS);
    glm::vec3 fullMoveDirection(moveDirection, zForward - zBackward);
    if (glm::length(fullMoveDirection) > 1.0f) fullMoveDirection = glm::normalize(fullMoveDirection);
    sceneOffset += fullMoveDirection * 1.5f * dt;
}

// [18-18: 한 프레임 그리기 순서] -> 맨 아래 같은 번호 설명 참고.
void DrawScene()
{
    if (screenWidth <= 0 || screenHeight <= 0) return;
    glClearColor(0.02f, 0.025f, 0.07f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glUseProgram(shaderProgramID);
    glPolygonMode(GL_FRONT_AND_BACK, wireframe ? GL_LINE : GL_FILL);

    //--- 원근/직각 투영을 키로 바꾸되, 화면 비율과 깊이 범위는 창 크기에서 계산한다.
    // [18-12: 카메라와 원근, 직교 투영 선택] -> 맨 아래 같은 번호 설명 참고.
    glm::mat4 projection;
    float aspect = float(screenWidth) / float(screenHeight);
    if (perspectiveProjection)
        projection = glm::perspective(glm::radians(45.0f), aspect, 0.1f, 100.0f);
    else if (aspect >= 1.0f)
        projection = glm::ortho(-3.6f * aspect, 3.6f * aspect, -3.6f, 3.6f, 0.1f, 100.0f);
    else
        projection = glm::ortho(-3.6f, 3.6f, -3.6f / aspect, 3.6f / aspect, 0.1f, 100.0f);
    glm::vec3 cameraPosition(0.0f, 3.5f, 8.5f);
    glm::mat4 view = glm::lookAt(cameraPosition, glm::vec3(0.0f), glm::vec3(0, 1, 0));
    glUniformMatrix4fv(glGetUniformLocation(shaderProgramID, "view"), 1, GL_FALSE, &view[0][0]);
    glUniformMatrix4fv(glGetUniformLocation(shaderProgramID, "projection"), 1, GL_FALSE, &projection[0][0]);
    glBindVertexArray(vao);

    // [18-13: 시간에 따라 궤도 크기와 별 크기, 색 변화] -> 맨 아래 같은 번호 설명 참고.
    float orbitScale = orbitSizeAnimation ? 1.0f + 0.28f * sinf(animationTime * 1.2f) : 1.0f;
    float centerScale = centerPulseAnimation ? 0.46f + 0.12f * (0.5f + 0.5f * sinf(centerPulseTime * 2.0f)) : 0.52f;
    glm::vec3 centerColor = centerPulseAnimation
        ? glm::mix(glm::vec3(1.0f, 0.42f, 0.08f), glm::vec3(1.0f, 0.92f, 0.25f), 0.5f + 0.5f * sinf(centerPulseTime * 2.0f))
        : glm::vec3(1.0f, 0.58f, 0.12f);

    //--- 카메라의 오른쪽/위쪽 방향을 구하면 달 궤도를 화면과 평행하게 둘 수 있다.
    // [18-16: 카메라 오른쪽, 위쪽을 기준으로 방향 맞추기] -> 맨 아래 같은 번호 설명 참고.
    glm::vec3 cameraForward = glm::normalize(-cameraPosition);
    glm::vec3 cameraRight = glm::normalize(glm::cross(cameraForward, glm::vec3(0, 1, 0)));
    glm::vec3 cameraUp = glm::normalize(glm::cross(cameraRight, cameraForward));
    glm::mat4 screenBasis(1.0f);
    screenBasis[0] = glm::vec4(cameraRight, 0.0f);
    screenBasis[1] = glm::vec4(cameraUp, 0.0f);
    screenBasis[2] = glm::vec4(-cameraForward, 0.0f);

    // [18-14: 큰 궤도 선 - 크기와 기울기를 바꿔 세 번 그림] -> 맨 아래 같은 번호 설명 참고.
    //--- 먼저 모든 궤도를 그리면 깊이 버퍼가 구 뒤쪽의 선을 가려 준다.
    for (int i = 0; i < 3; ++i) {
        glm::mat4 orbitModel = glm::translate(glm::mat4(1.0f), sceneOffset);
        orbitModel = glm::rotate(orbitModel, glm::radians(PLANET_TILT[i]), glm::vec3(0, 0, 1));
        orbitModel = glm::scale(orbitModel, glm::vec3(PLANET_ORBIT_RADIUS[i] * orbitScale));
        glUniformMatrix4fv(glGetUniformLocation(shaderProgramID, "model"), 1, GL_FALSE, &orbitModel[0][0]);
        SetObjectColor(glm::vec3(0.22f, 0.27f, 0.42f));
        glDrawArrays(GL_LINE_LOOP, ORBIT_CIRCLE_FIRST, CIRCLE_SEGMENTS);
    }

    // [18-14: 공전각으로 행성의 실제 위치 계산] -> 맨 아래 같은 번호 설명 참고.
    glm::vec3 planetPositions[3];
    for (int i = 0; i < 3; ++i) {
        float radius = PLANET_ORBIT_RADIUS[i] * orbitScale;
        glm::vec3 localPosition(radius * cosf(planetAngle[i]), 0.0f, radius * sinf(planetAngle[i]));
        glm::mat4 plane = glm::rotate(glm::mat4(1.0f), glm::radians(PLANET_TILT[i]), glm::vec3(0, 0, 1));
        planetPositions[i] = sceneOffset + glm::vec3(plane * glm::vec4(localPosition, 1.0f));
    }

    // [18-16: 달 궤도를 행성 위치에 놓고 눕히기 - 주석 주의는 18-17] -> 맨 아래 같은 번호 설명 참고.
    //--- 달은 행성과 같은 이동량을 받고, 화면에 평행한 원을 따라 돈다.
    for (int i = 0; i < 3; ++i) {
        glm::mat4 moonOrbitModel = glm::translate(glm::mat4(1.0f), planetPositions[i]);
        moonOrbitModel = moonOrbitModel * screenBasis;
        //--- 화면 평행 원을 X축으로 90도 기울여 깊이 방향으로 눕힌 궤도면을 만든다.
        moonOrbitModel = glm::rotate(moonOrbitModel, glm::radians(90.0f), glm::vec3(1, 0, 0));
        moonOrbitModel = glm::rotate(moonOrbitModel, moonPathRotation[i], glm::vec3(0, 0, 1));
        moonOrbitModel = glm::scale(moonOrbitModel, glm::vec3(MOON_ORBIT_RADIUS));
        glUniformMatrix4fv(glGetUniformLocation(shaderProgramID, "model"), 1, GL_FALSE, &moonOrbitModel[0][0]);
        SetObjectColor(glm::vec3(0.30f, 0.34f, 0.48f));
        glDrawArrays(GL_LINE_LOOP, SCREEN_CIRCLE_FIRST, CIRCLE_SEGMENTS);
    }

    //--- 중앙별, 행성, 달은 같은 구 메시를 크기와 색만 바꾸어 그린다.
    // [18-07: 큰 구 하나로 중앙별 그리기] -> 맨 아래 같은 번호 설명 참고.
    glm::mat4 centerModel = glm::translate(glm::mat4(1.0f), sceneOffset);
    centerModel = glm::scale(centerModel, glm::vec3(centerScale));
    DrawSphere(centerModel, centerColor);
    for (int i = 0; i < 3; ++i) {
        // [18-07: 계산한 행성 위치에 작은 구 그리기] -> 맨 아래 같은 번호 설명 참고.
        glm::mat4 planetModel = glm::translate(glm::mat4(1.0f), planetPositions[i]);
        planetModel = glm::scale(planetModel, glm::vec3(0.22f));
        DrawSphere(planetModel, PLANET_COLOR[i]);

        // [18-15: 행성 위치에 달의 상대 위치 더하기 - 토글 주의는 18-17] -> 맨 아래 같은 번호 설명 참고.
        float phase = moonAngle[i] + (moonOrbitAnimation ? moonPathRotation[i] : 0.0f);
        glm::mat4 moonTilt = glm::rotate(glm::mat4(1.0f), glm::radians(90.0f), glm::vec3(1, 0, 0));
        glm::vec3 localMoonOffset = glm::vec3(moonTilt * glm::vec4(cosf(phase), sinf(phase), 0.0f, 0.0f));
        glm::vec3 screenMoonOffset = glm::vec3(screenBasis * glm::vec4(localMoonOffset, 0.0f));
        glm::vec3 moonPosition = planetPositions[i] + MOON_ORBIT_RADIUS * screenMoonOffset;
        glm::mat4 moonModel = glm::translate(glm::mat4(1.0f), moonPosition);
        moonModel = glm::scale(moonModel, glm::vec3(0.095f));
        DrawSphere(moonModel, MOON_COLOR[i]);
    }
}

// [18-01: 프로그램 시작 - 처음 한번 준비] -> 맨 아래 같은 번호 설명 참고.
int main()
{
    //--- GLFW 창과 OpenGL 3.3 컨텍스트를 만든 뒤 GLEW로 함수 주소를 준비한다.
    if (!glfwInit()) return -1;
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    GLFWwindow* window = glfwCreateWindow(WIDTH, HEIGHT, "work_18 - Orbiting Spheres (P: projection, M: mode, 1-3: animation)", nullptr, nullptr);
    if (!window) { glfwTerminate(); return -1; }
    glfwMakeContextCurrent(window);
    glewExperimental = GL_TRUE;
    if (glewInit() != GLEW_OK) {
        glfwDestroyWindow(window); glfwTerminate(); return -1;
    }
    if (!InitShader()) {
        if (shaderProgramID) glDeleteProgram(shaderProgramID);
        glfwDestroyWindow(window); glfwTerminate(); return -1;
    }
    InitBuffer();
    // [18-18: 가려진 표면의 깊이 검사와 뒷면 제거] -> 맨 아래 같은 번호 설명 참고.
    glEnable(GL_DEPTH_TEST); //--- 깊이값을 비교해서 뒤쪽 구와 선을 가린다.
    glEnable(GL_CULL_FACE);  //--- 구 표면의 카메라 반대쪽 삼각형도 그리지 않는다.
    glCullFace(GL_BACK);
    glfwSwapInterval(1);
    glfwSetKeyCallback(window, KeyCallback);
    glfwSetFramebufferSizeCallback(window, [](GLFWwindow*, int width, int height) {
        screenWidth = width;
        screenHeight = height;
        glViewport(0, 0, width, height);
    });
    glfwGetFramebufferSize(window, &screenWidth, &screenHeight);
    glViewport(0, 0, screenWidth, screenHeight);

    // [18-01: 이벤트 -> 상태 갱신 -> 그리기 -> 표시] -> 맨 아래 같은 번호 설명 참고.
    while (!glfwWindowShouldClose(window)) {
        glfwPollEvents();  //--- 콜백 입력을 전달한다.
        InputProcess(window); //--- 누르는 동안 계속 적용할 이동과 애니메이션 시간을 갱신한다.
        DrawScene();
        glfwSwapBuffers(window);
    }
    glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
    glDeleteBuffers(2, vbo);
    glDeleteVertexArrays(1, &vao);
    glDeleteProgram(shaderProgramID);
    glfwDestroyWindow(window);
    glfwTerminate();
    return 0;
}


// ============================================================================
// [실습 18 오픈북 참고 노트 - 본문 번호 연결 / 쉬운 설명]
// 본문의 [18-번호: 기능 이름]과 아래 [18-번호 설명]을 짝지어 읽는다.
// Ctrl+F에서 '18-14'를 찾으면 행성 공전의 본문과 설명을 오갈 수 있다.
// Ctrl+End는 이 설명의 맨 아래로 이동한다.
//
// 먼저 볼 순서: 18-07 같은 구 재사용 -> 18-14 행성 위치 -> 18-15 달 위치.
// 그 다음: 18-10 시간이 각도를 바꾸는 과정 -> 18-08 GLSL 색 연결.
// 마지막: 18-05 구 만들기, 18-16 카메라 기준 방향 수학.
//
// 한 가지 기능을 끝까지 따라가는 길:
//   공전: 18-10 각도 증가 -> 18-14 위치 계산 -> 18-07 DrawSphere -> 18-19 화면.
//   이동: 18-11 sceneOffset 변경 -> 18-14 행성 위치 -> 18-15 달 위치.
//   1번키: 18-09 스위치 -> 18-13 궤도 배율 -> 18-14 선과 행성에 같이 적용.
//   2번키: 18-09 스위치 -> 18-10 시간 -> 18-13 크기/색 -> 18-07 중앙별.
//   3번키: 18-09 스위치 -> 18-10 달 각도 -> 18-15 달 위치 (18-17 주의).
//   P키: 18-09 스위치 -> 18-12 투영 행렬 -> 18-19 모든 물체 화면 위치.
//
// 각 번호 아래 설명은 원래 실행 코드의 동작을 풀어 쓴 것이다.
// 기존 기본 초기화는 짧게 넘기고 추가 기능을 중심으로 읽으면 된다.
// ============================================================================
//
// [18-01 설명: 전체 실행 순서]
// 먼저 이해할 것: 처음에는 재료를 만들고, 반복문에서는 위치와 색을 바꿔 그린다.
// 중앙별 1개, 행성 3개, 각 행성에 달 1개씩: 구는 모두 7개다.
// 행성은 큰 원을 따라 중앙별 주위를 돌고, 달은 자기 행성을 따라간다.
// 3번 키를 누르면 달이 행성 주위를 도는 움직임도 켤 수 있다.
// 원 궤도 선은 6개: 행성용 3개 + 달용 3개.
//
// 처음 한 번:
//   창/OpenGL 준비 -> 셰이더 파일 읽기/컴파일/연결 -> 정점 데이터 만들기
//   -> VBO에 복사 -> 깊이 검사/뒷면 제거 설정 -> 키/창 크기 콜백 등록.
// 계속 반복:
//   glfwPollEvents: 들어온 이벤트 처리, 필요하면 KeyCallback 호출.
//   InputProcess: 시간 계산 + 각도 증가 + 키를 누르는 동안 장면 이동.
//   DrawScene: 현재 각도로 위치를 구하고, 각 물체의 행렬/색을 보내서 그림.
//   glfwSwapBuffers: 그려 둔 화면 표시.
//
// [18-02 설명: 14번과 같은 것, 새로 기억할 상태]
// 먼저 이해할 것: 14번의 기본 준비는 그대로다. 이제 물체 여러 개의 각도와 기능 상태를 기억한다.
// 14번: 한 물체의 위치와 각도를 바꾸고 그렸다.
// 18번: 같은 구를 크기/색/위치를 바꿔 여러 번 그리고 서로 따라 움직이게 한다.
// 14번의 UpdateAnimation 역할이 이번에는 InputProcess 안에 들어 있다.
// 구 정점은 처음 한 번 만든다. 매 프레임 구 표면을 새로 계산하는 것이 아니다.
// 매 프레임 바뀌는 것은 주로 각도, 위치, 크기, 색, 그리고 그 값으로 만든 행렬이다.
// filetobuf/MakeShader/InitShader와 VAO/VBO 기본 사용법은 이전과 같다.
//
// [18-03 설명: AddVertex와 AddTriangle은 우리가 만든 도우미]
// 먼저 이해할 것: 이 함수들은 화면에 그리지 않는다. 나중에 그릴 숫자 자료를 배열에 쌓는다.
// 직접 만든 함수:
//   AddVertex: 배열 뒤에 점 하나의 위치/색을 추가.
//   AddTriangle: AddVertex를 세 번 불러 삼각형 하나를 추가.
//   DrawSphere: 행렬과 색을 보내고 구 데이터 범위를 그리는 일을 묶음.
//   SetObjectColor: 셰이더에 물체 색을 보내는 일을 묶음.
//   Pressed: 눌린 키면 1, 아니면 0을 반환하는 짧은 함수.
//   KeyCallback/InputProcess/DrawScene: 우리가 작성한 처리 함수.
// GLFW 함수: 창 만들기, 키 상태 조회, 이벤트 처리, 콜백 등록.
// OpenGL 함수(gl...): 버퍼/셰이더 설정, 값 전달, 그리기 명령.
// GLM 함수(glm::...): 벡터/행렬 계산. 계산 결과를 만들 뿐 직접 그리지는 않음.
//
// [18-04 설명: 자료를 어디에 넣고 어디부터 읽는가]
// 먼저 이해할 것: 자료를 처음에 한번 만들고, 그릴 때 필요한 시작 번호와 개수만 고른다.
// 정점 번호 0~35       : 큐브 36개. 데이터는 있지만 현재 화면에는 그리지 않음.
// 정점 번호 36~3875    : 구 3840개.
// 정점 번호 3876~4003  : 행성 궤도 원 128개(XZ 평면).
// 정점 번호 4004~4131  : 달 궤도 원 128개(XY 평면).
// FIRST는 시작 정점 번호, COUNT는 읽을 정점 개수다. 바이트 단위가 아니다.
// constexpr: 여기서는 컴파일 때 결정할 수 있는 고정값.
// 한 VBO가 물체 하나를 뜻하지 않는다. 범위를 골라 읽으면 여러 도형을 담을 수 있다.
//
// vector<GLfloat> positions, colors: 크기를 늘려 가며 숫자를 담는 배열.
// positions에는 x,y,z,x,y,z,... 순서로 숫자가 연속 저장된다.
// colors에는 r,g,b,r,g,b,... 순서로 저장된다.
// AddVertex의 insert(end(),{...})는 배열 끝에 숫자 세 개를 붙이는 C++ 코드다.
// vector&로 받으므로 복사본이 아니라 호출한 쪽의 원래 배열을 수정한다.
// const glm::vec3&는 벡터를 복사하지 않고 읽기만 하겠다는 매개변수 형태다.
//
// glBufferData(...,positions.size()*sizeof(GLfloat),positions.data(),...):
//   size()=float 개수, sizeof(GLfloat)=하나의 바이트 크기, data()=자료 시작 주소.
//   sizeof(positions)는 vector 객체 자체 크기이므로 전체 자료 크기로 쓰면 안 된다.
// vbo[0]에는 위치, vbo[1]에는 색. VAO는 각 자료를 어떻게 읽을지 기억한다.
// glVertexAttribPointer의 0/1이 GLSL의 location=0/1에 연결된다.
// GL_STATIC_DRAW여도 물체는 움직일 수 있다. 원본 정점 대신 model을 바꾸기 때문.
//
// [18-05 설명: 공 표면을 작은 삼각형으로 만들기]
// 먼저 이해할 것: 지구본의 위도/경도 칸마다 삼각형 두 개를 붙인다고 생각하면 된다.
// 현재 OpenGL 3.3 Core에는 glDrawSphere 같은 구 전용 내장 그리기 함수가 없다.
// 이 코드에서는 작은 삼각형을 많이 붙여 구처럼 보이는 표면을 직접 만든다.
// 이런 정점/삼각형 묶음을 '메시(mesh)'라고 부른다.
// SPHERE_STACKS=20: 남극에서 북극으로 20칸.
// SPHERE_SLICES=32: 둘레를 32칸.
// 위도/경도 한 칸의 네 모서리를 구하고 삼각형 두 개로 나눈다.
// 따라서 저장하는 정점 항목 = 20*32*2*3 = 3840개.
// 극점에서는 점들이 모여 일부 삼각형이 퇴화하지만 저장 개수는 동일하다.
//
// phi는 아래/위 각도(-PI/2~PI/2), theta는 둘레 각도(0~2*PI).
// point(phi,theta)의 계산:
//   y = sin(phi)              : 그 점의 높이.
//   cos(phi)                  : 그 높이에서 잘라 본 원의 반지름.
//   x = cos(phi)*cos(theta)   : 그 원 위 점의 X.
//   z = cos(phi)*sin(theta)   : 그 원 위 점의 Z.
// phi=0이면 적도: y=0, 원 반지름=1.
// phi=PI/2이면 북극: y=1, 원 반지름=0.
// 결과는 원점 중심, 반지름 1인 구. 실제 물체 크기는 나중에 scale로 조절한다.
// auto point=[](...){...}; 는 이름 대신 변수에 담은 C++ 람다 함수다.
// p00/p01/p10/p11은 한 칸의 모서리 4개. AddTriangle 두 번으로 면을 채운다.
// 구를 매끄럽게 하려면 STACKS/SLICES를 늘린다. 계산/저장량도 늘어난다.
//
// [18-06 설명: 원 둘레 점을 만들고 선으로 잇기]
// 먼저 이해할 것: 여기는 궤도 선의 모양만 준비한다. 행성을 움직이는 계산은 18-14에 따로 있다.
// 원 둘레의 점: (cos(angle),sin(angle)). 반지름 1인 원의 공식이다.
// XZ 원: (cos(angle),0,sin(angle)) -> Y가 0이므로 바닥 방향에 놓인 원.
// XY 원: (cos(angle),sin(angle),0) -> Z가 0인 평면의 원.
// angle=2*PI*i/128: 한 바퀴를 128등분해서 점들을 만든다.
// GL_LINE_LOOP: 점을 순서대로 잇고 마지막 점과 첫 점까지 연결한다.
// GL_LINES처럼 두 개씩 따로 연결하는 방식과 다르다.
// 원도 처음에 한 번만 생성. 위치/기울기/반지름은 model로 바꾼다.
// 뒤의 screenBasis나 달 위치 계산은 원을 만드는 코드가 아니라 배치/운동 코드다.
//
// [18-07 설명: 구 하나의 자료로 별과 행성과 달을 그리기]
// 먼저 이해할 것: DrawSphere는 이번 위치와 크기와 색을 적용해 공 하나를 그리는 사용자 함수다.
// DrawSphere(model,color)의 내부 순서:
//   1) glUniformMatrix4fv로 이번 물체의 model 전달.
//   2) SetObjectColor로 이번 물체의 색 전달.
//   3) glDrawArrays(GL_TRIANGLES,SPHERE_FIRST,SPHERE_COUNT).
// 같은 정점을 읽어도 행렬이 다르면 화면의 다른 위치/크기로 나온다.
// 중앙별: T(sceneOffset)*S(centerScale).
// 행성:   T(planetPositions[i])*S(0.22).
// 달:     T(moonPosition)*S(0.095).
// T*S는 정점에 오른쪽부터 적용: 원래 구를 작게 만든 뒤 원하는 곳으로 이동.
// scale을 바꾼다고 중심 위치까지 같이 축소되지 않게 이 순서로 쓴다.
// 이 코드의 행성/달에는 별도 자전용 회전 행렬이 없다. 중심 위치가 공전한다.
//
// [18-08 설명: 흰색 구에 물체별 색 입히기]
// 먼저 이해할 것: 구의 색 자료는 흰색으로 두고, 그리기 직전에 보낼 objectColor로 색을 정한다.
// 이전: out_Color=vColor;
// 이번: uniform vec3 objectColor; 그리고 out_Color=vColor*objectColor;
// vec3끼리의 이 곱은 성분별 곱: (r1*r2,g1*g2,b1*b2).
// 구와 원의 정점 색을 흰색(1,1,1)으로 만들었기 때문에:
//   흰색 * 빨강 = 빨강, 흰색 * 파랑 = 파랑.
// 물체별 색만 uniform으로 바꾸면 색 VBO를 다시 복사할 필요가 없다.
// SetObjectColor는 glGetUniformLocation으로 objectColor 위치를 찾고
// glUniform3fv로 float 성분 3개를 전달한다. 현재 프로그램 선택은 DrawScene에서 한다.
// fragment.glsl은 그대로: FragColor=vec4(out_Color,1.0);
// 중앙별 색이 밝아도 실제 빛을 내서 행성을 비추는 조명 계산은 없다.
//
// [18-09 설명: 한번 눌러 설정 바꾸기]
// 먼저 이해할 것: 콜백은 기능 스위치만 바꾼다. 실제 위치나 크기는 다음 함수들이 그 상태를 보고 계산한다.
// KeyCallback은 GLFW가 값을 채워 호출하는 사용자 정의 함수다.
// glfwSetKeyCallback은 그 함수를 처음 한번 등록. PollEvents는 매번 이벤트 처리.
// action!=GLFW_PRESS면 반환하므로 떼짐/자동 반복 이벤트는 이 함수에서 무시한다.
// Q / ESC: 종료. Q는 콜백, ESC는 InputProcess에서 검사.
// P: 원근/직교 전환. 14번의 사각뿔 선택 키와 뜻이 다르다.
// M: 면 채우기/와이어프레임 전환.
// 1: 큰 행성 궤도의 반지름이 늘었다 줄었다 하는 기능.
// 2: 중앙별 크기와 색이 주기적으로 바뀌는 기능.
// 3: 달이 행성 주위를 도는 기능.
// 행성 자체의 공전은 시작부터 계속되고, 이 코드에 행성 공전 정지 키는 없다.
//
// [18-10 설명: 시간이 지나면 공전각 늘리기]
// 먼저 이해할 것: 여기서는 아직 화면의 위치를 구하지 않는다. 원을 얼마나 돌았는지 각도만 늘린다.
// now=glfwGetTime(): 현재 타이머 초.
// previousFrameTime==0이면 첫 갱신으로 보고 dt=0, 아니면 이전 시간과 차이를 구함.
// dt 최대값은 0.05초. 긴 정지 뒤 큰 점프를 막지만 버린 시간은 복구하지 않는다.
// 실제 1초를 0.05로 줄이면 그 프레임은 0.05초만큼만 이동/회전한다.
// deltaTime이라 괜찮은 것이 아니라 실제 시간보다 적게 진행시키는 선택이다.
// animationTime은 매 프레임 dt만큼 증가. 1번 기능이 꺼져도 시간은 계속 흐름.
// centerPulseTime은 2번 기능이 켜진 동안만 증가.
//
// planetAngle[i] += PLANET_ORBIT_SPEED[i]*dt;
//   행성의 원 위 위치를 결정할 각도 증가. 속도 단위는 라디안/초.
//   0.70,0.48,0.34라서 행성마다 한 바퀴 도는 시간이 다르다.
// 달 기능이 켜지면 moonAngle은 (1.8+0.35*i)*dt, moonPathRotation은 0.45*dt 증가.
// 주의: 이번 planetAngle/moonAngle/moonPathRotation은 라디안이다.
// PLANET_TILT의 0,45,-45는 도 단위라서 glm::radians로 바꿔 쓴다.
// 14번의 angleX/Y처럼 모든 각도가 도 단위인 것이 아니다.
//
// [18-11 설명: 키를 누르는 동안 전체 장면 옮기기]
// 먼저 이해할 것: sceneOffset은 별과 행성과 궤도에 함께 적용할 공통 이동량이다.
// Pressed(window,key): 눌렸으면 1.0, 아니면 0.0.
// D-A: D만 누르면 +1, A만 누르면 -1, 둘 다/둘 다 아님이면 0.
// X 이동: D-A + 오른쪽-왼쪽. Y 이동: W-S + 위-아래.
// Z 증가: 숫자패드 + 또는 Shift와 = 키 조합. Z 감소: 숫자패드 - 또는 - 키.
// 길이가 1보다 큰 이동벡터는 normalize로 길이를 1로 만든다.
//   (1,1)은 길이 sqrt(2). 정규화하면 약(.707,.707), 길이 1.
//   대각선이나 중복 키 입력으로 속력이 과하게 커지는 것을 제한한다.
// sceneOffset += fullMoveDirection*1.5f*dt;
//   초당 1.5 좌표 단위. 중앙별/궤도/행성/달에 모두 전달할 공통 이동량을 바꾼다.
//   카메라를 움직이는 것이 아니다. 월드 XYZ 방향으로 장면을 옮긴다.
// 달은 최종 행성 위치를 통해 sceneOffset을 이미 받으므로 또 더하면 이중 이동이다.
//
// [18-12 설명: 어디서 보고 어느 범위를 화면에 담는가]
// 먼저 이해할 것: 카메라는 고정해 두고, P로 멀면 작아지는 원근과 크기가 유지되는 직교를 바꾼다.
// 창 크기 콜백의 glViewport(0,0,width,height)가 전체 프레임버퍼를 사용하게 한다.
// 뷰포트는 도형 크기를 재는 사각형이 아니다. 장면을 화면 어디에 놓을지 정한다.
// 18번 DrawScene에는 중앙 정사각형으로 뷰포트를 바꾸는 코드가 없다.
// 대신 projection에 창 비율을 반영하여 물체가 가로/세로로 늘어나지 않게 한다.
//
// aspect=화면가로/화면세로. float끼리 나누어 소수 비율을 유지한다.
// 원근: perspective(radians(45),aspect,0.1,100).
//   세로 시야각 45도. 멀어지면 작아지는 투영.
// 직교: 멀어져도 같은 크기의 물체는 같은 크기로 투영.
//   가로로 긴 창은 X 범위를 -3.6*aspect~+3.6*aspect로 넓힌다.
//   세로로 긴 창은 Y 범위를 -3.6/aspect~+3.6/aspect로 넓힌다.
//   16:9이면 X=-6.4~6.4, Y=-3.6~3.6. 화면과 투영 범위의 비율을 맞춘 것.
// near/far=0.1/100은 고정이다. 위 코드 주석과 달리 창 크기로 깊이 범위를 바꾸지 않음.
//
// cameraPosition=(0,3.5,8.5). lookAt(카메라위치,원점,월드위쪽Y).
// 위쪽/앞쪽에서 원점을 바라본다. sceneOffset이 움직여도 목표점은 계속 원점이다.
// view/projection은 한 프레임의 모든 물체가 공통 사용하므로 먼저 한번 전달한다.
// model과 색은 물체마다 달라서 draw 전에 계속 교체한다.
//
// [18-13 설명: sin으로 크기와 색을 부드럽게 반복 변화]
// 먼저 이해할 것: sin이 위아래로 반복하는 숫자를 주면, 그 숫자를 크기와 색을 섞는 비율로 사용한다.
// sin(시간*속도)를 쓰면 시간이 흐를 때 값이 부드럽게 오르내린다.
// orbitScale=1+0.28*sin(animationTime*1.2): 최소 .72, 최대 1.28.
//   행성 궤도 선과 행성 중심 위치의 반지름을 같은 배율로 바꾼다.
//   행성 구 자체의 크기 .22와 달-행성 거리 .34는 이 배율로 바꾸지 않는다.
//
// t=.5+.5*sin(centerPulseTime*2): sin의 -1~1을 0~1로 바꾼 값.
// centerScale=.46+.12*t: 중앙별 반지름이 .46~.58 사이를 오간다.
// glm::mix(A,B,t)=A*(1-t)+B*t: 두 색 사이를 섞는다.
//   t=0이면 A, t=1이면 B, t=.5면 두 색의 중간.
// 같은 t로 크기와 색을 바꾸므로 함께 커지고 밝은 쪽 색으로 변한다.
//
// [18-14 설명: 각도를 원 위의 실제 위치로 바꾸기]
// 먼저 이해할 것: 시간 -> 각도(18-10) -> 원 위 위치(여기) -> 구 그리기(18-07) 순서다.
// radius=PLANET_ORBIT_RADIUS[i]*orbitScale;
// localPosition=(radius*cos(angle),0,radius*sin(angle));
//   angle=0: (r,0,0), PI/2: (0,0,r), PI: (-r,0,0), 3PI/2: (0,0,-r).
//   각도가 증가하면 위치가 원을 따라 바뀐다. 이것이 공전이다.
// plane=Z축으로 PLANET_TILT[i]만큼 돌리는 행렬. 궤도면의 기울기를 정한다.
// planetPositions[i]=sceneOffset + plane*localPosition;
// 읽는 순서: 원 위 점 계산 -> 궤도 기울기 적용 -> 장면 전체 이동 더하기.
//
// 첫 번째 행성 예(궤도 배율=1, 기울기=0):
//   angle=0이면 중심 기준 (1.35,0,0).
//   sceneOffset=(1,0,0)이면 최종 (2.35,0,0).
//   다음 프레임 angle이 조금 증가하면 cos/sin 결과가 바뀌어 원을 따라 움직인다.
// planetModel=T(계산한 위치)*S(.22) -> DrawSphere로 그린다.
//
// 궤도 선의 model도 T(sceneOffset)*R(기울기)*S(radius)다.
// 정점에는 크기 -> 기울기 -> 이동 순서로 적용된다.
// 선과 행성에 같은 반지름/기울기/이동을 써서 둘이 일치하는 것이다.
// OpenGL이 선을 보고 행성을 따라가게 만드는 기능은 없다.
//
// [18-15 설명: 달 위치는 행성 위치에 조금 더한 것]
// 먼저 이해할 것: 달 위치 = 행성 위치 + 행성에서 떨어진 방향과 거리. 그래서 행성을 따라간다.
// moonPosition=planetPositions[i] + MOON_ORBIT_RADIUS*screenMoonOffset;
// 뜻: 달 위치 = 행성 위치 + 행성으로부터 떨어진 방향/거리.
// 예: 행성 위치가 (2,0,0), 상대 이동이 (.34,0,0)이면 달 위치는 (2.34,0,0).
// 행성이 (3,0,0)으로 가면 같은 상대 이동의 달은 (3.34,0,0)이 된다.
// 그래서 행성이 움직이면 달도 자동으로 따라간다.
// 3번을 꺼도 행성을 따라가는 이동은 남는다. 행성 주위의 상대 공전만 멈추는 구조.
// MOON_ORBIT_RADIUS=.34는 행성-달 중심 거리, scale .095는 달 자체 반지름.
// 궤도 반지름과 물체 반지름을 혼동하지 말 것.
//
// [18-16 설명: 달 궤도 방향을 카메라 방향에 맞추고 눕히기]
// 먼저 이해할 것: 어려우면 먼저 18-15의 덧셈을 이해한 뒤, 상대 방향을 어떻게 만드는지 읽는다.
// 카메라가 비스듬히 있어 월드 Y와 화면 위쪽은 같지 않다.
// cameraForward=normalize(원점-cameraPosition): 카메라가 바라보는 방향.
// cameraRight=normalize(cross(cameraForward,월드Y)): 카메라 오른쪽 방향.
// cameraUp=normalize(cross(cameraRight,cameraForward)): 카메라 위쪽 방향.
// cross(A,B)는 두 방향에 수직인 방향을 구하는 외적. 순서를 바꾸면 부호도 바뀐다.
// normalize는 방향을 유지하고 길이만 1로 맞춘다.
//
// GLM 행렬의 [0],[1],[2]는 여기서 각 열이다.
// screenBasis의 열에 오른쪽, 위쪽, -바라보는방향을 넣는다.
// 이 행렬을 (x,y,z)에 곱하면:
//   x*카메라오른쪽 + y*카메라위쪽 + z*카메라뒤쪽 이라는 월드 방향이 나온다.
// 물체 방향을 카메라 기준에 맞추는 행렬이지, 카메라 자체를 옮기는 view는 아니다.
//
// 달의 상대 위치 계산 순서:
// 1) (cos(phase),sin(phase),0): XY 원 위의 점.
// 2) moonTilt=Rx(90도): 그 원을 깊이 방향으로 눕힘.
// 3) screenBasis: 눕힌 방향을 카메라 기준의 월드 방향으로 바꿈.
// 4) .34를 곱해 행성과의 거리 조절.
// 5) 행성 위치를 더해서 최종 달 위치 완성.
// vec4(...,0)는 상대 이동 벡터라는 뜻. 이동 행렬의 평행이동 성분을 받지 않게 한다.
// 최종 위치는 5번에서 직접 더한다.
//
// 달 궤도 선 행렬:
//   T(행성위치)*screenBasis*Rx(90도)*Rz(moonPathRotation)*S(.34).
// 오른쪽부터: 원 크기 -> 원 안에서 회전 -> 눕히기 -> 방향 맞추기 -> 행성에 배치.
//
// [18-17 설명: 주석 표현과 실제 실행이 다른 부분]
// 먼저 이해할 것: 화면 평행이라는 기존 주석과 달리 추가 회전이 있다. 기능을 끌 때 값이 튀는 이유도 여기서 확인.
// '달 궤도가 화면에 평행'이라는 주석이 있지만 Rx(90도)가 추가되어 최종 평면은 다르다.
// screenBasis만 XY 원에 적용하면 화면 평행, 현재는 90도 눕히기가 함께 적용된다.
// moonPathRotation의 Rz는 XY 원을 그 평면 안에서 돌린다.
// 따라서 원의 궤도면을 새 방향으로 기울이는 회전이 아니다.
// 이상적인 원은 모양이 같고, 128각형으로 만든 정점 배치만 돌아간다.
//
// phase=moonAngle+(moonOrbitAnimation ? moonPathRotation : 0);
// 3번을 끄면 두 번째 각도 항이 갑자기 빠진다. 켜면 다시 들어간다.
// 그래서 현재 위치에서 부드럽게 멈추는 대신 켜고 끌 때 달 위치가 튈 수 있다.
// 두 번째/세 번째 달은 초기 moonPathRotation도 1.3/2.6이라 처음 켤 때부터 차이가 난다.
// OpenGL 오류가 아니라 이 조건식의 결과다. 현재 실행 코드는 그대로 둔 설명이다.
//
// 1번 끄기: 현재 궤도 크기에 정지가 아니라 배율 1로 복귀.
//   animationTime은 계속 증가하므로 다시 켜면 현재 전체 시간의 사인값을 사용.
// 2번 끄기: 중앙별 크기 .52와 기본색으로 복귀. 별용 시간은 꺼진 동안 멈춤.
//   다시 켜면 저장된 별용 시간부터 이어가지만 기본값에서 전환하며 튈 수 있다.
// 세 기능 모두 '모든 현재 값을 그대로 일시 정지'하는 기능은 아니다.
//
// [18-18 설명: DrawScene에서 무엇을 먼저 준비하고 그리는가]
// 먼저 이해할 것: 위치 계산과 실제 draw 호출을 구분한다. 위치를 계산했다고 그 물체가 그려진 것은 아니다.
// 1) 전체 색/깊이 지우기 -> 셰이더 선택 -> 선/면 표시 설정.
// 2) projection/view 계산 후 셰이더에 전달 -> VAO 선택.
// 3) 궤도 배율, 중앙별 크기/색, screenBasis 계산.
// 4) 행성 궤도 선 3개 그리기.
// 5) 행성 위치 3개 계산(아직 행성을 그린 것은 아님).
// 6) 각 행성 위치에 달 궤도 선 3개 그리기.
// 7) 중앙별 그리기 -> 행성과 달을 각각 3개씩 그리기.
// 총 draw 호출은 선 6번 + 구 7번 = 13번이다.
// 같은 프로그램/VAO를 사용하고 draw 직전 model과 색만 교체한다.
// 나중에 model을 바꿔도 앞서 제출한 그리기에 소급 적용되지는 않는다.
//
// 깊이 검사(GL_DEPTH_TEST): 같은 화면 위치에 겹친 것들의 깊이를 비교한다.
// 뒷면 제거(GL_CULL_FACE,GL_BACK): 삼각형의 감김 방향을 기준으로 뒷면을 제외한다.
//   다른 물체 뒤에 가려졌는지 판단하는 기능과는 다르다.
// 14번에는 없던 뒷면 제거가 이번에는 켜져 있다.
// M으로 와이어프레임을 켜도 뒷면 제거는 유지되어 뒤쪽 삼각형 선은 제거될 수 있다.
// 궤도 선은 삼각형 뒷면 제거 대상이 아니지만 깊이 검사는 받는다.
// 불투명 면의 깊이 검사/기록이 올바르면 꼭 선을 먼저 그려야만 가려지는 것은 아니다.
// 현재는 선 먼저, 구 나중 순서이고 뒤쪽 선 부분은 앞쪽 구에 가려진다.
//
// [18-19 설명: C++에서 GLSL을 거쳐 화면에 나오는 길]
// 먼저 이해할 것: 행성 하나를 끝까지 따라가는 예다. 본문 DrawSphere와 함께 읽으면 연결이 보인다.
// InputProcess: 각도 += 속도*dt.
// DrawScene: cos/sin으로 원 위 위치 계산 -> 기울이기 -> sceneOffset 더하기.
// model=T(그 위치)*S(.22) -> DrawSphere(model,행성색).
// DrawSphere: model과 objectColor uniform 전달 -> 구 정점 범위 draw.
// 위치 VBO -> VAO location 0 -> GLSL vPosition.
// 색 VBO(흰색) -> VAO location 1 -> GLSL vColor.
// vertex.glsl:
//   gl_Position=projection*view*model*vec4(vPosition,1.0);
//   out_Color=vColor*objectColor;
// 정점에 실제 적용: 크기 변경 -> 월드 위치로 이동 -> 카메라 기준 변환 -> 투영.
// gl_Position은 아직 픽셀 좌표가 아닌 클립 좌표다.
// 이후 OpenGL이 클리핑/w 나눗셈/뷰포트 변환으로 화면 좌표를 구한다.
// 삼각형을 화면에 채우며 색을 보간 -> fragment.glsl이 RGBA 색 출력.
// 깊이 검사 등을 거쳐 색 버퍼에 반영 -> SwapBuffers로 화면 표시.
// GPU가 행성/달의 관계를 아는 것이 아니다. C++가 계산한 행렬/색을 받아 그릴 뿐이다.
//
// [18-20 설명: 시험에서 기능별로 수정할 곳]
// 먼저 이해할 것: 원하는 변화가 속도인지, 거리인지, 물체 크기인지 구분해서 해당 값을 찾는다.
// 행성 공전 속도: PLANET_ORBIT_SPEED. 단위는 라디안/초.
// 행성 궤도 크기: PLANET_ORBIT_RADIUS. 물체 반지름 .22와 다름.
// 행성 궤도 기울기: PLANET_TILT. 도 단위, 현재 Z축 기준으로 기울임.
// 행성 크기: planetModel의 scale(.22). 행성 색: PLANET_COLOR.
// 달-행성 거리: MOON_ORBIT_RADIUS. 달 크기: moonModel의 scale(.095).
// 달 속도: InputProcess의 1.8+.35*i, 그리고 실제 phase에 더해지는 .45도 고려.
// 달 색: MOON_COLOR. 달 위치 기준: planetPositions를 더하는 부분.
// 중앙별 기본 크기/색: centerScale/centerColor 조건식의 꺼짐 쪽 값.
// 궤도 크기 변화 폭: .28, 변화 속도: animationTime에 곱한 1.2.
// 중앙별 변화 폭: .12, 최소 크기: .46, 변화 속도: centerPulseTime에 곱한 2.
// 전체 이동 속도: sceneOffset 갱신의 1.5. 키 배치: KeyCallback/Pressed 호출.
// 카메라 위치: cameraPosition. 바라볼 곳: lookAt 두 번째 인수.
// 화면에 담을 범위: perspective 시야각 / ortho의 3.6과 aspect.
// 구 매끄러움: SPHERE_STACKS/SLICES. 원 매끄러움: CIRCLE_SEGMENTS.
// 배경색: glClearColor. 궤도 선 색: 각 궤도 draw 직전 SetObjectColor.
// 물체 하나 더: 위치/크기로 model 만들기 -> DrawSphere(model,color) 호출.
//   기존 3개 행성 배열을 4개로 늘릴 때는 관련 배열과 모든 for의 범위도 같이 확인.
// 기존 구 데이터를 그대로 쓰면 물체를 추가해도 구 VBO를 다시 만들 필요는 없다.
//
// 읽는 순서 추천: DrawSphere -> 행성 위치 계산 -> 달 위치의 덧셈
// -> 시간에 따른 각도 변화 -> 마지막으로 구 생성과 screenBasis의 수학.
// ============================================================================
