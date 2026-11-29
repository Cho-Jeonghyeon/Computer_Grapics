#define NOMINMAX
#include <Windows.h>
#include <gl/glew.h>
#include <gl/glfw3.h>
#include <gl/glm/glm.hpp>
#include <gl/glm/gtc/matrix_transform.hpp>
#include <algorithm>
#include <cmath>
#include <iostream>
#include <fstream>
#include <sstream>
#include <filesystem>

#define WIDTH 1920
#define HEIGHT 1080

using namespace std;

GLuint shaderProgramID = 0;
GLuint vao = 0, vbo[2] = {};
int screenWidth = WIDTH, screenHeight = HEIGHT;

// [19-01: 탱크와 부품, 카메라의 상태 기억] -> 맨 아래 같은 번호 설명 참고.
glm::vec3 tankPosition(0.0f, 0.0f, 0.0f);
float tankHeading = 0.0f;
float turretAngle = 0.0f;
float barrelAngle[2] = { 0.0f, 0.0f };
float flagAngle[2] = { 0.0f, 0.0f };
float turretSwap = 0.0f;
float animationTime = 0.0f;
float cameraMoveX = 0.0f, cameraMoveZ = 0.0f;
float cameraYaw = 0.0f, cameraOrbit = 0.0f;
float previousFrameTime = 0.0f;
bool treadAnimation = false, turretAnimation = false, swapAnimation = false;
bool barrelAnimation = false, flagAnimation = false;
bool cameraYawAnimation = false, cameraOrbitAnimation = false;
bool reverseYaw = false, reverseOrbit = false;
int colorSet = 0;
bool resetRequested = false;


void InputProcess(GLFWwindow* window);
void DrawScene();

//--- 셰이더 파일 읽기, 컴파일, 프로그램 연결
// [19-02: 기존 셰이더 준비 - 14번과 같은 흐름] -> 맨 아래 같은 번호 설명 참고.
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

//--- 육면체의 여섯 면을 각각 삼각형 두 개로 구성한다.
// [19-02: 기본 큐브 하나 준비 - 면마다 다른 색이 남아 있음] -> 맨 아래 같은 번호 설명 참고.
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
        {-0.5f,-0.5f,-0.5f}, { 0.5f,-0.5f, 0.5f}, {-0.5f,-0.5f, 0.5f}
    };
    const GLfloat faceColors[6][3] = {
        {1.0f, 0.2f, 0.2f}, {0.2f, 1.0f, 1.0f},
        {0.2f, 0.8f, 0.2f}, {0.2f, 0.4f, 1.0f},
        {1.0f, 0.8f, 0.2f}, {0.8f, 0.2f, 1.0f}
    };
    GLfloat colors[36][3];
    for (int i = 0; i < 36; ++i)
        for (int j = 0; j < 3; ++j)
            colors[i][j] = faceColors[i / 6][j];

    glGenVertexArrays(1, &vao);
    glBindVertexArray(vao);
    glGenBuffers(2, vbo);

    //--- 위치와 색상을 각각의 VBO에 저장한다.
    glBindBuffer(GL_ARRAY_BUFFER, vbo[0]);
    glBufferData(GL_ARRAY_BUFFER, sizeof(positions), positions, GL_STATIC_DRAW);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 0, nullptr);
    glEnableVertexAttribArray(0);

    glBindBuffer(GL_ARRAY_BUFFER, vbo[1]);
    glBufferData(GL_ARRAY_BUFFER, sizeof(colors), colors, GL_STATIC_DRAW);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 0, nullptr);
    glEnableVertexAttribArray(1);
}

// [19-03: 같은 큐브를 부품별 행렬과 색으로 그리기 / GLSL은 19-14] -> 맨 아래 같은 번호 설명 참고.
void DrawCube(const glm::mat4& model, const glm::vec3& tint)
{
    glUniformMatrix4fv(glGetUniformLocation(shaderProgramID, "model"), 1, GL_FALSE, &model[0][0]);
    glUniform3fv(glGetUniformLocation(shaderProgramID, "objectColor"), 1, &tint[0]);
    glDrawArrays(GL_TRIANGLES, 0, 36);
}

// [19-03: 눌림 상태를 1 또는 0으로 바꾸는 도우미] -> 맨 아래 같은 번호 설명 참고.
float KeyDown(GLFWwindow* window, int key)
{
    return glfwGetKey(window, key) == GLFW_PRESS ? 1.0f : 0.0f;
}

//--- 카메라 위치와 시선을 계산해 제자리 회전과 공전을 나눈다.
// [19-04: 카메라 위치를 중심 주위로 공전시키기] -> 맨 아래 같은 번호 설명 참고.
glm::mat4 MakeCameraView()
{
    const glm::vec3 target(0.0f, 0.25f, 0.0f);
    glm::vec3 cameraPosition(cameraMoveX, 3.5f, 7.0f + cameraMoveZ);

    //--- 공전은 장면 중심을 기준으로 카메라 위치를 회전한다.
    if (cameraOrbitAnimation) {
        glm::mat4 orbit = glm::rotate(glm::mat4(1.0f), cameraOrbit, glm::vec3(0, 1, 0));
        glm::vec3 fromTarget = cameraPosition - target;
        cameraPosition = target + glm::vec3(orbit * glm::vec4(fromTarget, 0.0f));
    }

    //--- 제자리 회전은 위치를 고정하고 시선 방향을 바꾼다.
    // [19-05: 카메라 위치는 두고 바라보는 방향 돌리기] -> 맨 아래 같은 번호 설명 참고.
    glm::mat4 yaw = glm::rotate(glm::mat4(1.0f), cameraYaw, glm::vec3(0, 1, 0));
    glm::vec3 lookDirection = glm::normalize(target - cameraPosition);
    lookDirection = glm::vec3(yaw * glm::vec4(lookDirection, 0.0f));
    return glm::lookAt(cameraPosition, cameraPosition + lookDirection, glm::vec3(0, 1, 0));
}

void DrawScene()
{
    if (screenWidth <= 0 || screenHeight <= 0) return;
    glClearColor(0.48f, 0.68f, 0.82f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glUseProgram(shaderProgramID);
    glBindVertexArray(vao);

    //--- 카메라의 위치와 바라보는 방향을 나누어 제자리 회전과 공전을 표현한다.
    // [19-06: 공통 카메라와 원근 투영 설정] -> 맨 아래 같은 번호 설명 참고.
    glm::mat4 view = MakeCameraView();
    glm::mat4 projection = glm::perspective(glm::radians(45.0f),
        float(screenWidth) / float(screenHeight), 0.1f, 100.0f);
    glUniformMatrix4fv(glGetUniformLocation(shaderProgramID, "view"), 1, GL_FALSE, &view[0][0]);
    glUniformMatrix4fv(glGetUniformLocation(shaderProgramID, "projection"), 1, GL_FALSE, &projection[0][0]);

    // [19-06: 세 가지 배색 중 부품 색 고르기] -> 맨 아래 같은 번호 설명 참고.
    const glm::vec3 palette[3][5] = {
        { {0.18f,0.22f,0.25f}, {0.28f,0.38f,0.20f}, {0.38f,0.48f,0.24f}, {0.48f,0.55f,0.30f}, {0.85f,0.78f,0.42f} },
        { {0.20f,0.22f,0.30f}, {0.25f,0.32f,0.55f}, {0.35f,0.45f,0.78f}, {0.48f,0.58f,0.88f}, {0.95f,0.80f,0.35f} },
        { {0.24f,0.20f,0.18f}, {0.52f,0.28f,0.18f}, {0.72f,0.40f,0.22f}, {0.85f,0.54f,0.30f}, {0.92f,0.83f,0.55f} }
    };
    const glm::vec3* colors = palette[colorSet];

    //--- 바닥 큐브의 윗면 높이를 y=0으로 두어 탱크가 바닥 위에 놓이게 한다.
    // [19-07: 탱크와 별도로 바닥 그리기] -> 맨 아래 같은 번호 설명 참고.
    glm::mat4 floor = glm::translate(glm::mat4(1.0f), glm::vec3(0, -0.12f, 0));
    floor = glm::scale(floor, glm::vec3(10.0f, 0.2f, 14.0f));
    DrawCube(floor, glm::vec3(0.28f, 0.34f, 0.25f));

    // [19-07: 모든 탱크 부품이 물려받을 위치와 방향] -> 맨 아래 같은 번호 설명 참고.
    glm::mat4 root = glm::translate(glm::mat4(1.0f), tankPosition);
    root = glm::rotate(root, tankHeading, glm::vec3(0, 1, 0));
    // [19-07: 아래 몸체 두 개의 높이 변화] -> 맨 아래 같은 번호 설명 참고.
    float treadHeight = 0.48f + (treadAnimation ? 0.12f * sinf(animationTime * 3.0f) : 0.0f);
    //--- 좌우 두 개의 긴 아래 몸체를 큐브로 만든다.
    for (int side = -1; side <= 1; side += 2) {
        glm::mat4 track = glm::translate(root, glm::vec3(0.58f * side, treadHeight * 0.5f, 0));
        track = glm::scale(track, glm::vec3(0.34f, treadHeight, 1.65f));
        DrawCube(track, colors[0]);
    }

    //--- 중앙 몸체는 y축 회전하고, 위쪽 부품은 그 회전을 이어받는다.
    // [19-08: 중앙 몸체가 회전하면 위쪽 부품도 따라감] -> 맨 아래 같은 번호 설명 참고.
    glm::mat4 center = glm::translate(root, glm::vec3(0, 0.54f, 0));
    center = glm::rotate(center, turretAngle, glm::vec3(0, 1, 0));
    DrawCube(glm::scale(center, glm::vec3(1.05f, 0.42f, 1.45f)), colors[1]);

    // [19-08: 위쪽 부품 두 개의 앞뒤 위치 바꾸기] -> 맨 아래 같은 번호 설명 참고.
    //--- 위쪽 몸체 두 개는 l 애니메이션으로 앞뒤 위치가 교차한다.
    for (int side = 0; side < 2; ++side) {
        float x = side == 0 ? -0.30f : 0.30f;
        float z = (side == 0 ? -0.28f : 0.28f) * (1.0f - 2.0f * turretSwap);
        glm::mat4 upper = glm::translate(center, glm::vec3(x, 0.34f, z));
        DrawCube(glm::scale(upper, glm::vec3(0.52f, 0.30f, 0.72f)), colors[2]);

        //--- 포신 둘은 y축 회전 방향을 반대로 한다.
        // [19-09: 부착점을 기준으로 두 포신 반대 회전] -> 맨 아래 같은 번호 설명 참고.
        glm::mat4 barrel = glm::translate(upper, glm::vec3(0, 0, 0.53f));
        barrel = glm::rotate(barrel, barrelAngle[side], glm::vec3(0, 1, 0));
        barrel = glm::translate(barrel, glm::vec3(0, 0, 0.39f));
        DrawCube(glm::scale(barrel, glm::vec3(0.12f, 0.12f, 0.82f)), colors[3]);

        //--- 깃대와 작은 깃발도 각 상부 몸체에 붙여 x축으로 반대로 흔든다.
        // [19-10: 상부 몸체에 깃대와 깃발 붙이기] -> 맨 아래 같은 번호 설명 참고.
        glm::mat4 pole = glm::translate(upper, glm::vec3(0, 0.30f, -0.20f));
        pole = glm::rotate(pole, flagAngle[side], glm::vec3(1, 0, 0));
        DrawCube(glm::scale(pole, glm::vec3(0.035f, 0.52f, 0.035f)), colors[4]);
        glm::mat4 flag = glm::translate(upper, glm::vec3(0.12f, 0.49f, -0.20f));
        flag = glm::rotate(flag, flagAngle[side], glm::vec3(1, 0, 0));
        DrawCube(glm::scale(flag, glm::vec3(0.25f, 0.15f, 0.035f)), colors[4]);
    }
}

// [19-11: 키 한번 눌러 기능 스위치 바꾸기] -> 맨 아래 같은 번호 설명 참고.
void KeyCallback(GLFWwindow* window, int key, int, int action, int mods)
{
    if (action != GLFW_PRESS) return;
    //--- 콜백은 한 번 누른 명령만 받아 상태를 바꾼다.
    switch (key) {
    case GLFW_KEY_Q: case GLFW_KEY_ESCAPE: glfwSetWindowShouldClose(window, true); break;
    case GLFW_KEY_D: treadAnimation = !treadAnimation; break;
    case GLFW_KEY_T: turretAnimation = !turretAnimation; break;
    case GLFW_KEY_L: swapAnimation = !swapAnimation; break;
    case GLFW_KEY_G: barrelAnimation = !barrelAnimation; break;
    case GLFW_KEY_P: flagAnimation = !flagAnimation; break;
    case GLFW_KEY_O: colorSet = (colorSet + 1) % 3; break;
    case GLFW_KEY_C: resetRequested = true; break;
    //--- x/z와 Shift+x/z로 카메라를 각 축의 양과 음 방향으로 이동한다.
    case GLFW_KEY_X: cameraMoveX = glm::clamp(cameraMoveX + (((mods & GLFW_MOD_SHIFT) != 0) ? -0.5f : 0.5f), -5.0f, 5.0f); break;
    case GLFW_KEY_Z: cameraMoveZ = glm::clamp(cameraMoveZ + (((mods & GLFW_MOD_SHIFT) != 0) ? -0.5f : 0.5f), -3.0f, 10.0f); break;
    //--- y는 제자리 회전, r는 장면 중심 공전을 켜고 끄는다.
    case GLFW_KEY_Y: cameraYawAnimation = !cameraYawAnimation; reverseYaw = ((mods & GLFW_MOD_SHIFT) != 0); break;
    case GLFW_KEY_R: cameraOrbitAnimation = !cameraOrbitAnimation; reverseOrbit = ((mods & GLFW_MOD_SHIFT) != 0); break;
    }
}

// [19-12: 매 프레임 시간, 탱크 이동, 부품 각도 갱신] -> 맨 아래 같은 번호 설명 참고.
void InputProcess(GLFWwindow* window)
{
    //--- 시간 차이를 이용해 프레임 속도에 따른 차이를 줄인다.
    float now = float(glfwGetTime());
    float dt = previousFrameTime == 0.0f ? 0.0f : min(now - previousFrameTime, 0.05f);
    previousFrameTime = now;
    animationTime += dt;

    //--- 방향키를 계속 확인해 탱크를 xz 평면에서 움직인다.
    // [19-12: 방향키로 이동하고 진행 방향으로 탱크 돌리기] -> 맨 아래 같은 번호 설명 참고.
    glm::vec2 move(KeyDown(window, GLFW_KEY_RIGHT) - KeyDown(window, GLFW_KEY_LEFT),
        KeyDown(window, GLFW_KEY_DOWN) - KeyDown(window, GLFW_KEY_UP));
    if (glm::length(move) > 1.0f) move = glm::normalize(move);
    if (glm::length(move) > 0.0f) {
        tankPosition.x += move.x * 2.0f * dt;
        tankPosition.z += move.y * 2.0f * dt;
        tankHeading = atan2f(move.x, move.y);
    }
    tankPosition.x = glm::clamp(tankPosition.x, -4.0f, 4.0f);
    tankPosition.z = glm::clamp(tankPosition.z, -5.5f, 5.5f);

    //--- 켜진 부품 애니메이션만 갱신하고 좌우 부품은 반대로 움직인다.
    // [19-12: 켜진 부품 각도와 위치 교환 정도 갱신] -> 맨 아래 같은 번호 설명 참고.
    if (turretAnimation) turretAngle += 0.8f * dt;
    if (barrelAnimation) { barrelAngle[0] += 0.8f * dt; barrelAngle[1] -= 0.8f * dt; }
    if (flagAnimation) { flagAngle[0] += 1.2f * dt; flagAngle[1] -= 1.2f * dt; }
    turretSwap = swapAnimation ? min(1.0f, turretSwap + dt) : max(0.0f, turretSwap - dt);
    //--- 카메라도 독립된 각도로 움직여 탱크와 분리해 본다.
    if (cameraYawAnimation) cameraYaw += (reverseYaw ? -1.0f : 1.0f) * 0.7f * dt;
    if (cameraOrbitAnimation) cameraOrbit += (reverseOrbit ? -1.0f : 1.0f) * 0.5f * dt;

    // [19-13: 초기화와 기능을 껐을 때 실제 동작] -> 맨 아래 같은 번호 설명 참고.
    if (resetRequested) {
        //--- c를 누르면 위치와 회전, 애니메이션, 색을 초기화한다.
        tankPosition = glm::vec3(0.0f);
        tankHeading = turretAngle = turretSwap = cameraYaw = cameraOrbit = 0.0f;
        cameraMoveX = cameraMoveZ = 0.0f;
        barrelAngle[0] = barrelAngle[1] = 0.0f;
        flagAngle[0] = flagAngle[1] = 0.0f;
        treadAnimation = turretAnimation = swapAnimation = false;
        barrelAnimation = flagAnimation = false;
        cameraYawAnimation = cameraOrbitAnimation = false;
        reverseYaw = reverseOrbit = false;
        colorSet = 0;
        resetRequested = false;
    }
}

// [19-15: 초기화와 전체 실행 흐름] -> 맨 아래 같은 번호 설명 참고.
int main()
{
    //--- GLFW, OpenGL 컨텍스트, GLEW 초기화
    if (!glfwInit()) return -1;
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    GLFWwindow* window = glfwCreateWindow(WIDTH, HEIGHT, "work_19 - Tank (Arrows, D/T/L/G/P, X/Z, Y/R, O, C)", nullptr, nullptr);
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
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
    glfwSwapInterval(1);
    glfwSetKeyCallback(window, KeyCallback);

    //--- 창 크기가 바뀌면 뷰포트와 투영에 사용할 크기를 갱신한다.
    glfwSetFramebufferSizeCallback(window, [](GLFWwindow*, int width, int height) {
        screenWidth = width;
        screenHeight = height;
        glViewport(0, 0, width, height);
    });
    glfwGetFramebufferSize(window, &screenWidth, &screenHeight);
    glViewport(0, 0, screenWidth, screenHeight);

    //--- 메인 루프
    // [19-15: 이벤트 -> 상태 갱신 -> 그리기 -> 표시] -> 맨 아래 같은 번호 설명 참고.
    while (!glfwWindowShouldClose(window)) {
        glfwPollEvents();
        InputProcess(window);
        DrawScene();
        glfwSwapBuffers(window);
    }
    glDeleteBuffers(2, vbo);
    glDeleteVertexArrays(1, &vao);
    glDeleteProgram(shaderProgramID);
    glfwDestroyWindow(window);
    glfwTerminate();
    return 0;
}


// ============================================================================
// [실습 19 오픈북 참고 노트 - 본문 번호 연결 / 쉬운 설명]
// 본문의 [19-번호: 이름]을 만나면 맨 아래 같은 번호의 설명을 읽는다.
// Ctrl+F에서 19-08처럼 검색하면 해당 본문과 설명을 오갈 수 있다.
// Ctrl+End로 맨 아래 이동. 아래는 설명용 주석이며 실행 코드가 아니다.
//
// 이 실습의 핵심: 큐브 하나를 늘이고 줄여 탱크를 조립하고,
// 부모 부품의 행렬을 자식 부품에 이어 주어 함께 움직이게 한다.
// 14번의 초기화/버퍼/셰이더 준비는 동일. 이제 '부품 간 연결'을 중심으로 읽자.
// 추천 순서: 19-03 DrawCube -> 19-07 root -> 19-08 center/upper
// -> 19-09 포신 -> 19-12 이동/애니메이션 -> 19-04/05 카메라.
//
// 기능별 따라갈 길:
// 방향키: 19-12 위치/방향 변경 -> 19-07 root -> 모든 자식 부품 이동 -> 19-14 GLSL.
// T키: 19-11 스위치 -> 19-12 turretAngle 증가 -> 19-08 center -> 위쪽 부품도 회전.
// G키: 19-11 스위치 -> 19-12 barrelAngle 증가/감소 -> 19-09 포신 회전.
// L키: 19-11 스위치 -> 19-12 turretSwap 변화 -> 19-08 상부 부품 앞뒤 위치 교환.
// Y/R키: 19-11 스위치 -> 19-12 카메라 각도 -> 19-04/05 view -> 전체 장면 관찰 변경.
// ============================================================================
//
// [19-01 설명: 현재 위치, 각도, 기능 스위치를 기억]
// tankPosition: 탱크 전체 위치. tankHeading: 탱크가 향하는 방향(Y축 각도).
// turretAngle: 중앙 몸체가 탱크에 대해 추가로 돌아간 각도.
// barrelAngle[0/1]: 두 포신의 추가 회전각. flagAngle[0/1]: 두 깃대/깃발 각도.
// turretSwap: 위쪽 부품의 앞뒤 위치 교환 정도. 0=원래, 1=교환 완료.
// animationTime: 계속 흐르는 시간. 아래 몸체 높이의 sin 계산에 사용.
// cameraMoveX/Z: 카메라 기본 위치 조절. cameraYaw: 제자리에서 시선 돌리기.
// cameraOrbit: 장면 중심 주위를 도는 카메라 위치 각도.
// bool ...Animation: 그 기능이 켜졌는지. reverseYaw/Orbit: 반대 방향 여부.
// colorSet: 0,1,2 중 현재 배색. resetRequested: C키 초기화 요청.
// 이 실습의 회전 상태는 라디안 단위다. 14번 angleX/Y의 도 단위와 혼동 금지.
// 각도와 스위치는 별개: 각도는 현재 자세, 스위치는 앞으로 더 움직일지 결정.
//
// [19-02 설명: 기존 준비 과정과 큐브 데이터]
// filetobuf/MakeShader/InitShader는 14번에서 배운 읽기/컴파일/링크 과정.
// InitBuffer는 기본 큐브 하나의 정점 항목 36개와 색을 VBO에 넣는다.
// VAO는 위치/색을 float 3개씩 읽게 설정. 위치는 location 0, 색은 location 1.
// 탱크 전용 복잡한 정점 배열은 없다. 같은 큐브를 여러 번 그려 부품을 만든다.
// 이 파일의 faceColors는 모두 흰색이 아니라 면마다 빨강/초록/파랑 등 다른 색이다.
// 그래서 최종 색은 palette에 적힌 색 그대로가 아니라 기존 면 색과 곱한 결과다.
// 18번 구와 20번 흰색 큐브와 다른 점. 19-14의 색 계산 참고.
//
// [19-03 설명: DrawCube와 KeyDown은 우리가 만든 함수]
// DrawCube(model,tint): 이번 부품의 model과 색을 uniform에 보내고 큐브를 한번 그린다.
// model은 어디에 어떤 방향/크기로 놓을지, tint는 기존 정점 색에 곱할 색이다.
// glDrawArrays(GL_TRIANGLES,0,36): 정점 36개 -> 삼각형 12개.
// 실제 그리기 전에 DrawScene이 셰이더 프로그램과 VAO를 선택해 둔다.
// 같은 자료라도 scale을 길쭉하게 하면 포신, 납작하게 하면 몸체, 얇게 하면 깃발.
// 매 프레임 정점 배열을 고치는 것이 아니라 부품별 행렬을 바꿔 사용한다.
// KeyDown(window,key): 누르면 1.0, 아니면 0.0을 반환하는 짧은 사용자 함수.
// 오른쪽-왼쪽처럼 빼면 어느 방향으로 움직일지 +1/0/-1로 표현할 수 있다.
//
// [19-04 설명: 카메라 공전 - 관찰자 위치를 장면 주위로 이동]
// MakeCameraView는 화면을 그리지 않고 view 행렬을 계산해서 반환한다.
// target=(0,.25,0): 바라볼 기준점. 탱크가 이동해도 이 값은 고정이다.
// 기본 카메라 위치=(cameraMoveX,3.5,7+cameraMoveZ).
// cameraOrbitAnimation이 켜졌다면:
//   fromTarget=카메라위치-target;       // 기준점에서 카메라까지의 차이
//   회전된차이=Y축회전*fromTarget;     // 그 차이 벡터를 돌림
//   새카메라위치=target+회전된차이;    // 기준점 기준의 실제 위치로 복원
// 임의의 점 주위를 돌리는 기본 원리: 기준점을 빼고 -> 회전하고 -> 기준점을 더한다.
// vec4(fromTarget,0)는 상대 방향/거리 벡터이므로 이동 성분을 받지 않는다는 뜻.
// 이 카메라 위치가 바뀌므로 같은 탱크를 옆/뒤 등 다른 쪽에서 보게 된다.
// 공전 중 X/Z로 바꾸는 값은 회전 전의 기본 위치다. 회전 후 월드 X/Z와 다를 수 있음.
//
// [19-05 설명: 카메라 제자리 회전 - 위치는 두고 시선만 변경]
// 먼저 lookDirection=normalize(target-cameraPosition)으로 중심을 보는 방향 계산.
// normalize는 방향을 유지하면서 길이만 1로 맞추는 함수다.
// 그 방향을 Y축으로 cameraYaw만큼 돌린다. 카메라 위치 자체는 이 단계에서 안 바꿈.
// lookAt(cameraPosition,cameraPosition+lookDirection,위쪽Y)를 반환한다.
// lookAt의 두 번째 인수는 '방향'이 아니라 '바라볼 점'이라 현재 위치에 방향을 더함.
// cameraYaw=0이면 target을 보는 방향, 값이 바뀌면 중심에서 시선이 빗나갈 수 있다.
// 제자리 회전과 공전을 함께 켜면 먼저 위치를 공전시키고, 그 위치의 시선도 돌린다.
// 물체의 model은 그대로여도 view가 바뀌면 화면에서 보이는 모습은 바뀐다.
//
// [19-06 설명: 공통 카메라/투영과 배색 고르기]
// DrawScene 앞부분은 화면/깊이 지우기 -> 프로그램/VAO 선택으로 14번과 같다.
// view=MakeCameraView(). projection=perspective(45도,가로/세로,.1,100).
// 이번 코드에는 P키 투영 전환이 없다. P는 깃발 애니메이션이며 원근 투영만 사용.
// 창 전체 뷰포트 + projection의 aspect로 비율 유지. 중앙 정사각형 뷰포트가 아니다.
// view/projection은 한 프레임 모든 부품이 공유. model/tint만 DrawCube마다 교체.
// palette[3][5]: 배색 3세트, 각 세트에 부품용 색 5개.
// colors=palette[colorSet]: 현재 선택한 행을 가리킨다.
// colors[0]=아래 몸체, [1]=중앙, [2]=상부, [3]=포신, [4]=깃대/깃발.
// O키가 colorSet을 0->1->2->0으로 바꾸면 다음 프레임에 다른 배색을 사용한다.
//
// [19-07 설명: root는 모든 탱크 부품의 공통 기준]
// 바닥은 단위행렬에서 별도로 만든다. 탱크가 이동해도 바닥은 따라가지 않는다.
// floor=T(0,-.12,0)*S(10,.2,14). 넓고 얇은 큐브다.
// 기존 주석에는 윗면 Y=0이라고 하지만 실제 윗면은 -.12+.2/2=-.02다.
// 탱크 아래 몸체 바닥은 Y=0이므로 .02 차이가 있다. 물리 접촉 계산은 없다.
//
// root=T(tankPosition)*Ry(tankHeading).
// 모든 탱크 부품을 root에서 출발시키므로 탱크 이동/방향 변화가 전체에 전달된다.
// 부품을 각각 단위행렬 I에서 시작하면 서로 연결되지 않고 독립적으로 배치된다.
// '부모 행렬을 이어받는다'는 것은 부모를 기준으로 추가 이동/회전을 곱한다는 뜻이다.
//
// treadHeight=.48+(D기능이켜졌으면 .12*sin(animationTime*3), 아니면 0).
// 높이는 .36~.60을 오간다. 무한궤도가 실제로 순환하는 구현은 아니다.
// side=-1,+1로 왼쪽/오른쪽 두 개를 만든다. X=.58*side로 좌우 배치.
// track=root*T(좌우위치,treadHeight/2,0)*S(.34,treadHeight,1.65).
// 높이를 바꿀 때 중심도 높이/2로 바꾸므로 바닥은 계속 로컬 Y=0에 남는다.
// 중앙 몸체 높이 .54는 이 treadHeight를 따라 변하지 않는다.
//
// [19-08 설명: 중앙 몸체 -> 위쪽 몸체 두 개 연결]
// center=root*T(0,.54,0)*Ry(turretAngle).
// root의 탱크 이동/회전을 물려받은 뒤, 위로 올리고 중앙 몸체의 추가 회전을 적용.
// DrawCube(scale(center,몸체크기),색)로 중앙 몸체를 그린다.
// 중요: glm::scale은 새 행렬을 반환한다. 이 호출은 center 변수 자체를 덮어쓰지 않는다.
// 따라서 자식에게 중앙 몸체의 납작한 크기까지 자동으로 물려주지는 않는다.
//
// 위쪽 몸체: upper=center*T(x,.34,z).
// x는 -.30,+.30으로 좌우 고정. z=(각각 -.28,+.28)*(1-2*turretSwap).
// turretSwap=0 -> z=-.28,+.28.  .5 -> 둘 다 z=0.  1 -> z=+.28,-.28.
// 앞뒤 Z 위치만 교환한다. X 위치까지 서로 바꾸는 것은 아니다.
// upper를 중심으로 포신, 깃대, 깃발이 붙기 때문에 L키 변화에 모두 따라간다.
// 중앙 회전 T를 켜면 upper와 그 아래 모든 부품도 함께 회전한다.
//
// 연결 구조(행렬의 부모 관계):
//   root(탱크 전체) -> 아래 몸체 두 개
//                  -> center(중앙) -> upper 두 개 -> 포신
//                                               -> 깃대
//                                               -> 깃발
// 부품을 조립하는 관계이며 별도의 클래스/포인터 트리를 구현한 것은 아니다.
//
// [19-09 설명: 포신은 회전 기준점을 먼저 정한다]
// barrel=upper*T(0,0,.53)*Ry(barrelAngle[side])*T(0,0,.39).
// 그 다음 S(.12,.12,.82)로 길쭉한 큐브를 그린다.
// 첫 T(.53): upper 기준에서 포신이 돌아갈 기준점을 정함.
// R: 그 기준점에서 포신 방향을 바꿈.
// 두 번째 T(.39): 기준점에서 포신 중심을 앞쪽으로 밀어 긴 막대를 배치.
// 정점 적용은 오른쪽부터: 길쭉한 크기 -> 중심을 .39 앞에 둠 -> 회전 -> 부착점으로 이동
// -> upper의 변환 -> center의 변환 -> root의 변환.
// 단순히 큐브 중심만 회전시키는 것과 달리 부착점 근처를 기준으로 돌게 하는 구조다.
// 길이 .82의 절반은 .41이고 중심 이동은 .39라 기준점 뒤로 약 .02 겹친다.
// barrelAngle[0]은 증가, [1]은 감소하므로 두 포신이 반대 방향으로 돈다.
// 포신 방향 변경은 Y축 회전이다. 위아래 고각 조절(X축 회전)로 구현된 것은 아니다.
//
// [19-10 설명: 깃대와 깃발도 얇은 큐브]
// pole=upper*T(0,.30,-.20)*Rx(flagAngle[side]). 가늘고 긴 크기로 그림.
// flag=upper*T(.12,.49,-.20)*Rx(flagAngle[side]). 얇고 넓은 크기로 그림.
// 두 개 모두 upper를 따라가지만 flag를 pole에서 시작하는 구조는 아니다.
// 같은 각도로 돌더라도 회전 중심이 각자 달라 회전 중 접합이 유지되지 않을 수 있다.
// 하나로 붙어 흔들리게 만들려면 공통 회전 기준 행렬에서 깃대와 깃발을 배치해야 한다.
// 현재 코드는 변경하지 않았고 실제 동작을 설명한 것이다.
// flagAngle은 sin으로 제한하지 않고 계속 증가/감소한다.
// 따라서 기존 '흔든다' 주석과 달리 작은 범위의 왕복 운동이 아니라 연속 회전이다.
//
// [19-11 설명: 콜백 - 키 한번 눌러 스위치/설정 변경]
// GLFW가 key/action/mods 등을 채워 호출. action==PRESS만 처리한다.
// D: 아래 몸체 높이 변화. T: 중앙 몸체 회전. L: 상부 두 부품 앞뒤 위치 교환.
// G: 두 포신 반대 회전. P: 깃대/깃발 반대 회전.
// O: 배색 0/1/2 순환. C: 초기화 요청. Q/ESC: 종료.
// X: 기본 카메라 X+.5, Shift+X: -.5. clamp로 -5~5 범위 제한.
// Z: 기본 카메라 Z 오프셋+.5, Shift+Z: -.5. -3~10 범위 제한.
// X/Z는 콜백 PRESS만 처리하므로 누를 때 한 단계씩, 길게 누른 자동 반복은 무시.
// Y: 카메라 제자리 회전 스위치 반전, 누른 순간 Shift 상태로 방향 결정.
// R: 카메라 공전 스위치 반전, 누른 순간 Shift 상태로 방향 결정.
// Shift+Y/R도 스위치를 반전한다. 실행 중 방향만 바꾸는 별도 명령이 아니다.
//
// [19-12 설명: 매 프레임 이동과 애니메이션 갱신]
// dt=지난 측정 이후 시간(초), 첫 프레임은 0. 최대 .05초로 제한한다.
// 큰 정지 뒤 점프를 줄이지만 초과한 실제 시간은 버려진다. 나중에 따라잡지 않는다.
// animationTime+=dt는 기능이 꺼져 있어도 계속 실행한다.
//
// move=(오른쪽-왼쪽, 아래-위). 여기서 move.y는 월드 Z 이동에 사용한다.
// 길이가 1보다 크면 normalize로 길이 1로 맞춰 대각선이 더 빠르지 않게 한다.
// tankPosition.x+=move.x*2*dt; tankPosition.z+=move.y*2*dt;
//   월드 XZ 평면에서 초당 2단위 이동. 카메라 기준 이동은 아니다.
//   카메라가 회전하면 방향키 오른쪽이 화면 오른쪽과 다르게 보일 수 있다.
// X는 -4~4, Z는 -5.5~5.5로 clamp. 바깥으로 못 가게 좌표값을 잘라 둔다.
//
// tankHeading=atan2f(move.x,move.y): 이동 벡터로 탱크가 바라볼 Y축 각도를 구함.
// +Z로 가면 0, +X면 PI/2, -X면 -PI/2, -Z면 PI 또는 -PI에 해당.
// 일반적으로 atan2(y,x)라고 외웠더라도 여기서는 +Z를 정면으로 두어 이 인수 순서를 씀.
// move가 0이 아니면 즉시 새 각도로 바꿈. 부드러운 방향 보간은 없다.
// 정지 시 heading을 다시 계산하지 않아 마지막 방향을 유지한다.
//
// turretAngle: T 켜짐이면 초당 .8라디안 증가.
// barrelAngle: G 켜짐이면 좌우 각각 +.8,-.8라디안/초.
// flagAngle: P 켜짐이면 좌우 각각 +1.2,-1.2라디안/초.
// 이 세 기능은 끄면 각도 갱신만 멈추므로 현재 부품 각도에 정지한다.
// turretSwap: L 켜짐이면 초당 1 증가(최대1), 꺼지면 초당 1 감소(최소0).
//   켜면 약 1초에 앞뒤 교환, 끄면 약 1초에 원래 자리로 복귀. 자동 왕복은 아니다.
// cameraYaw/Orbit도 켜진 동안만 +/-각속도*dt로 갱신한다.
//
// [19-13 설명: 정지/리셋의 실제 차이]
// Y를 끄면 cameraYaw 갱신만 멈추고, MakeCameraView는 저장 각도를 계속 적용한다.
// R을 끄면 cameraOrbit 갱신도 멈추지만, MakeCameraView의 if도 건너뛴다.
// 따라서 공전 중 현재 위치에 정지하는 게 아니라 회전 전 기본 카메라 위치로 돌아간다.
// R을 다시 켜면 저장된 공전각을 다시 사용해서 위치가 튈 수 있다.
// D를 끄면 현재 높이에 정지가 아니라 기본 .48로 복귀.
// D를 다시 켜면 계속 흐른 animationTime의 sin값을 사용하여 높이가 튈 수 있다.
//
// C는 resetRequested=true만 지정. InputProcess 끝에서 실제 초기화한다.
// 탱크 위치/각도, 부품 각도, 카메라 이동/각도, 기능 스위치, 배색을 원래 값으로.
// 마지막에 resetRequested=false로 요청을 해제해 매 프레임 리셋하지 않게 한다.
// animationTime과 previousFrameTime은 리셋하지 않는다.
// 따라서 C 뒤 D를 다시 켜도 높이 파동이 반드시 시간 0에서 시작하지는 않는다.
//
// [19-14 설명: 한 부품이 GLSL을 거쳐 화면으로 가는 길]
// 예: G키 -> barrelAnimation=true -> InputProcess가 barrelAngle 갱신
// -> DrawScene에서 upper*T*R*T*S로 포신 model 만들기 -> DrawCube(model,colors[3]).
// DrawCube는 model과 objectColor를 uniform으로 보내고 같은 큐브 36정점을 그린다.
// vertex.glsl: gl_Position=projection*view*model*vec4(vPosition,1.0);
//   부품 크기/배치/부모 변환 -> 월드 좌표 -> 카메라 좌표 -> 클립 좌표.
// OpenGL이 클리핑, w 나눗셈, 뷰포트 변환으로 화면 위치를 구한다.
// vertex.glsl: out_Color=vColor*objectColor; 성분별 곱이다.
// 예: 원래 면 색(1,.2,.2)*tint(.2,.5,.8)=(.2,.1,.16).
//   최종 색은 tint(.2,.5,.8) 그대로가 아님. 19번은 면 색이 남아 있기 때문.
// 정점 색 보간 -> fragment.glsl의 FragColor=vec4(out_Color,1.0).
// 깊이 검사 등을 통과한 색이 기록되고 SwapBuffers로 완성 화면을 표시한다.
//
// [19-15 설명: main의 전체 순서와 그리기 횟수]
// 한번: GLFW/컨텍스트/GLEW -> 셰이더 -> 큐브 버퍼 -> 깊이/뒷면 제거 -> 콜백 등록.
// 반복: PollEvents -> InputProcess -> DrawScene -> SwapBuffers.
// DrawScene: 공통 view/projection -> 배색 -> 바닥 -> root -> 아래 몸체
// -> center -> upper 각각 -> 각 upper의 포신/깃대/깃발.
// 바닥1 + 아래몸체2 + 중앙1 + (상부1+포신1+깃대1+깃발1)*2 = 12번 큐브 그리기.
// 깊이 검사는 겹친 표면의 깊이 비교. 뒷면 제거는 삼각형 앞뒤 방향으로 제외.
// GL_CULL_FACE는 14번과 달리 켜져 있다. 조명이나 그림자를 만드는 기능은 아니다.
//
// [시험 빠른 수정표]
// 탱크 속도/이동 범위/방향: 19-12의 2.0, clamp, atan2.
// 부품 위치/크기: 19-07~10의 translate/scale. 부모 행렬을 무엇으로 썼는지 먼저 확인.
// 부모를 따라갈 부품 추가: 부모행렬*T(로컬위치)*R(추가회전)*S(크기) -> DrawCube.
// 몸체 회전 속도: 19-12의 .8. 깃발 회전 속도: 1.2.
// 아래 몸체 높이 폭/속도: 19-07의 .12와 sin 안의 3.
// 앞뒤 교환 거리: 19-08의 .28. 교환 속도: 19-12의 turretSwap +/-dt 계수.
// 카메라 기본 위치/목표점: 19-04. 회전 속도: 19-12의 .7/.5.
// 부품 배색: 19-06 palette. 정확한 단색이 필요하면 19-02의 면 색도 흰색으로 고려.
// 키 배치: 19-11. 처음 상태: 19-01, 리셋 상태: 19-13을 함께 확인.
// ============================================================================
